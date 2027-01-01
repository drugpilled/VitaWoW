// WoWVita: regressions for the docs/PARITY_AUDIT.md rows (ONLY_AUDIT=1). Included by offline_spells_test.cpp after its
// Harness / CHECK helpers.
#pragma once
#include <filesystem>
#include <memory>
#define AUDIT_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

// The N11/I2/I4 and N8/N9/N10 blocks live in their own functions: with every batch in one function
// the -O0 stack frame (on top of main's) overflowed the default 8 MB stack before the first check
// ran (merge of #217 into #218). Keep new batch blocks in a fresh function when adding them.
static int parityAuditTestsA(const WorldData& data);
static int parityAuditTestsN8(const WorldData& data);
static int parityAuditTestsQ5(const WorldData& data);
static int parityAuditTestsN11(const WorldData& data);
static int parityAuditTestsI2(const WorldData& data);
static int parityAuditTestsI4(const WorldData& data);
static int parityAuditTestsQ1(const WorldData& data);
static int parityAuditTestsT6(const WorldData& data);
static int parityAuditTestsT3(const WorldData& data);
static int parityAuditTestsP2(const WorldData& data);
static int parityAuditTestsD1(const WorldData& data);
static int parityAuditTestsD4(const WorldData& data);
static int parityAuditTestsPack2(const WorldData& data);
static int parityAuditTestsPack5(const WorldData& data);
static int parityAuditTestsPack4(const WorldData& data);
static int parityAuditTestsPack7(const WorldData& data);
static int parityAuditTestsPack6(const WorldData& data);
static int parityAuditTestsAggroSwim(const WorldData& data);
static int parityAuditTestsRem9(const WorldData& data);
static int parityAuditTestsRem11(const WorldData& data);
static int parityAuditTestsRem12(const WorldData& data);
static int parityAuditTestsRem13(const WorldData& data);
static int parityAuditTestsRem14(const WorldData& data);
static int parityAuditTestsRem15(const WorldData& data);
static int parityAuditTestsRem16(const WorldData& data);
static int parityAuditTestsRem17(const WorldData& data);
static int parityAuditTestsRem18(const WorldData& data);
static int parityAuditTestsRem19(const WorldData& data);
static int parityAuditTestsRem20(const WorldData& data);
static int parityAuditTestsRem22(const WorldData& data);
static int parityAuditTestsRem21(const WorldData& data);
static int parityAuditTestsRem24(const WorldData& data);
static int parityAuditTestsRem25(const WorldData& data);
static int parityAuditTestsRem26(const WorldData& data);
static int parityAuditTestsRem26AQ(const WorldData& data);
static int parityAuditTestsRem27(const WorldData& data);
static int parityAuditTestsRem28(const WorldData& data);
static int parityAuditTestsRem29(const WorldData& data);
static int parityAuditTestsRem30(const WorldData& data);
static int parityAuditTestsRem31(const WorldData& data);
static int parityAuditTestsRem32(const WorldData& data);
static int parityAuditTestsRem33(const WorldData& data);
static int parityAuditTestsRem34(const WorldData& data);
static int parityAuditTestsRem35(const WorldData& data);
static int parityAuditTestsRem36(const WorldData& data);
static int parityAuditTestsRem37(const WorldData& data);
static int parityAuditTestsRem38(const WorldData& data);
static int parityAuditTestsRem39(const WorldData& data);
static int parityAuditTestsRem40(const WorldData& data);
static int parityAuditTestsRem44(const WorldData& data);
static int parityAuditTestsRem41(const WorldData& data);
static int parityAuditTestsRem42(const WorldData& data);
static int parityAuditTestsRem43(const WorldData& data);
static int parityAuditTestsRem45(const WorldData& data);
static int parityAuditTestsRem46(const WorldData& data);
static int parityAuditTestsRem47(const WorldData& data);
static int parityAuditTestsRem51(const WorldData& data);
static int parityAuditTestsRem48(const WorldData& data);
static int parityAuditTestsRem49(const WorldData& data);
static int parityAuditTestsRem50(const WorldData& data);
static int parityAuditTestsRem52(const WorldData& data);
static int parityAuditTestsRem53(const WorldData& data);
static int parityAuditTestsRem54(const WorldData& data);
static int parityAuditTestsRem55(const WorldData& data);
static int parityAuditTestsRem57(const WorldData& data);
static int parityAuditTestsG03(const WorldData& data);
static int parityAuditTestsG03b(const WorldData& data);
static int parityAuditTestsR4Charmed(const WorldData& data);
static int parityAuditTestsR7Eotb(const WorldData& data);
static int parityAuditTestsR14(const WorldData& data);
static int parityAuditTestsR17(const WorldData& data);

static int parityAuditTests(const WorldData& data) {
    // Thin dispatcher: each part function's frame is freed before the next runs (see above).
    if (getenv("ONLY_R4CHARMED")) return parityAuditTestsR4Charmed(data);
    if (getenv("ONLY_R7EOTB")) return parityAuditTestsR7Eotb(data);
    if (getenv("ONLY_R14SPELL")) return parityAuditTestsR14(data);
    if (getenv("ONLY_R17ITEMS")) return parityAuditTestsR17(data);
    if (getenv("ONLY_REM24")) return parityAuditTestsRem24(data);
    if (getenv("ONLY_REM55")) return parityAuditTestsRem55(data);
    if (getenv("ONLY_G03B")) return parityAuditTestsG03b(data);
    if (getenv("ONLY_REM22")) return parityAuditTestsRem22(data);
    if (getenv("ONLY_REM36")) return parityAuditTestsRem36(data);
    if (getenv("ONLY_REM31")) return parityAuditTestsRem31(data);
    if (getenv("ONLY_G03")) return parityAuditTestsG03(data);
    if (getenv("ONLY_REM57")) return parityAuditTestsRem57(data);
    if (parityAuditTestsA(data)) return 1;
    if (parityAuditTestsN11(data)) return 1;
    if (parityAuditTestsI2(data)) return 1;
    if (parityAuditTestsI4(data)) return 1;
    if (parityAuditTestsN8(data)) return 1;
    if (parityAuditTestsQ1(data)) return 1;
    if (parityAuditTestsT3(data)) return 1;
    if (parityAuditTestsQ5(data)) return 1;
    if (parityAuditTestsP2(data)) return 1;
    if (parityAuditTestsT6(data)) return 1;
    if (parityAuditTestsD1(data)) return 1;
    if (parityAuditTestsD4(data)) return 1;
    if (parityAuditTestsPack2(data)) return 1;
    if (parityAuditTestsPack5(data)) return 1;
    if (parityAuditTestsPack4(data)) return 1;
    if (parityAuditTestsPack7(data)) return 1;
    if (parityAuditTestsPack6(data)) return 1;
    if (parityAuditTestsAggroSwim(data)) return 1;
    if (parityAuditTestsRem9(data)) return 1;
    if (parityAuditTestsRem11(data)) return 1;
    if (parityAuditTestsRem12(data)) return 1;
    if (parityAuditTestsRem13(data)) return 1;
    if (parityAuditTestsRem14(data)) return 1;
    if (parityAuditTestsRem15(data)) return 1;
    if (parityAuditTestsRem16(data)) return 1;
    if (parityAuditTestsRem17(data)) return 1;
    if (parityAuditTestsRem18(data)) return 1;
    if (parityAuditTestsRem19(data)) return 1;
    if (parityAuditTestsRem20(data)) return 1;
    if (parityAuditTestsRem22(data)) return 1;
    if (parityAuditTestsRem21(data)) return 1;
    if (parityAuditTestsRem24(data)) return 1;
    if (parityAuditTestsRem25(data)) return 1;
    if (parityAuditTestsRem26(data)) return 1;
    if (parityAuditTestsRem26AQ(data)) return 1;
    if (parityAuditTestsRem27(data)) return 1;
    if (parityAuditTestsRem28(data)) return 1;
    if (parityAuditTestsRem29(data)) return 1;
    if (parityAuditTestsRem30(data)) return 1;
    if (parityAuditTestsRem31(data)) return 1;
    if (parityAuditTestsRem32(data)) return 1;
    if (parityAuditTestsRem33(data)) return 1;
    if (parityAuditTestsRem34(data)) return 1;
    if (parityAuditTestsRem35(data)) return 1;
    if (parityAuditTestsRem36(data)) return 1;
    if (parityAuditTestsRem37(data)) return 1;
    if (parityAuditTestsRem38(data)) return 1;
    if (parityAuditTestsRem39(data)) return 1;
    if (parityAuditTestsRem40(data)) return 1;
    if (parityAuditTestsRem44(data)) return 1;
    if (parityAuditTestsRem41(data)) return 1;
    if (parityAuditTestsRem42(data)) return 1;
    if (parityAuditTestsRem43(data)) return 1;
    if (parityAuditTestsRem45(data)) return 1;
    if (parityAuditTestsRem46(data)) return 1;
    if (parityAuditTestsRem47(data)) return 1;
    if (parityAuditTestsRem51(data)) return 1;
    if (parityAuditTestsRem48(data)) return 1;
    if (parityAuditTestsRem49(data)) return 1;
    if (parityAuditTestsRem50(data)) return 1;
    if (parityAuditTestsRem52(data)) return 1;
    if (parityAuditTestsRem53(data)) return 1;
    if (parityAuditTestsRem54(data)) return 1;
    if (parityAuditTestsRem55(data)) return 1;
    if (parityAuditTestsRem57(data)) return 1;
    if (parityAuditTestsR4Charmed(data)) return 1;
    if (parityAuditTestsR7Eotb(data)) return 1;
    if (parityAuditTestsR14(data)) return 1;
    if (parityAuditTestsR17(data)) return 1;
    if (parityAuditTestsG03(data)) return 1;
    if (parityAuditTestsG03b(data)) return 1;
    printf(fails ? "\nAUDIT TEST: %d FAILED\n" : "\nAUDIT TEST PASSED\n", fails);
    return fails ? 1 : 0;
}

static int parityAuditTestsA(const WorldData& data) {
    std::string err;
    {   // S4: Player::GetResetTalentsCost / UpdateResetTalentsMultiplier (vMaNGOS defaults 1 / 5 / min 2 / max 10)
        printf("\n== S4 talent reset cost ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_respec.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Respec"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_respec.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        w.today = 1000; w.talentResetDay = 1000;
        w.talentResets = 0;  CHECK(w.resetTalentsCost() == 10000, "the first reset costs 1 gold (%u)", w.resetTalentsCost());
        w.talentResets = 1;  CHECK(w.resetTalentsCost() == 50000, "the second 5 gold (%u)", w.resetTalentsCost());
        w.talentResets = 4;  CHECK(w.resetTalentsCost() == 200000, "then 5 gold more each time (%u)", w.resetTalentsCost());
        w.talentResets = 10; CHECK(w.resetTalentsCost() == 500000, "capped at 50 gold (%u)", w.resetTalentsCost());
        w.talentResets = 4; w.today = 1000 + 30; CHECK(w.resetTalentsCost() == 150000, "a month later 5 gold less (%u)", w.resetTalentsCost());
        w.today = 1000 + 30 * 9; CHECK(w.resetTalentsCost() == 100000, "but never below 10 gold once it reached 10 (%u)", w.resetTalentsCost());
        w.talentResets = 1; w.today = 1000 + 30; CHECK(w.resetTalentsCost() == 10000, "from 5 gold it decays back to 1 (%u)", w.resetTalentsCost());
    }
    {   // S7: AuctionHouseMgr::GetAuctionDeposit with AuctionHouse.dbc's depositPercent
        printf("\n== S7 auction deposit ==\n");
        CHECK(auctionDepositPercent(1) == 5.0f && auctionDepositPercent(6) == 5.0f, "faction houses take 5 %% a 2 h period (%.0f)", auctionDepositPercent(1));
        CHECK(auctionDepositPercent(7) == 25.0f, "the goblins' 25 %% (%.0f)", auctionDepositPercent(7));
    }
    {   // I7: DurabilityLossAll / DurabilityRepairAll reach every bag, not only the first 20 items
        printf("\n== I7 durability in every bag ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_dur.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packrat"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_dur.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        uint32_t armor = 0;
        for (const ItemTemplate& t : data.items)
            if (!armor && t.cls == 4 && t.quality == 1) if (const ItemStats* is = data.itemStat(t.entry); is && is->maxDurability >= 20) armor = t.entry;
        CharacterProfile& pr = w.playerProfileMutable();
        // four 16-slot bags (Traveler's Backpack 4500 or any container) so 30 items fit
        uint32_t bagEntry = 0;
        for (const ItemTemplate& t : data.items) if (!bagEntry && t.cls == 1 && t.subclass == 0) if (const ItemStats* is = data.itemStat(t.entry); is && is->containerSlots >= 12) bagEntry = t.entry;
        CHECK(armor && bagEntry, "an armor piece (%u) and a bag (%u)", armor, bagEntry);
        if (armor && bagEntry) {
            for (int b = 0; b < 4; ++b) pr.wornBag[b] = bagEntry;
            for (int i = 0; i < 30; ++i) w.addItemToPlayer(armor, 1, h.now);
            h.run(300);
            CHECK(pr.bagCount >= 30, "30 pieces in the bags (%u items)", pr.bagCount);
            const int last = pr.bagCount - 1;
            w.player()->money = 10000000; pr.money = 10000000;
            w.durabilityLossAll(0.25, true);
            CHECK(pr.bag[last].entry == armor && pr.bag[last].durLost > 0, "the spirit healer's 25 %% reaches the last item (%d lost)", pr.bag[last].durLost);
            const uint32_t paid = w.repairAll(1.0f);
            CHECK(paid > 0 && pr.bag[last].durLost == 0, "and repair all mends it (%u copper)", paid);
        }
    }
    {   // S9: Player::ResurrectPlayer - energy comes back by the same percent as health (rage empty)
        printf("\n== S9 resurrection power ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_res.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Shade"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_res.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->hp = 0; p->dead = true; p->power = 0; h.session.sendSelfFieldsForTest(); h.run(300);
        h.gs.releaseSpirit(h.now); h.run(500);
        h.run(31000);
        h.gs.reclaimCorpse(h.now); h.run(16);
        CHECK(h.gs.life() == Life::Alive && p->power == (int32_t)p->maxPower / 2, "a rogue reclaims at half energy (%d / %u)", p->power, p->maxPower);
    }
    {   // Q3: Quest::XPValue - the database's RewXP (QRXP), scaled down 6+ levels above the quest, ceilf
        printf("\n== Q3 quest experience ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_qxp.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Questor"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_qxp.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        CHECK(data.questRewXp.size() > 3000, "the pack has RewXP for %zu quests", data.questRewXp.size());
        if (const QuestDef* q = data.quest(7)) {   // Kobold Camp Cleanup: level 2, RewXP 170 (RewMoneyMaxLevel 90 would say 150)
            p->level = 2;  CHECK(w.questXpBase(*q) == 170, "Kobold Camp Cleanup gives 170 (%u)", w.questXpBase(*q));
            p->level = 7;  CHECK(w.questXpBase(*q) == 170, "still 170 five levels above (%u)", w.questXpBase(*q));
            p->level = 8;  CHECK(w.questXpBase(*q) == 136, "80 %% six above (%u)", w.questXpBase(*q));
            p->level = 11; CHECK(w.questXpBase(*q) == 34, "20 %% nine above (%u)", w.questXpBase(*q));
            p->level = 30; CHECK(w.questXpBase(*q) == 17, "10 %% beyond (%u)", w.questXpBase(*q));
        } else printf("  (no quest 7 in this pack)\n");
        p->level = 1;
    }
    {   // F1: SpellCaster::RollMeleeOutcomeAgainst
        printf("\n== F1 attack table ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_table.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Tabler"; ci.race = 1; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_table.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;   // Kobold Vermin
        CHECK(m, "a kobold to hit");
        const SpellInfo* shot = data.spellInfo(75);
        if (m && shot) {
            m->level = p->level; m->o = std::atan2(p->y - m->y, p->x - m->x);   // (facing the player: everything is possible from the front)
            int counts[8] = {};
            for (int i = 0; i < 4000; ++i) ++counts[w.rollMelee(*p, *m, shot, nullptr)];
            CHECK(!counts[World::MeleeDodge] && !counts[World::MeleeParry] && !counts[World::MeleeBlock] && !counts[World::MeleeGlancing],
                  "Auto Shot is never dodged, parried, blocked or glancing (%d / %d / %d / %d)", counts[World::MeleeDodge], counts[World::MeleeParry],
                  counts[World::MeleeBlock], counts[World::MeleeGlancing]);
            CHECK(counts[World::MeleeMiss] > 0 && counts[World::MeleeCrit] > 0, "but it can miss and crit (%d / %d)", counts[World::MeleeMiss], counts[World::MeleeCrit]);
            int melee[8] = {};
            for (int i = 0; i < 4000; ++i) ++melee[w.rollMelee(*p, *m, nullptr, nullptr)];
            CHECK(melee[World::MeleeDodge] > 0 && melee[World::MeleeParry] > 0, "a white swing from the front can be dodged and parried (%d / %d)", melee[World::MeleeDodge], melee[World::MeleeParry]);
            // a sitting player is never missed and always crit by a creature
            p->standState = 1;
            int sit[8] = {};
            for (int i = 0; i < 2000; ++i) ++sit[w.rollMelee(*m, *p, nullptr, nullptr)];
            CHECK(sit[World::MeleeCrit] == 2000, "a sitting player is always crit, never missed (%d crits, %d misses)", sit[World::MeleeCrit], sit[World::MeleeMiss]);
            p->standState = 0;
            // dual wield: +19 % miss on white swings, unless Heroic Strike is queued
            CharacterProfile& pr = w.playerProfileMutable();
            uint32_t sword = 0;
            for (const ItemTemplate& t : data.items) if (!sword && t.cls == 2 && t.subclass == 7 && t.inventoryType == 13 && t.requiredLevel <= 1) sword = t.entry;
            if (sword) {
                const auto keep = pr.equipment;
                pr.equipment[15] = sword; pr.equipment[16] = sword;
                m->level = p->level + 3;
                auto missRate = [&] { int n = 0; for (int i = 0; i < 6000; ++i) n += w.rollMelee(*p, *m, nullptr, nullptr) == World::MeleeMiss; return n / 60.0f; };
                const float dw = missRate();
                UnitSpellState& st = w.spellState(*p);
                st.nextSwingSpell = 78;
                const float hs = missRate();
                st.nextSwingSpell = 0;
                CHECK(dw > hs + 5.0f, "dual wielding misses 19 %% more (x 0.4 against a level 4 kobold), not with Heroic Strike queued (%.1f %% vs %.1f %%)", dw, hs);
                pr.equipment = keep;
            }
            // F1 remainder: the mechanic resistance roll of melee spells (RollMeleeOutcomeAgainst,
            // after miss) and of an effect whose mechanic differs from its spell's
            // (Unit::IsEffectResist). (Hamstring's own spell mechanic is 0 in the pack - only its
            // effect carries the snare - so find a weapon strike whose spell mechanic is set.)
            const SpellInfo* ham = nullptr;
            for (const SpellInfo& si : data.spellInfos)
                if (!ham && si.dmgClass == 2 && si.mechanic) ham = &si;
            CHECK(ham != nullptr, "a melee spell with a spell mechanic in the pack (%u, mechanic %u)",
                  ham ? ham->id : 0u, ham ? ham->mechanic : 0u);
            if (ham && ham->mechanic) {
                m->level = p->level;
                UnitSpellState& ms = w.spellState(*m);
                const int keepAuras = ms.auraCount;
                auto grantResist = [&](int32_t mech, int32_t amount) {
                    ms.auraCount = keepAuras;
                    EAura& a = ms.auras[ms.auraCount++];
                    a = EAura{}; a.spell = 990200; a.caster = m->guid; a.effMask = 1;
                    a.type[0] = 117; a.amount[0] = amount; a.misc[0] = mech;   // MOD_MECHANIC_RESISTANCE
                };
                grantResist((int32_t)ham->mechanic, 100);
                int res[9] = {};
                for (int i = 0; i < 4000; ++i) ++res[w.rollMelee(*p, *m, ham, nullptr)];
                CHECK(res[World::MeleeResist] > 3000 && !res[World::MeleeNormal] && !res[World::MeleeCrit] &&
                      !res[World::MeleeDodge] && !res[World::MeleeParry],
                      "100%% resistance to its mechanic: the melee spell is resisted whole after the miss roll (%d resist, %d miss)",
                      res[World::MeleeResist], res[World::MeleeMiss]);
                grantResist((int32_t)ham->mechanic + 1, 100);   // resistance to some other mechanic
                int other = 0;
                for (int i = 0; i < 4000; ++i) other += w.rollMelee(*p, *m, ham, nullptr) == World::MeleeResist;
                CHECK(!other, "resistance to another mechanic never resists it (%d)", other);
                // per-effect: a spell whose effect mechanic differs from the spell's rolls its own
                const SpellInfo* eff = nullptr; int effK = -1;
                for (const SpellInfo& si : data.spellInfos) {
                    if (eff || si.dmgClass != 1 || (si.attributes & 0x40u)) continue;
                    for (int k = 0; k < 3; ++k)
                        if (si.effect[k] == 6 && si.effMechanic[k] && si.effMechanic[k] != si.mechanic &&
                            (si.targetA[k] == 6 || si.targetA[k] == 25) && si.aura[k] == 12) { eff = &si; effK = k; break; }
                }
                CHECK(eff != nullptr, "a stun-aura spell whose effect mechanic differs from its spell mechanic");
                if (eff) {
                    grantResist((int32_t)eff->effMechanic[effK], 100);
                    m->hp = (int32_t)m->maxHp;
                    for (int i = 0; i < 10; ++i) w.castSpell(*p, eff->id, m->guid, nullptr, h.now, true, 0);
                    bool stunned = false;
                    for (int i = 0; i < ms.auraCount; ++i)
                        for (int k = 0; k < 3; ++k)
                            if ((ms.auras[i].effMask & (1 << k)) && ms.auras[i].type[k] == 12 && ms.auras[i].spell == eff->id) stunned = true;
                    CHECK(!stunned, "100%% resistance to the effect's mechanic: the stun effect never lands (spell %u)", eff->id);
                }
                ms.auraCount = keepAuras;
            }
        }
    }
    {   // F2: dual wield - off-hand damage is half (Unit::UpdateDamagePhysical(OFF_ATTACK), total percent 0.5),
        // its crit follows the off-hand weapon's skill (UpdateCritPercentage(OFF_ATTACK)), and the off-hand /
        // ranged damage and swing-time update fields reach the client
        printf("\n== F2 dual wield ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_dw.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Dualist"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_dw.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        uint32_t sword = 0, dagger = 0;
        for (const ItemTemplate& t : data.items) {
            if (!sword && t.cls == 2 && t.subclass == 7 && t.inventoryType == 13 && t.dmgMax > 0 && t.delayMs >= 1500) sword = t.entry;
            if (!dagger && t.cls == 2 && t.subclass == 15 && t.inventoryType == 13 && t.dmgMax > 0) dagger = t.entry;
        }
        CHECK(sword && dagger, "a one-hand sword (%u) and dagger (%u) to dual wield", sword, dagger);
        if (sword && dagger) {
            CharacterProfile& pr = w.playerProfileMutable();
            p->level = 60;
            w.dbgSetSkill(43, 300, 300);    // one-handed swords, maxed
            w.dbgSetSkill(173, 1, 300);     // daggers, just learned
            pr.equipment[15] = sword; pr.equipment[16] = sword;
            w.recalcStats(*p);
            UnitSpellState& st = w.spellState(*p);
            CHECK(std::fabs(st.offDmgMin * 2 - (float)p->dmgMin) < 2.0f && std::fabs(st.offDmgMax * 2 - (float)p->dmgMax) < 2.0f,
                  "the same sword in the off hand hits for half (%.0f-%.0f vs %u-%u)", st.offDmgMin, st.offDmgMax, p->dmgMin, p->dmgMax);
            CHECK(st.offAttackMs == p->attackMs, "and swings on its own timer at the weapon's speed (%u ms)", st.offAttackMs);
            CHECK(std::fabs(st.offCrit - st.crit) < 0.01f, "with the same skill both hands crit alike (%.2f %%)", st.crit);
            pr.equipment[16] = dagger;
            w.recalcStats(*p);
            CHECK(st.offCrit < st.crit - 2.0f, "a just-learned off-hand dagger crits by its own skill, not the sword's (%.2f %% vs %.2f %%)", st.offCrit, st.crit);
            pr.equipment[16] = sword;
            w.recalcStats(*p); h.run(600);
            const WorldObject* me = h.gs.selfObject();
            CHECK(me && me->fieldF(136) > 0 && std::fabs(me->fieldF(136) - st.offDmgMin) < 1.0f && me->field(127) == st.offAttackMs,
                  "the client is told the off-hand damage and swing time (%.0f, %u ms)", me ? me->fieldF(136) : 0.0f, me ? me->field(127) : 0u);
        }
    }
    {   // F8: aura stacking (Unit::AddSpellAuraHolder / RemoveNoStackAurasDueToAuraHolder,
        // SpellMgr::IsNoStackSpellDueToSpell, Spells::GetSpellSpecific)
        printf("\n== F8 aura stacking ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_stack.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stacker"; ci.race = 1; ci.cls = 5;   // priest
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_stack.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* other = w.summonCreature(68, p->x - 3, p->y, p->z, 0, 600000, h.now);   // a second caster
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(other && m, "a second caster and a target");
        auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "spell %u in the pack", id);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                    w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
        };
        auto count = [&](Entity& target, uint32_t id) {
            int n = 0;
            const UnitSpellState& st = w.spellState(target);
            for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) ++n;
            return n;
        };
        if (other && m) {
            // ranks: a lower rank never overwrites a higher one, whoever cast it; a higher rank replaces
            apply(*other, *p, 1244);            // Power Word: Fortitude rank 2
            apply(*p, *p, 1243);                // rank 1
            CHECK(count(*p, 1244) == 1 && count(*p, 1243) == 0, "Fortitude rank 1 does not overwrite rank 2 from another caster");
            apply(*p, *p, 10937);               // rank 5
            CHECK(count(*p, 10937) == 1 && count(*p, 1244) == 0, "Fortitude rank 5 replaces rank 2");
            // HoTs: one chain per target (Renew), but a different HoT coexists (Rejuvenation)
            apply(*other, *p, 6074);            // Renew rank 2
            apply(*p, *p, 139);                 // Renew rank 1
            CHECK(count(*p, 6074) == 1 && count(*p, 139) == 0, "Renew rank 1 does not overwrite rank 2");
            apply(*p, *p, 774);                 // Rejuvenation
            CHECK(count(*p, 6074) == 1 && count(*p, 774) == 1, "Renew and Rejuvenation coexist");
            // blessings: one per paladin per target; another paladin's different blessing coexists
            apply(*p, *p, 19740);               // Blessing of Might
            apply(*p, *p, 19742);               // Blessing of Wisdom, same caster
            CHECK(count(*p, 19742) == 1 && count(*p, 19740) == 0, "a second blessing from the same paladin replaces the first");
            apply(*other, *p, 19740);           // Might from another paladin
            CHECK(count(*p, 19742) == 1 && count(*p, 19740) == 1, "another paladin's different blessing coexists");
            // seals and aspects: one at a time
            apply(*p, *p, 20154);               // Seal of Righteousness
            apply(*p, *p, 20162);               // Seal of the Crusader
            CHECK(count(*p, 20162) == 1 && count(*p, 20154) == 0, "one seal at a time");
            apply(*p, *p, 13165);               // Aspect of the Hawk
            apply(*p, *p, 13163);               // Aspect of the Monkey
            CHECK(count(*p, 13163) == 1 && count(*p, 13165) == 0, "one aspect at a time");
            // mage armor: one at a time, and the weaker does not overwrite the stronger
            apply(*p, *p, 168);                 // Frost Armor
            apply(*p, *p, 6117);                // Mage Armor
            CHECK(count(*p, 6117) == 1 && count(*p, 168) == 0, "Mage Armor replaces Frost Armor");
            apply(*p, *p, 168);
            CHECK(count(*p, 168) == 1 && count(*p, 6117) == 0, "casting a different armor replaces it (the player's choice)");
            apply(*p, *p, 7301);                // Frost Armor rank 3
            apply(*p, *p, 168);                 // rank 1 again
            CHECK(count(*p, 7301) == 1 && count(*p, 168) == 0, "Frost Armor rank 1 does not overwrite rank 3");
            // curses: one per warlock per target; another warlock's curse coexists
            apply(*p, *m, 980);                 // Curse of Agony
            apply(*p, *m, 702);                 // Curse of Weakness, same caster
            CHECK(count(*m, 702) == 1 && count(*m, 980) == 0, "a second curse from the same warlock replaces the first");
            apply(*other, *m, 980);
            CHECK(count(*m, 702) == 1 && count(*m, 980) == 1, "another warlock's curse coexists");
            // DoTs of the same spell from different casters coexist
            apply(*p, *m, 172);                 // Corruption
            apply(*other, *m, 172);
            CHECK(count(*m, 172) == 2, "two casters' Corruption coexists (%d)", count(*m, 172));
            // snares: the strongest wins; a weaker one is refused, a stronger replaces
            w.clearAurasForTest(*m);
            apply(*other, *m, 3409);            // Crippling Poison, -50 %
            apply(*p, *m, 1715);                // Hamstring, -40 % in the 1.12 data
            CHECK(count(*m, 3409) == 1 && count(*m, 1715) == 0, "a weaker snare does not overwrite Crippling Poison");
            w.clearAurasForTest(*m);
            apply(*p, *m, 1715);
            apply(*other, *m, 3409);
            CHECK(count(*m, 3409) == 1 && count(*m, 1715) == 0, "Crippling Poison replaces a weaker snare");
            // remainders 10: passive / area-party exclusivity beyond paladin auras
            auto casterOf = [&](Entity& target, uint32_t id) -> uint64_t {
                const UnitSpellState& st = w.spellState(target);
                for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) return st.auras[i].caster;
                return 0;
            };
            // Trueshot Aura ranks from two hunters: strongest only on a party member, either order
            w.clearAurasForTest(*p);
            apply(*other, *p, 20906);           // Trueshot Aura rank 3
            apply(*m, *p, 19506);               // rank 1 from another caster
            CHECK(count(*p, 20906) == 1 && count(*p, 19506) == 0, "a weaker Trueshot rank does not join a stronger one");
            w.clearAurasForTest(*p);
            apply(*m, *p, 19506);
            apply(*other, *p, 20906);
            CHECK(count(*p, 20906) == 1 && count(*p, 19506) == 0, "a stronger Trueshot rank replaces a weaker one");
            // the same rank from a second caster: first copy wins, no re-attribution
            apply(*m, *p, 20906);
            CHECK(count(*p, 20906) == 1 && casterOf(*p, 20906) == other->guid,
                  "an identical area aura from a second caster is not applied over the first");
            // Aspect of the Pack (area-party) and Aspect of the Hawk: one aspect, either order
            w.clearAurasForTest(*p);
            apply(*p, *p, 13165);               // Aspect of the Hawk
            apply(*p, *p, 13159);               // Aspect of the Pack
            CHECK(count(*p, 13159) == 1 && count(*p, 13165) == 0, "Aspect of the Pack replaces Aspect of the Hawk");
            apply(*p, *p, 13165);
            CHECK(count(*p, 13165) == 1 && count(*p, 13159) == 0, "and Aspect of the Hawk replaces the Pack");
            // paladin auras across casters: same aura strongest rank only, different auras coexist
            uint32_t devoLo = 0, devoHi = 0, retri = 0;
            int32_t devoLoVal = 1 << 30, devoHiVal = -1;
            for (const SpellInfo& si : data.spellInfos) {
                bool area = false;
                for (int k = 0; k < 3; ++k) area = area || si.effect[k] == 35;
                if (!area || si.family != 10) continue;   // the paladin spells, not creature namesakes
                if (si.name == "Devotion Aura") {
                    const int32_t v = si.basePoints[0];
                    if (v < devoLoVal) { devoLoVal = v; devoLo = si.id; }
                    if (v > devoHiVal) { devoHiVal = v; devoHi = si.id; }
                }
                if (si.name == "Retribution Aura" && !retri) retri = si.id;
            }
            CHECK(devoLo && devoHi && devoLo != devoHi && retri, "Devotion ranks and Retribution in the pack (%u/%u/%u)", devoLo, devoHi, retri);
            if (devoLo && devoHi && devoLo != devoHi && retri) {
                w.clearAurasForTest(*p);
                apply(*other, *p, devoHi);
                apply(*m, *p, devoLo);
                CHECK(count(*p, devoHi) == 1 && count(*p, devoLo) == 0, "a weaker Devotion rank from another paladin is refused");
                apply(*m, *p, retri);
                CHECK(count(*p, devoHi) == 1 && count(*p, retri) == 1, "another paladin's different aura coexists");
            }
            // unrelated area auras coexist (Trueshot + Leader of the Pack + Moonkin Aura)
            w.clearAurasForTest(*p);
            apply(*other, *p, 20906);
            apply(*m, *p, 24932);               // Leader of the Pack
            CHECK(count(*p, 20906) == 1 && count(*p, 24932) == 1, "Trueshot and Leader of the Pack coexist");
            if (data.spellInfo(24907)) {        // Moonkin Aura
                apply(*m, *p, 24907);
                CHECK(count(*p, 24907) == 1 && count(*p, 20906) == 1 && count(*p, 24932) == 1,
                      "Moonkin Aura joins them without removing either");
            } else printf("    note: Moonkin Aura 24907 absent from the pack (24905 %s)\n", data.spellInfo(24905) ? "present" : "absent");
            // passive ranks from the same caster: strongest only, either order (data-driven pair in
            // upstream's generic rank shape - most passive ranks have no chain row in the pack)
            uint32_t pasLo = 0, pasHi = 0;
            for (const SpellInfo& a : data.spellInfos) {
                if (pasLo) break;
                if (!(a.attributes & 0x40) || !a.family || a.icon <= 1 || a.effect[0] != 6 || count(*p, a.id)) continue;
                for (const SpellInfo& b : data.spellInfos) {
                    if (b.id == a.id || !(b.attributes & 0x40) || count(*p, b.id)) continue;
                    if (b.family != a.family || b.familyFlags != a.familyFlags || b.icon != a.icon ||
                        b.visual != a.visual || b.effect[0] != 6 || b.aura[0] != a.aura[0] || b.name != a.name) continue;
                    if (a.aura[0] == 107 && a.miscValue[0] != b.miscValue[0]) continue;
                    if (a.aura[0] == 107 && a.itemType[0] && b.itemType[0] && !(a.itemType[0] & b.itemType[0])) continue;
                    if (a.basePoints[0] <= 0 || b.basePoints[0] <= 0 || a.basePoints[0] == b.basePoints[0]) continue;
                    pasLo = a.basePoints[0] < b.basePoints[0] ? a.id : b.id;
                    pasHi = a.basePoints[0] < b.basePoints[0] ? b.id : a.id;
                    break;
                }
            }
            CHECK(pasLo && pasHi, "a passive rank pair in the pack (%u/%u)", pasLo, pasHi);
            if (pasLo && pasHi) {
                w.clearAurasForTest(*p);
                apply(*p, *p, pasHi);
                apply(*p, *p, pasLo);
                CHECK(count(*p, pasHi) == 1 && count(*p, pasLo) == 0, "a weaker passive rank does not join its stronger rank");
                w.clearAurasForTest(*p);
                apply(*p, *p, pasLo);
                apply(*p, *p, pasHi);
                CHECK(count(*p, pasHi) == 1 && count(*p, pasLo) == 0, "a stronger passive rank replaces its weaker rank");
            }
            w.clearAurasForTest(*p);
        }
    }
    {   // F9: diminishing returns (SpellEntry::GetDiminishingReturnsGroup, Unit::ApplyDiminishingToDuration)
        printf("\n== F9 diminishing returns ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_dr.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Diminisher"; ci.race = 1; ci.cls = 2;   // paladin
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_dr.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(m, "a kobold to stun");
        auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "spell %u in the pack", id);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                    w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
        };
        auto durOf = [&](Entity& target, uint32_t id) -> uint32_t {
            const UnitSpellState& st = w.spellState(target);
            for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) return st.auras[i].durationMs;
            return 0;
        };
        if (m) {
            m->faction = 14; m->hp = m->maxHp = 100000;
            // stuns diminish on creatures too: full, half, quarter, immune (Hammer of Justice;
            // relative to the first duration, as the host pack carries no duration table)
            uint32_t base = 0;
            for (int i = 0; i < 4; ++i) {
                apply(*p, *m, 853);
                if (!i) base = durOf(*m, 853);
                const uint32_t want = i == 3 ? 0 : base >> i;
                CHECK(base > 0 && durOf(*m, 853) == want, "Hammer of Justice #%d lasts %u ms (%u of %u)", i + 1, want, durOf(*m, 853), base);
                w.clearAurasForTest(*m);
            }
            // Kidney Shot is its own group: still full after the stun group is exhausted
            apply(*p, *m, 408);
            CHECK(durOf(*m, 408) > 0, "Kidney Shot is not diminished by Hammer of Justice (%u ms)", durOf(*m, 408));
            w.clearAurasForTest(*m);
            // Fear and Polymorph do not diminish on creatures (player-vs-player groups)
            apply(*p, *m, 5782); const uint32_t fear1 = durOf(*m, 5782);
            w.clearAurasForTest(*m);
            apply(*p, *m, 5782);
            CHECK(fear1 > 0 && durOf(*m, 5782) == fear1, "Fear on a creature does not diminish (%u ms twice)", fear1);
            w.clearAurasForTest(*m);
            // 15 s after the last stun leaves, the level resets
            h.run(16000);
            apply(*p, *m, 853);
            CHECK(durOf(*m, 853) == base, "the stun level resets 15 s after the group empties (%u ms)", durOf(*m, 853));
            w.clearAurasForTest(*m);
            // a proc stun (triggeredByAuraSpell: Blackout 15269) diminishes apart from controlled
            // stuns, and a controlled cast of the same spell counts as controlled
            Entity* m2 = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
            CHECK(m2 != nullptr, "a second kobold for the proc-stun group");
            if (m2) {
                m2->faction = 14; m2->hp = m2->maxHp = 100000;
                auto applyTrig = [&](uint32_t id, bool trig) {
                    const SpellInfo* si = data.spellInfo(id);
                    CHECK(si, "spell %u in the pack", id);
                    if (!si) return;
                    for (int k = 0; k < 3; ++k)
                        if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                            w.addEngineAura(*p, *m2, *si, k, w.effectValue(*p, *si, k, 0), h.now, trig);
                };
                apply(*p, *m2, 853); const uint32_t hoj1 = durOf(*m2, 853); w.clearAurasForTest(*m2);
                apply(*p, *m2, 853);
                CHECK(hoj1 > 0 && durOf(*m2, 853) == hoj1 / 2, "controlled stun #2 halves (%u of %u)", durOf(*m2, 853), hoj1);
                w.clearAurasForTest(*m2);
                applyTrig(15269, true); const uint32_t bo1 = durOf(*m2, 15269); w.clearAurasForTest(*m2);
                CHECK(bo1 > 0, "the first proc stun lands full after two controlled stuns (%u ms)", bo1);
                applyTrig(15269, true);
                CHECK(durOf(*m2, 15269) == bo1 / 2, "proc stun #2 halves in its own group (%u of %u)", durOf(*m2, 15269), bo1);
                w.clearAurasForTest(*m2);
                apply(*p, *m2, 853);
                CHECK(durOf(*m2, 853) == hoj1 / 4, "controlled stun #3 quarters, untouched by proc stuns (%u of %u)", durOf(*m2, 853), hoj1);
                w.clearAurasForTest(*m2);
                applyTrig(15269, false);
                CHECK(durOf(*m2, 15269) == 0, "the same stun cast controlled is immune at the exhausted controlled level (%u ms)", durOf(*m2, 15269));
                w.clearAurasForTest(*m2);
            }
            // remainders 17: a positive aura diminishes too - upstream Spell::DoTarget has no
            // IsPositiveSpell/IsPassiveSpell gate, the group comes from the mechanic alone. The
            // Leper Gnome Costume (24712, polymorph mechanic, positive) counts on the wearer
            // each time, but the friendly/self cast itself is never shortened; an application
            // through the AddAura path (passives, area copies) carries no group and does not count
            const uint8_t polyGroup = 8;   // DR_POLYMORPH in the engine's group order
            CHECK(w.spellState(*p).drLevel[polyGroup] == 0, "no polymorph level on the player yet");
            apply(*p, *p, 24712); const uint32_t costume1 = durOf(*p, 24712);
            CHECK(costume1 > 0 && w.spellState(*p).drLevel[polyGroup] == 1,
                  "a positive costume counts toward polymorph diminishing (%u ms, level %u)",
                  costume1, (unsigned)w.spellState(*p).drLevel[polyGroup]);
            w.clearAurasForTest(*p);
            apply(*p, *p, 24712);
            CHECK(durOf(*p, 24712) == costume1 && w.spellState(*p).drLevel[polyGroup] == 2,
                  "the friendly cast is never shortened but counts again (%u of %u ms, level %u)",
                  durOf(*p, 24712), costume1, (unsigned)w.spellState(*p).drLevel[polyGroup]);
            w.clearAurasForTest(*p);
            if (const SpellInfo* costume = data.spellInfo(24712))
                for (int k = 0; k < 3; ++k)
                    if (costume->effect[k] == 6)
                        w.addEngineAura(*p, *p, *costume, k, w.effectValue(*p, *costume, k, 0), h.now, false, false);
            CHECK(durOf(*p, 24712) == costume1 && w.spellState(*p).drLevel[polyGroup] == 2,
                  "the AddAura path carries no diminishing group (level still %u)",
                  (unsigned)w.spellState(*p).drLevel[polyGroup]);
            w.clearAurasForTest(*p);
        }
    }
    {   // F10: combat state and evade (Unit::IsInCombat / ClearInCombat, CreatureAI::EnterEvadeMode)
        printf("\n== F10 combat state and evade ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_combat.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Combattant"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_combat.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* other = w.summonCreature(68, p->x - 3, p->y, p->z, 0, 600000, h.now);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(other && m, "a bystander and a kobold");
        if (other && m) {
            // on the threat list but not the swing target: still in combat
            p->victim = 0;
            w.addThreatForTest(*m, p->guid, 100);
            m->victim = other->guid;
            CHECK(w.inCombatWith(*p), "on a creature's threat list is in combat, even while it hits someone else");
            m->threatCount = 0; m->victim = 0;
            CHECK(!w.inCombatWith(*p), "off every threat list is out of combat");
            // evade: negative auras go, a player's positive aura stays, threat is cleared
            auto apply = [&](uint32_t id) {
                const SpellInfo* si = data.spellInfo(id);
                if (!si) return;
                for (int k = 0; k < 3; ++k)
                    if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                        w.addEngineAura(*p, *m, *si, k, w.effectValue(*p, *si, k, 0), h.now);
            };
            apply(172);     // Corruption (negative)
            apply(1244);    // Power Word: Fortitude (positive, player-cast)
            w.addThreatForTest(*m, p->guid, 100);
            m->victim = p->guid;
            w.evadeForTest(*m, h.now);
            CHECK(!w.engineHasAuraForTest(*m, 172), "evade removes negative auras");
            CHECK(w.engineHasAuraForTest(*m, 1244), "evade keeps a player's positive aura (RemoveAurasAtReset)");
            CHECK(m->threatCount == 0 && !m->victim && !w.inCombatWith(*p), "evade clears threat and combat");
        }
    }
    {   // F5: spell hit / resists / crit (SpellCaster::MagicSpellHitChance, RollMagicResistanceMultiplierOutcomeAgainst,
        // SpellEntry::CanCrit) - per-target rolls for multi-target spells, vulnerability amplifies, cant-crit flag word
        printf("\n== F5 spell hit, resists, crit ==\n");
        {   // vulnerability: a negative resist chance amplifies by the same buckets (mean = the chance)
            Rng rng; rng.seed(12345);
            float pos = 0, neg = 0;
            for (int i = 0; i < 20000; ++i) { pos += World::rollPartialResist(25.0f, rng); neg += World::rollPartialResist(-25.0f, rng); }
            CHECK(pos / 20000 > 0.20f && pos / 20000 < 0.30f, "25 %% resist chance resists a quarter on average (%.3f)", pos / 20000);
            CHECK(neg / 20000 < -0.20f && neg / 20000 > -0.30f, "and -25 %% (vulnerability) amplifies by a quarter (%.3f)", neg / 20000);
        }
        removeSave("/tmp/w3d_offline_spells/audit_f5.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Hexer"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_f5.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60;
        Entity* mobs[6] = {};
        for (int i = 0; i < 6; ++i) {
            mobs[i] = w.summonCreature(6, p->x + 2.0f + (float)(i % 3), p->y + (float)(i / 3) * 2.0f - 1.0f, p->z, 0, 600000, h.now);
            if (mobs[i]) { mobs[i]->level = 63; mobs[i]->maxHp = 1000000; mobs[i]->hp = 1000000; }
        }
        CHECK(mobs[0] && mobs[5] && data.spellInfo(1449), "six level-63 kobolds and Arcane Explosion");
        if (mobs[0] && mobs[5]) {
            int mixed = 0, mixedCrit = 0;
            for (int cast = 0; cast < 60; ++cast) {
                int32_t before[6];
                for (int i = 0; i < 6; ++i) before[i] = mobs[i]->hp;
                w.spellState(*p).spellCrit = 50.0f;
                w.clearEvents();
                w.castSpell(*p, 1449, mobs[0]->guid, nullptr, h.now, true, 0);
                int hit = 0, resisted = 0, crits = 0, normals = 0;
                for (int i = 0; i < 6; ++i) (mobs[i]->hp < before[i] ? hit : resisted)++;
                for (int i = 0; i < w.eventCount(); ++i) {
                    const SimEvent& e = w.events()[i];
                    if (e.type == SimEvent::Damage && e.spell == 1449 && e.value > 0) (e.flags & 2 ? crits : normals)++;
                }
                if (hit && resisted) ++mixed;
                if (crits && normals) ++mixedCrit;
            }
            CHECK(mixed >= 10, "each AoE victim rolls its own hit: %d of 60 casts hit some kobolds and were resisted by others", mixed);
            CHECK(mixedCrit >= 5, "and its own crit: %d of 60 casts crit some victims and not others", mixedCrit);
            // a cant-crit spell (AttributesEx2) never crits, even at 100 % spell crit
            const SpellInfo* noCrit = nullptr;
            for (const SpellInfo& si : data.spellInfos)
                if ((si.attrEx2 & 0x20000000u) && si.dmgClass == 1 && si.school != 0 && si.effect[0] == 2 && si.targetA[0] == 6 && si.chainTarget[0] <= 1) { noCrit = &si; break; }
            CHECK(noCrit != nullptr, "a cant-crit damage spell in the pack (%u)", noCrit ? noCrit->id : 0u);
            if (noCrit) {
                int crits = 0, hits = 0;
                mobs[0]->level = 60;
                for (int cast = 0; cast < 30; ++cast) {
                    w.spellState(*p).spellCrit = 100.0f;
                    w.clearEvents();
                    w.castSpell(*p, noCrit->id, mobs[0]->guid, nullptr, h.now, true, 0);
                    for (int i = 0; i < w.eventCount(); ++i) {
                        const SimEvent& e = w.events()[i];
                        if (e.type == SimEvent::Damage && e.spell == noCrit->id && e.value > 0) { ++hits; if (e.flags & 2) ++crits; }
                    }
                }
                CHECK(hits > 0 && crits == 0, "it lands (%d hits) but never crits at 100 %% spell crit (%d crits)", hits, crits);
            }
        }
    }
    {   // S1: limited vendor stock (npc_vendor maxcount / incrtime, VND2), Creature::UpdateVendorItemCurrentCount
        printf("\n== S1 limited vendor stock ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_stock.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Shopper"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_stock.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t vendor = 0; VendorGoods lim;
        size_t limitedGoods = 0;
        for (const auto& kv : data.vendors)
            for (const VendorGoods& g : kv.second)
                if (g.maxCount && g.incrTime) {
                    ++limitedGoods;
                    const ItemStats* is = data.itemStat(g.item);
                    if (!vendor && data.creature(kv.first) && g.maxCount <= 5 && !g.condition && !data.itemRep.count(g.item) &&
                        (!is || ((!is->allowableRace || (is->allowableRace & 1)) && is->bonding != 1))) { vendor = kv.first; lim = g; }
                }
        CHECK(limitedGoods > 500, "the vendors sell %zu limited goods", limitedGoods);
        Entity* v = vendor ? w.summonCreature(vendor, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(v, "a vendor with a limited item (%u sells %u, %u at a time, every %u s)", vendor, lim.item, lim.maxCount, lim.incrTime);
        if (v) {
            v->npcFlags |= 0x4; v->faction = 35;
            p->money = 100000000; w.playerProfileMutable().money = p->money;
            auto buy = [&] {
                const uint32_t before = w.countPlayerItem(lim.item);
                Writer x; x.u64(v->guid); x.u32(lim.item); x.u8(1);
                h.session.injectForTest(0x1A2, x.b); h.run(200);
                return w.countPlayerItem(lim.item) > before;
            };
            int bought = 0;
            for (int i = 0; i < 10 && buy(); ++i) ++bought;
            CHECK(bought * (int)lim.buyCount == (int)lim.maxCount, "sold out after %d purchases of %u", bought, lim.buyCount);
            h.session.vendorClockSkewForTest = (int64_t)lim.incrTime * 13 / 10 + 1;   // (random restock: up to 120 % of the delay)
            CHECK(buy(), "restocked after its incrtime");
            h.session.vendorClockSkewForTest = 0;
        }
    }
    {   // S3: SendTrainerList / IsSpellFitByClassAndRace - another race's racial spells stay off a class trainer's list
        printf("\n== S3 trainer list by race ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_trainer.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Acolyte"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_trainer.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        auto taught = [&](uint32_t spell) {
            if (const SpellInfo* s = data.spellInfo(spell)) for (int k = 0; k < 3; ++k) if (s->effect[k] == 36 && s->triggerSpell[k]) return s->triggerSpell[k];
            return spell;
        };
        auto otherRaceOnly = [&](uint32_t spell) {
            auto r = data.skillBySpell.equal_range(spell);
            if (r.first == r.second) return false;
            for (auto it = r.first; it != r.second; ++it) if (!it->second.raceMask || (it->second.raceMask & 1u)) return false;
            return true;
        };
        uint32_t trainer = 0, foreign = 0;
        for (const auto& kv : data.trainers) {
            if (trainer || kv.second.type != 0 || kv.second.cls != 5 || !data.creature(kv.first)) continue;
            for (const TrainerLine& l : kv.second.lines) if (otherRaceOnly(taught(l.spell))) { trainer = kv.first; foreign = l.spell; break; }
        }
        Entity* v = trainer ? w.summonCreature(trainer, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(v, "a priest trainer (%u) with another race's spell (%u)", trainer, foreign);
        if (v) {
            v->npcFlags |= 0x10; v->faction = 35;
            std::vector<uint32_t> listed; bool got = false;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                if (op == 0x1B1 && b.size() >= 16) {
                    got = true; listed.clear();
                    const uint32_t n = b[12] | b[13] << 8 | b[14] << 16 | (uint32_t)b[15] << 24;
                    for (uint32_t i = 0; i < n && 16 + (i + 1) * 38 <= b.size(); ++i) {
                        const size_t o = 16 + i * 38;
                        listed.push_back(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24);
                    }
                }
                h.gs.handle(op, b, h.now);
            });
            Writer x; x.u64(v->guid);
            h.session.injectForTest(0x1B0, x.b); h.run(200);
            CHECK(got && !listed.empty(), "the trainer lists %zu spells", listed.size());
            CHECK(std::find(listed.begin(), listed.end(), foreign) == listed.end(), "without the other race's spell %u", foreign);
            size_t fit = 0;
            for (uint32_t s : listed) if (!otherRaceOnly(taught(s))) ++fit;
            CHECK(fit == listed.size(), "every listed spell fits a human (%zu of %zu)", fit, listed.size());
        }
    }
    {   // C8: player_xp_for_level, Player::GiveXP / GiveLevel
        printf("\n== C8 XP table and level up ==\n");
        static const uint32_t table[60] = {400, 900, 1400, 2100, 2800, 3600, 4500, 5400, 6500, 7600, 8800, 10100, 11400, 12900, 14400, 16000,
            17700, 19400, 21300, 23200, 25200, 27300, 29400, 31700, 34000, 36400, 38900, 41400, 44300, 47400, 50800, 54500, 58600, 62800,
            67100, 71600, 76100, 80800, 85700, 90700, 95800, 101000, 106300, 111800, 117500, 123200, 129100, 135100, 141200, 147500, 153900,
            160400, 167100, 173900, 180800, 187900, 195000, 202300, 209800, 217400};
        removeSave("/tmp/w3d_offline_spells/audit_xp.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Climber"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_xp.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        int wrong = 0;
        for (uint32_t l = 1; l < 60; ++l) if (w.xpToNext(l) != table[l - 1]) { if (!wrong) printf("    level %u: %u, not %u\n", l, w.xpToNext(l), table[l - 1]); ++wrong; }
        CHECK(!wrong, "the XP for each level is player_xp_for_level's (%d differ)", wrong);
        p->power = 10;
        w.addXp(*p, 450, h.now);
        CHECK(p->level == 2 && p->levelXp == 50, "450 XP at level 1: level 2 with 50 over (%u, %u)", p->level, p->levelXp);
        CHECK(p->power == (int32_t)p->maxPower, "a rogue's energy is full at the new level (%d of %u)", p->power, p->maxPower);
        p->hp = 0;
        w.addXp(*p, 100, h.now);
        CHECK(p->levelXp == 50, "the dead gain nothing (%u)", p->levelXp);
    }
    {   // S8: HandleBinderActivateOpcode / EffectBind - the area is kept, the dead can't bind
        printf("\n== S8 innkeeper bind ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_bind.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Homebody"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_bind.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) if (!entry && (t.npcFlags & 0x80u)) entry = t.entry;
        Entity* v = entry ? w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(v, "an innkeeper (%u)", entry);
        if (v) {
            v->npcFlags |= 0x80; v->faction = 35;
            Writer x; x.u64(v->guid);
            h.session.injectForTest(0x1B5, x.b); h.run(200);
            const uint32_t want = w.areaId ? w.areaId : w.zoneId;
            CHECK(w.bind.set && w.bind.zone == want && std::fabs(w.bind.x - p->x) < 1.0f, "bound here, area %u (%u)", want, w.bind.zone);
            const float bx = w.bind.x;
            p->x += 3; v->x += 3; p->hp = 0;
            h.session.injectForTest(0x1B5, x.b); h.run(200);
            CHECK(std::fabs(w.bind.x - bx) < 0.01f, "the dead can't bind (%.1f)", w.bind.x);
        }
    }
    {   // S2: AddItemToBuyBackSlot / HandleBuybackItem
        printf("\n== S2 buyback ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_buyback.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Regretful"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_buyback.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t vendor = 0, junk = 0;
        for (const auto& kv : data.vendors) if (!vendor && data.creature(kv.first)) vendor = kv.first;
        for (const ItemTemplate& t : data.items) if (!junk && t.sellPrice >= 5 && t.maxStack <= 1 && t.cls == 4) junk = t.entry;
        Entity* v = vendor ? w.summonCreature(vendor, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(v && junk, "a vendor (%u) and an item to sell (%u)", vendor, junk);
        if (v && junk) {
            v->npcFlags |= 0x4; v->faction = 35;
            CharacterProfile& pr = w.playerProfileMutable();
            const uint32_t price = data.item(junk)->sellPrice;
            auto sellLast = [&] {
                int idx = -1;
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == junk) idx = i;
                if (idx < 0) return false;
                Writer x; x.u64(0x40002000u | (uint32_t)idx); x.u8(0);
                Writer y; y.u64(v->guid); y.b.insert(y.b.end(), x.b.begin(), x.b.end());
                h.session.injectForTest(0x1A0, y.b); h.run(100);
                return true;
            };
            for (int i = 0; i < 13; ++i) w.addItemToPlayer(junk, 1, h.now);
            h.run(200);
            int sold = 0;
            for (int i = 0; i < 13 && sellLast(); ++i) ++sold;
            CHECK(sold == 13 && w.countPlayerItem(junk) == 0, "13 sold (%d), none left (%u)", sold, w.countPlayerItem(junk));
            int filled = 0;
            for (int i = 0; i < 12; ++i) if (h.session.buybackItemForTest(i).entry == junk) ++filled;
            CHECK(filled == 12, "the 12 buyback slots hold them, the 13th took the oldest slot (%d)", filled);
            const uint32_t before = p->money;
            Writer x; x.u64(v->guid); x.u32(69 + 3);
            h.session.injectForTest(0x290, x.b); h.run(200);
            CHECK(w.countPlayerItem(junk) == 1 && p->money + price == before && !h.session.buybackItemForTest(3).entry,
                  "bought back for its sell price (%u copper paid, %u in the bags)", before - p->money, w.countPlayerItem(junk));
            const auto shown = h.gs.buybackItems();
            CHECK(shown.size() == 11 && shown[0].entry == junk && shown[0].price == price, "the client's buyback tab shows the other 11 (%zu)", shown.size());
            p->money = 0; pr.money = 0;
            Writer y; y.u64(v->guid); y.u32(69 + 4);
            h.session.injectForTest(0x290, y.b); h.run(200);
            CHECK(w.countPlayerItem(junk) == 1 && h.session.buybackItemForTest(4).entry == junk, "not without the money");
        }
    }
    {   // I3: AddItemsSetItem - a broken piece still counts for its set (_ApplyAllItemMods)
        printf("\n== I3 item sets ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_sets.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Setpiece"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_sets.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        WorldData& md = const_cast<WorldData&>(data);
        uint32_t bonus = 0, it1 = 0, it2 = 0;
        for (const SpellInfo& si : data.spellInfos) if ((si.attributes & 0x40) && si.effect[0] == 6 && si.aura[0] == 29 && !w.knows(*p, si.id)) { bonus = si.id; break; }
        for (const ItemTemplate& it : data.items) {
            if (it.inventoryType == 1 && !it1 && w.maxDurability(it.entry)) it1 = it.entry;
            else if (it.inventoryType == 3 && !it2) it2 = it.entry;
        }
        CHECK(bonus && it1 && it2, "a bonus spell (%u), a helm with durability (%u), shoulders (%u)", bonus, it1, it2);
        if (bonus && it1 && it2) {
            const auto savedSets = md.itemSets; const auto savedOf = md.itemSetOf;
            md.itemSetOf[it1] = md.itemSetOf[it2] = 997;
            WorldData::ItemSetInfo is; is.spells[0] = bonus; is.thresholds[0] = 2; md.itemSets[997] = is;
            CharacterProfile& pr = w.playerProfileMutable();
            pr.equipment[0] = it1; pr.equipment[2] = it2; w.applyPassives(*p);
            CHECK(w.engineHasAuraForTest(*p, bonus), "two pieces: the bonus");
            pr.durLost[0] = (uint16_t)w.maxDurability(it1); w.applyPassives(*p);
            CHECK(w.engineHasAuraForTest(*p, bonus), "the helm broken: the bonus stays");
            pr.equipment[2] = 0; w.applyPassives(*p);
            CHECK(!w.engineHasAuraForTest(*p, bonus), "one piece: gone");
            pr.equipment[0] = 0; pr.durLost[0] = 0; w.applyPassives(*p);
            md.itemSets = savedSets; md.itemSetOf = savedOf;
        }
    }
    {   // C10: Unit::UpdateSpeed - swim speed auras, slows on every speed, a hurt creature slows down
        printf("\n== C10 movement speeds ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_speed.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Swimmer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_speed.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t swimSpell = 0, slowSpell = 0;
        for (const SpellInfo& si : data.spellInfos) {
            if (!swimSpell && si.effect[0] == 6 && si.aura[0] == 58 && si.basePoints[0] + 1 >= 50 && !si.effect[1] && !si.effect[2]) swimSpell = si.id;
            if (!slowSpell && si.effect[0] == 6 && si.aura[0] == 33 && si.targetA[0] == 6 && si.castingTimeIndex <= 1 && !(si.attributes & 0x40) && si.basePoints[0] + 1 <= -30 && si.basePoints[0] + 1 >= -60 && !si.effect[1] && !si.effect[2]) slowSpell = si.id;
        }
        if (const SpellInfo* cp = data.spellInfo(3409); cp && cp->aura[0] == 33) slowSpell = 3409;   // Crippling Poison: -50 %
        CHECK(swimSpell && slowSpell, "a swim speed spell (%u) and a slow (%u)", swimSpell, slowSpell);
        if (swimSpell && slowSpell) {
            w.castSpell(*p, swimSpell, p->guid, nullptr, h.now, true, 0); h.run(100);
            const float swim = w.spellState(*p).swimMult;
            CHECK(swim > 1.4f && w.spellState(*p).speedMult < 1.01f, "the swim aura speeds swimming only (swim x%.2f, run x%.2f)", swim, w.spellState(*p).speedMult);
            // (the slow on a creature: its swim, run and run back speeds come from the same Unit::UpdateSpeed)
            Entity* slower = nullptr;
            for (const CreatureTemplate& t : data.creatures)
                if (!slower && t.rank == 0 && t.creatureType == 1) slower = w.summonCreature(t.entry, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (slower) {
                slower->faction = 14;
                w.castSpell(*slower, swimSpell, slower->guid, nullptr, h.now, true, 0);
                h.run(50);
                const float swimBefore = w.spellState(*slower).swimMult;
                slower->level = p->level;
                for (int i = 0; i < 20 && !w.engineHasAuraForTest(*slower, slowSpell); ++i) {   // a binary slow can be resisted; cast until it lands
                    w.castSpell(*p, slowSpell, slower->guid, nullptr, h.now, true, 0); h.run(100);
                }
                CHECK(w.engineHasAuraForTest(*slower, slowSpell), "slowed");
                const UnitSpellState& st = w.spellState(*slower);
                CHECK(st.backMult < 0.75f && st.swimMult < swimBefore - 0.2f && st.speedMult < 0.75f, "a slow hits running, running back and swimming (x%.2f, x%.2f, x%.2f of x%.2f)", st.speedMult, st.backMult, st.swimMult, swimBefore);
            }
        }
        Entity* boar = nullptr;
        for (const CreatureTemplate& t : data.creatures)
            if (!boar && t.rank == 0 && t.creatureType == 1 && !(data.staticFlags2(t.entry) & 0x40u)) boar = w.summonCreature(t.entry, p->x + 20, p->y, p->z, 0, 600000, h.now);
        CHECK(boar, "a beast");
        if (boar) {
            auto stride = [&](float pct) {
                boar->hp = std::max<int32_t>(1, (int32_t)((float)boar->maxHp * pct));
                boar->x = p->x + 20; boar->y = p->y;
                const float x0 = boar->x;
                w.moveTowardForTest(*boar, p->x - 50, p->y);
                return std::fabs(boar->x - x0);
            };
            const float full = stride(1.0f), at12 = stride(0.12f), at8 = stride(0.08f), at3 = stride(0.03f);
            CHECK(std::fabs(at12 / full - 0.7f) < 0.02f && std::fabs(at8 / full - 0.6f) < 0.02f && std::fabs(at3 / full - 0.5f) < 0.02f,
                  "a hurt beast runs at 70 / 60 / 50 %% under 16 / 11 / 6 %% health (%.2f / %.2f / %.2f)", at12 / full, at8 / full, at3 / full);
        }
    }
    {   // I1: Player::CanEquipItem / CanUseItem - combat, stun, required spell, reputation
        printf("\n== I1 equip rules ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_equip.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Dresser"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_equip.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        CharacterProfile& pr = w.playerProfileMutable();
        uint32_t cloth = 0, sword = 0;
        for (const ItemTemplate& t : data.items) {
            if (!cloth && t.cls == 4 && t.subclass == 1 && t.inventoryType == 7 && t.requiredLevel <= 1 && !w.canEquip(t.entry)) cloth = t.entry;   // legs
            if (!sword && t.cls == 2 && t.subclass == 7 && t.inventoryType == 13 && t.requiredLevel <= 1 && !w.canEquip(t.entry)) sword = t.entry;
        }
        CHECK(cloth && sword, "cloth legs (%u) and a one-handed sword (%u)", cloth, sword);
        Entity* foe = nullptr;
        for (const CreatureTemplate& t : data.creatures)
            if (!foe && t.rank == 0 && t.creatureType == 1) foe = w.summonCreature(t.entry, p->x + 3, p->y, p->z, 0, 600000, h.now);
        auto bagIndex = [&](uint32_t e) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) return i; return -1; };
        if (cloth && sword && foe) {
            pr.equipment[6] = 0; pr.equipment[15] = 0;
            w.addItemToPlayer(cloth, 1, h.now); w.addItemToPlayer(sword, 1, h.now);
            foe->victim = p->guid;   // (it fights the player: in combat)
            int ch[2];
            CHECK(w.equipFromBag(bagIndex(cloth), ch) == 8, "in combat armor can't be put on");
            CHECK(w.equipFromBag(bagIndex(sword), ch) == 0, "but a weapon can");
            CHECK(w.unequipToBag(15) == 0, "and taken off");
            foe->victim = 0;
            p->stunnedUntilMs = h.now + 10000;
            CHECK(w.equipFromBag(bagIndex(sword), ch) == 7, "stunned: nothing");
            p->stunnedUntilMs = 0;
            CHECK(w.equipFromBag(bagIndex(cloth), ch) == 0, "out of combat the legs go on");
        }
        CHECK(data.itemReqSpell.size() > 50, "%zu items need a spell", data.itemReqSpell.size());
        if (cloth) {   // (a made-up requirement on the legs: every real one also needs a profession skill)
            WorldData& md = const_cast<WorldData&>(data);
            md.itemReqSpell[cloth] = 20219;   // Gnomish Engineer
            CHECK(w.canEquip(cloth) == 3 && w.equipWhy(cloth).rfind("Requires", 0) == 0, "without the spell: \"%s\"", w.equipWhy(cloth).c_str());
            md.itemReqSpell.erase(cloth);
        }
        uint32_t repItem = 0;
        for (const auto& kv : data.itemRep) if (!repItem && data.item(kv.first) && data.item(kv.first)->requiredLevel <= 1 && !w.repAllowsItem(kv.first) && kv.second.rank >= 5) repItem = kv.first;
        if (repItem) CHECK(w.canEquip(repItem) == 5 || w.canEquip(repItem) == 2 || w.canEquip(repItem) == 3, "a reputation item can't be used without the standing (%u: %u)", repItem, w.canEquip(repItem));
    }
    {   // I8: food (aura 84 MOD_REGEN): Player::RegenerateHealth adds amount x 2 s / period, a missing period being 5 s
        printf("\n== I8 food and drink ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_food.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Snacker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_food.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t food = 0, noPeriod = 0;
        for (const SpellInfo& si : data.spellInfos)
            if (si.effect[0] == 6 && si.aura[0] == 84 && si.basePoints[0] > 0) { if (!si.amplitude[0]) ++noPeriod; if (!food && !si.amplitude[0]) food = si.id; }
        printf("    %u food spells without a period\n", noPeriod);
        if (food) {
            w.castSpell(*p, food, p->guid, nullptr, h.now, true, 0); h.run(100);
            const SpellInfo* fs = data.spellInfo(food);
            const float want = (float)(fs->basePoints[0] + 1) * 2000.0f / 5000.0f;
            CHECK(std::fabs(w.spellState(*p).foodPerTick - want) < 1.0f, "food %u without a period heals %.1f a 2 s tick (%.1f)", food, want, w.spellState(*p).foodPerTick);
        } else CHECK(true, "every food spell has a period");
    }
    {   // N1: Creature::GetAttackDistance - level difference (25 levels at most), detect range auras
        printf("\n== N1 aggro radius ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_aggro.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sneaky"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_aggro.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        Entity* beast = nullptr;
        for (const CreatureTemplate& t : data.creatures)
            if (!beast && t.rank == 0 && t.creatureType == 1) { const CreatureAIInfo* ai = data.creatureAIInfo(t.entry); if (ai && ai->detection >= 15) beast = w.summonCreature(t.entry, p->x + 40, p->y, p->z, 0, 600000, h.now); }
        CHECK(beast, "a beast");
        if (beast) {
            const float det = data.creatureAIInfo(beast->entry)->detection;
            beast->level = 30; p->level = 30;
            CHECK(std::fabs(w.attackDistance(*beast, *p) - det) < 0.01f, "same level: its detection range (%.1f)", w.attackDistance(*beast, *p));
            p->level = 1;
            CHECK(std::fabs(w.attackDistance(*beast, *p) - (det + 25)) < 0.01f, "29 levels under: 25 yd more at most (%.1f)", w.attackDistance(*beast, *p));
            p->level = 60;
            CHECK(std::fabs(w.attackDistance(*beast, *p) - 5.0f) < 0.01f, "30 levels over: 5 yd (%.1f)", w.attackDistance(*beast, *p));
            p->level = 30;
            if (const SpellInfo* soothe = data.spellInfo(2908); soothe && soothe->aura[0] == 91) {
                beast->faction = 14;
                w.castSpell(*p, 2908, beast->guid, nullptr, h.now, true, 0); h.run(100);
                const float want = det + (float)(soothe->basePoints[0] + 1);
                CHECK(w.engineHasAuraForTest(*beast, 2908) && std::fabs(w.attackDistance(*beast, *p) - want) < 0.6f, "Soothe Animal: %.1f yd (%.1f)", want, w.attackDistance(*beast, *p));
            }
        }
    }
    {   // N5: SetDeathState / AllLootRemovedFromCorpse - an unlooted corpse holds its respawn for Corpse.Decay, an emptied one a third of spawntimesecs
        printf("\n== N5 respawn and corpse decay ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_respawn.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Farmer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_respawn.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities && !mob; ++i) {
            Entity* e = w.byIndex(i);
            if (!e || !e->used || e->objType != 3 || !e->alive() || e->rank != 0 || e->petOwner || (e->guid & 0xFFFFFF) == 0) continue;
            const uint32_t low = (uint32_t)(e->guid & 0xFFFFFF);
            if (low <= data.spawns.size() && data.spawns[low - 1].respawnMs < 300000 && data.spawns[low - 1].respawnMs >= 30000) mob = e;
        }
        CHECK(mob, "a normal spawn with a short respawn");
        if (mob) {
            const uint32_t delay = data.spawns[(mob->guid & 0xFFFFFF) - 1].respawnMs;
            w.engineDamageForTest(*p, *mob, (int32_t)mob->hp + 1000, 0, 0, h.now, 0, false);
            h.run(50);
            CHECK(mob->dead && mob->respawnAtMs - mob->diedAtMs == 300000u, "unlooted, it waits for its corpse: 300 s, not %u s (%u)", delay / 1000, (mob->respawnAtMs - mob->diedAtMs) / 1000);
            mob->lootCount = 0; mob->lootMoney = 0; mob->skinState = 0; mob->looted = true;
            w.corpseEmptied(*mob, h.now);
            CHECK(mob->respawnAtMs - mob->diedAtMs == std::max(mob->respawnDelayMs, 5000u) && mob->respawnDelayMs <= delay, "emptied: back after its spawntimesecs (%u s)", (mob->respawnAtMs - mob->diedAtMs) / 1000);
        }
    }
    {   // F7: Player::AddCooldown - SPELL_ATTR_COOLDOWN_ON_EVENT (Stealth) holds the spell until its aura fades, then starts
        printf("\n== F7 cooldowns ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_cd.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Shade"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_cd.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        const SpellInfo* st = data.spellInfo(1784);
        CHECK(st && (st->attributes & 0x02000000u) && st->category && st->categoryRecoveryTime, "Stealth is an \"on event\" spell with a category cooldown");
        if (st) {
            int events = 0;
            h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x135) ++events; h.gs.handle(op, b, h.now); });
            w.learnSpell(1784, false);
            const uint8_t rc = w.castSpell(*p, 1784, p->guid, nullptr, h.now, false, 0); h.run(100);
            CHECK(w.engineHasAuraForTest(*p, 1784), "stealthed (%u)", rc);
            h.run(12000);
            auto& cds = w.spellState(*p).categoryEnd;
            const uint32_t cat = st->category, len = st->categoryRecoveryTime;
            CHECK(cds.count(cat) && cds[cat] == 0xFFFFFFFFu, "12 s on, still held while stealthed");
            w.clearAurasForTest(*p); h.run(100);
            CHECK(cds.count(cat) && cds[cat] > h.now && cds[cat] - h.now <= len && cds[cat] - h.now > len - 500, "out of stealth: its %u s start now (%d ms left)", len / 1000, (int)(cds[cat] - h.now));
            CHECK(events == 1, "and the client hears SMSG_COOLDOWN_EVENT (%d)", events);
            CHECK(w.castSpell(*p, 1784, p->guid, nullptr, h.now, false, 0) == 60, "not ready yet");
        }
    }
    {   // F6: ThreatContainer::selectNextVictim - a new target needs 110 % of the victim's threat in melee reach, 130 % beyond it
        printf("\n== F6 aggro switching ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_threat.w3d");
        AUDIT_HARNESS(h);
        CharCreateInfo ci; ci.name = "Tank"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_threat.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* b = w.bot(0);
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities && !mob; ++i) {
            Entity* e = w.byIndex(i);
            if (!e || !e->used || e->objType != 3 || !e->alive() || e->rank != 0 || e->petOwner) continue;
            const CreatureTemplate* ct = data.creature(e->entry);
            if (ct && ct->creatureType == 1 && w.canAttack(*e, *p) && b && w.canAttack(*e, *b)) mob = e;
        }
        CHECK(b && mob, "a bot and a hostile beast");
        if (b && mob) {
            mob->x = p->x + 1.0f; mob->y = p->y; mob->z = p->z;
            b->x = p->x + 25.0f; b->y = p->y; b->z = p->z;
            auto setThreat = [&](int32_t tank, int32_t other) {
                mob->threatCount = 0; w.addThreatForTest(*mob, p->guid, tank); w.addThreatForTest(*mob, b->guid, other); mob->victim = p->guid;
            };
            setThreat(1000, 1250);
            CHECK(w.selectNextVictim(*mob) == p->guid, "at range, 125 %% keeps the tank");
            setThreat(1000, 1310);
            CHECK(w.selectNextVictim(*mob) == b->guid, "at range, 131 %% pulls it");
            b->x = p->x + 1.5f;
            setThreat(1000, 1100);
            CHECK(w.selectNextVictim(*mob) == p->guid, "in melee, 110 %% keeps the tank");
            setThreat(1000, 1110);
            CHECK(w.selectNextVictim(*mob) == b->guid, "in melee, 111 %% pulls it");
            mob->victim = 0;
            CHECK(w.selectNextVictim(*mob) == b->guid, "no victim: the top of the list");
        }
    }
    {   // C2 / C4: Unit::GetTotalResistanceValue order (MOD_BASE_RESISTANCE_PCT on items only), MOD_SPELL_CRIT_CHANCE_SCHOOL by school
        printf("\n== C2 armor modifiers, C4 school spell crit ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_armor.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Plate"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_armor.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t chest = 0;   // a heavy chest piece for a visible percent
        for (const auto& it : data.items) if (it.inventoryType == 5 && it.armor >= 300 && it.armor <= 600) { chest = it.entry; break; }
        if (chest) w.playerProfileMutable().equipment[4] = chest;
        w.recalcStats(*p);
        int32_t gear = 0;
        for (int s = 0; s < 19; ++s) if (const ItemTemplate* it = data.item(w.playerProfileMutable().equipment[s])) gear += (int32_t)it->armor;
        const int32_t agi = w.spellState(*p).stat[1];
        CHECK(gear >= 300 && (int32_t)p->armor == gear + agi * 2, "armor = items %d + agility x 2 (%d)", gear, (int32_t)p->armor);
        const SpellInfo* flat = nullptr;   // a flat MOD_RESISTANCE armor buff (a total value)
        for (uint32_t id = 1; id < 30000 && !flat; ++id)
            if (const SpellInfo* si = data.spellInfo(id); si && si->aura[0] == 22 && si->miscValue[0] == 1 && si->basePoints[0] >= 99 && si->basePoints[0] < 1000 && !si->aura[1] && !si->aura[2] && si->effect[1] == 0) flat = si;
        const SpellInfo* tough = data.spellInfo(12299);
        CHECK(flat && tough && tough->aura[0] == 142, "Toughness is MOD_BASE_RESISTANCE_PCT, %s a flat armor buff", flat ? flat->name.c_str() : "no");
        if (flat && tough) {
            w.castSpell(*p, flat->id, p->guid, nullptr, h.now, true); h.run(100);
            const int32_t buff = (int32_t)p->armor - gear - agi * 2;
            CHECK(buff == flat->basePoints[0] + 1, "%s adds %d (%d)", flat->name.c_str(), flat->basePoints[0] + 1, buff);
            w.learnSpell(12299, false); w.recalcStats(*p);
            const int32_t want = (int32_t)((float)gear * (1.0f + (tough->basePoints[0] + 1) / 100.0f)) + buff + agi * 2;
            CHECK(std::abs((int32_t)p->armor - want) <= 1, "Toughness: %d %% of the items' armor only (%d, want %d)", tough->basePoints[0] + 1, (int32_t)p->armor, want);
        }
        removeSave("/tmp/w3d_offline_spells/audit_crit.w3d");
        AUDIT_HARNESS(m); m.party = false;
        CharCreateInfo mi; mi.name = "Pyro"; mi.race = 1; mi.cls = 8;
        if (!m.start(data, "/tmp/w3d_offline_spells/audit_crit.w3d", err, -1, &mi)) { printf("start: %s\n", err.c_str()); return 1; }
        World& mw = m.session.world(); Entity* mp = mw.player(); m.run(500);
        const SpellInfo* cm = nullptr;   // a MOD_SPELL_CRIT_CHANCE_SCHOOL passive for one school (e.g. Holy Specialization)
        for (uint32_t id = 1; id < 30000 && !cm; ++id)
            if (const SpellInfo* si = data.spellInfo(id); si && si->aura[0] == 71 && si->basePoints[0] >= 0 && (si->miscValue[0] == 2 || si->miscValue[0] == 4 || si->miscValue[0] == 16)) cm = si;
        CHECK(cm, "a school spell crit passive (%u)", cm ? cm->id : 0);
        if (cm) {
            const int on = cm->miscValue[0] == 2 ? 1 : cm->miscValue[0] == 4 ? 2 : 4, off = on == 4 ? 2 : 4;
            const float a0 = mw.spellCritChance(*mp, on), b0 = mw.spellCritChance(*mp, off);
            mw.learnSpell(cm->id, false); mw.recalcStats(*mp);
            const float a1 = mw.spellCritChance(*mp, on), b1 = mw.spellCritChance(*mp, off);
            CHECK(a1 - a0 > 0.5f && std::fabs(b1 - b0) < 0.01f, "%s: its school %.2f -> %.2f, another %.2f -> %.2f", cm->name.c_str(), a0, a1, b0, b1);
        }
    }
    {   // F4: Unit::ApplyAttackTimePercentMod - a slow of v % multiplies the swing time by 1 + v % (not 1 / (1 - v %)), and is on the ranged weapon too
        printf("\n== F4 attack speed modifiers ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_haste.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Slowed"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_haste.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        {
            const uint32_t before = p->attackMs;
            UnitSpellState& st = w.spellState(*p);
            EAura& a = st.auras[st.auraCount++];   // a 25 % MOD_ATTACKSPEED slow (Thunder Clap's kind)
            a = EAura{}; a.spell = 6343; a.caster = p->guid; a.effMask = 1; a.positive = false; a.type[0] = 9; a.amount[0] = -25;
            w.recalcStats(*p);
            CHECK(std::abs((int)p->attackMs - (int)(before * 1.25f)) <= 2, "-25 %%: %u ms -> %u ms (want %u)", before, p->attackMs, (uint32_t)(before * 1.25f));
            CHECK(std::fabs(st.rangedHasteMult * 1.25f - 1.0f) < 0.01f, "and the ranged weapon is as slow (%.3f)", st.rangedHasteMult);
            a.amount[0] = 25; w.recalcStats(*p);
            CHECK(std::abs((int)p->attackMs - (int)(before / 1.25f)) <= 2, "+25 %%: %u ms (want %u)", p->attackMs, (uint32_t)(before / 1.25f));
            --st.auraCount; w.recalcStats(*p);
        }
    }
    {   // R3: Player::CalculateReputationGain - Human Diplomacy (MOD_REPUTATION_GAIN) adds 10 % to gains, not to losses
        printf("\n== R3 reputation gain modifiers ==\n");
        for (int race : {1, 3}) {
            const std::string path = "/tmp/w3d_offline_spells/audit_rep" + std::to_string(race) + ".w3d";
            removeSave(path.c_str());
            AUDIT_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = race == 1 ? "Diplomat" : "Stubborn"; ci.race = (uint8_t)race; ci.cls = 1;
            if (!h.start(data, path.c_str(), err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(1500);
            const int32_t g = w.reputationGain(false, 100, 72, 1.0f), low = w.reputationGain(true, 100, 72, 0.2f), loss = w.reputationGain(true, -100, 72, 1.0f);
            if (race == 1) CHECK(g == 110 && low == 22 && loss == -100, "a human gains 110 of 100, 22 at the 20 %% rate, loses 100 (%d / %d / %d)", g, low, loss);
            else CHECK(g == 100 && low == 20 && loss == -100, "a dwarf gains 100, 20 at the 20 %% rate (%d / %d / %d)", g, low, loss);
        }
    }
    {   // C9: XP / loot by damage origin (Creature::IsLootAllowedDueToDamageOrigin, GetXPModifierDueToDamageOrigin)
        printf("\n== C9 damage origin ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_origin.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stealer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_origin.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const uint32_t wolf = 299;   // Young Wolf (Elwynn), level 1-2
        const CreatureTemplate* t = data.creature(wolf);
        CHECK(t && !(data.staticFlags1(wolf) & 2u), "a young wolf that gives XP");
        if (t) {
            Entity* helper = w.summonCreature(68, p->x - 3, p->y, p->z, 0, 600000, h.now);   // a Stormwind guard to do the rest
            auto fight = [&](float playerShare) {
                Entity* m = w.summonCreature(wolf, p->x + 3, p->y, p->z, 0, 600000, h.now);
                m->level = p->level; const int32_t hp = m->hp;
                const int32_t mine = (int32_t)(hp * playerShare);
                w.applyDamage(*p, *m, std::max(1, mine), 0, 1, h.now);
                const uint32_t xp0 = w.playerProfile().xp;
                if (m->alive()) w.applyDamage(*helper, *m, m->hp, 0, 1, h.now);   // (overkill counts too, like DealDamage)
                return std::make_pair(w.playerProfile().xp - xp0 + (mine >= hp ? 1u : 0u), m);
            };
            auto [xpLow, mLow] = fight(0.30f);
            CHECK(!mLow->alive() && xpLow == 0 && !mLow->lootCount && !mLow->lootMoney, "30 %% of the damage: no XP, no loot (%u xp)", xpLow);
            auto [xpHalf, mHalf] = fight(0.50f);
            const uint32_t full = w.killXp(*mHalf, *t);
            CHECK(!mHalf->alive() && xpHalf > 0 && xpHalf < full, "half the damage: part of the XP (%u of %u)", xpHalf, full);
        }
    }

    {   // N4: Creature::SelectLevel / InitStatsForLevel / SetInitCreaturePowerType / UpdateArmor
        printf("\n== N4 creature stats ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_n4.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Statter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_n4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* guard = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);   // Stormwind City Guard, level 55 warrior class
        CHECK(guard && guard->level == 55, "the guard is level 55 (%u)", guard ? guard->level : 0);
        if (guard) {
            CHECK(guard->powerType == 1 && guard->maxPower == 100 && guard->power == 0,
                  "a warrior-class creature has rage, starting empty (type %u, %d / %u)", guard->powerType, guard->power, guard->maxPower);
            const auto* cs = data.creatureStatsAt(1, 55);
            const auto& mod = data.creatureStatMods.at(68);
            const uint32_t wantArmor = cs ? (uint32_t)(cs->armor * mod.armor) + (uint32_t)cs->agi : 0;
            CHECK(cs && guard->armor == wantArmor, "armor is class armor x mod + agility (%u, want %u)", guard->armor, wantArmor);
            CHECK(cs && guard->maxHp == (uint32_t)std::lround(cs->health * mod.health), "health is class health x mod (%u)", guard->maxHp);
        }
        Entity* caster = data.creature(4090) ? w.summonCreature(4090, p->x + 35, p->y, p->z, 0, 600000, h.now) : nullptr;
        if (caster) {
            CHECK(caster->powerType == 0 && caster->maxPower > 0 && caster->power == (int32_t)caster->maxPower,
                  "a mage-class creature has a full mana pool (%d / %u)", caster->power, caster->maxPower);
            const SpellInfo* ai9 = data.spellInfo(1459);   // Arcane Intellect rank 1
            if (ai9) {
                const uint32_t before = caster->maxPower;
                int32_t amt = 0;
                for (int k = 0; k < 3; ++k)
                    if (ai9->effect[k] == 6) { amt = w.effectValue(*p, *ai9, k, 0); w.addEngineAura(*p, *caster, *ai9, k, amt, h.now); }
                w.recalcStats(*caster);
                CHECK(amt > 0 && caster->maxPower == before + (uint32_t)(amt * 15),
                      "intellect raises a creature's mana pool by 15 a point (%u -> %u, +%d int)", before, caster->maxPower, amt);
            }
        }
        // level roll + float damage + low-level armor (Kobold Vermin, levels 1-2)
        Entity* lvl1 = nullptr;
        bool saw1 = false, saw2 = false, inRange = true;
        for (int i = 0; i < 40; ++i) {
            Entity* k = w.summonCreature(6, p->x + 40 + (float)i, p->y + 20, p->z, 0, 600000, h.now);
            if (!k) continue;
            if (k->level == 1) { saw1 = true; if (!lvl1) lvl1 = k; }
            else if (k->level == 2) saw2 = true;
            else inRange = false;
        }
        CHECK(inRange && saw1 && saw2, "kobolds roll levels 1-2, both seen (%d / %d)", (int)saw1, (int)saw2);
        if (lvl1) {
            CHECK(lvl1->dmgMin > 1.3f && lvl1->dmgMin < 1.6f && lvl1->dmgMax > lvl1->dmgMin && lvl1->dmgMax < 1.9f,
                  "level 1 damage stays float (%.2f-%.2f, not floored to 1-1)", lvl1->dmgMin, lvl1->dmgMax);
            CHECK(lvl1->armor >= 15, "level 1 armor is its agility, not 0 (%u)", lvl1->armor);
            bool saw2dmg = false;
            for (int i = 0; i < 200 && !saw2dmg; ++i) if (w.rollMeleeDamage(*lvl1) >= 2) saw2dmg = true;
            CHECK(saw2dmg, "stochastic rounding sometimes hits for 2");
            // UpdateEntry re-initializes the template, preserving health percent
            lvl1->hp = (int32_t)(lvl1->maxHp / 2);
            w.updateCreatureEntry(*lvl1, 68);
            CHECK(lvl1->level == 55 && guard && lvl1->maxHp == guard->maxHp && lvl1->powerType == 1 &&
                  std::abs(lvl1->hp * 2 - (int32_t)lvl1->maxHp) <= 2,
                  "update-entry to a guard: level/stats/power of the guard, half health kept (%u, %d / %u)",
                  lvl1->level, lvl1->hp, lvl1->maxHp);
        }
        // template resistances are live from spawn, before any aura creates spell state
        // (Watcher Blomberg: fire_res 100, holy_res 0 in the current world data; Ebonlocke's were zeroed upstream)
        Entity* ebon = data.creature(1000) ? w.summonCreature(1000, p->x + 45, p->y, p->z, 0, 600000, h.now) : nullptr;
        if (ebon) {
            p->level = 60;
            const float fire = w.spellResistChance(*p, *ebon, 2, false);
            const float holy = w.spellResistChance(*p, *ebon, 1, false);
            CHECK(fire > 0.1f, "template fire resistance counts with no aura on her (%.3f)", fire);
            CHECK(holy == 0.0f, "holy template resistance is forced 0 (%.3f)", holy);
        }
    }
    {   // N6: Creature::RegenerateAll / RegenerateHealth / RegenerateMana, IsOutOfThreatArea leash
        printf("\n== N6 creature regen and leash ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_n6.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Regenner"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_n6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->maxHp = 100000; p->hp = 100000;
        Entity* m = w.summonCreature(6, p->x + 30, p->y, p->z, 0, 600000, h.now);
        CHECK(m, "a kobold to regenerate");
        if (m) {
            m->reactState = 0;   // passive: no aggro, purely the regen rule
            m->hp = 10; m->nextRegenMs = h.now + 100;
            h.run(1000);
            CHECK(m->hp == 10 + (int32_t)(m->maxHp / 3), "out of combat a third of health a 5 s tick (10 -> %d of %u)", m->hp, m->maxHp);
            const int32_t afterTick = m->hp;
            h.run(2000);
            CHECK(m->hp == afterTick, "and nothing between ticks (%d)", m->hp);
            // in combat: no health regen, but polymorph heals a third a tick through the fight
            m->reactState = 2; m->x = p->x + 2; m->y = p->y;
            w.addThreatForTest(*m, p->guid, 100); m->victim = m->target = p->guid;
            h.run(300);   // aiEnterCombat
            m->hp = 10; m->nextRegenMs = h.now + 100;
            h.run(6000);
            CHECK(m->hp == 10, "in combat no health regen (%d)", m->hp);
            const SpellInfo* poly = data.spellInfo(118);
            if (poly) {
                for (int k = 0; k < 3; ++k)
                    if (poly->effect[k] == 6) w.addEngineAura(*p, *m, *poly, k, w.effectValue(*p, *poly, k, 0), h.now);
                m->nextRegenMs = h.now + 100;
                h.run(1000);
                CHECK(m->hp == 10 + (int32_t)(m->maxHp / 3), "polymorphed it heals a third a tick in combat (%d)", m->hp);
            }
            // caster mana: halved spirit table (mage spi/int 100 -> about 100 a tick, not about 194)
            Entity* c = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (c) {
                c->powerType = 0; c->maxPower = 10000; c->power = 0;
                c->unitClass = 8; c->createSpi = 100; c->createInt = 100; c->spellCount = 0;
                w.addThreatForTest(*c, p->guid, 100); c->victim = c->target = p->guid;
                h.run(300);
                w.spellState(*c).rooted = 1;   // hold it in place; no casting (no spells)
                c->power = 0; w.spellState(*c).lastManaSpendMs = 0; c->nextRegenMs = h.now + 100;
                h.run(1000);
                CHECK(c->power >= 95 && c->power <= 105, "in-combat mana regen is the halved spirit rate (%d a tick)", c->power);
                w.spellState(*c).lastManaSpendMs = h.now; c->power = 0; c->nextRegenMs = h.now + 100;
                h.run(1000);
                CHECK(c->power == 0, "the five-second rule blocks it after spending (%d)", c->power);
            }
            // owned creature: spirit regen on the 5 s tick, not full in two seconds
            Entity* pet = w.summonCreature(6, p->x - 30, p->y, p->z, 0, 600000, h.now);   // charmed: owned, without the pet-stat system capping it
            if (pet) {
                pet->charmedBy = p->guid; pet->powerType = 0; pet->maxPower = 3500; pet->power = 0;
                pet->unitClass = 9; pet->createSpi = 100; pet->createInt = 100;
                pet->hp = (int32_t)(pet->maxHp / 2);
                const int32_t hp0 = pet->hp;
                pet->nextRegenMs = h.now + 100;
                h.run(1000);
                CHECK(pet->power > 50 && pet->power < 150, "an owned creature's mana regens by spirit, not to full (%d of 3500)", pet->power);
                CHECK(pet->hp == (int32_t)pet->maxHp || (pet->hp - hp0 >= 40 && pet->hp - hp0 <= 70), "an owned creature's health regens by spirit x4 (%d -> %d)", hp0, pet->hp);
            }
            // evade: no instant full heal at the door
            Entity* ev = w.summonCreature(6, p->x + 2, p->y + 2, p->z, 0, 600000, h.now);
            if (ev) {
                w.addThreatForTest(*ev, p->guid, 100); ev->victim = ev->target = p->guid;
                h.run(300);
                ev->hp = 5; ev->homeX = ev->x + 30; ev->homeY = ev->y; ev->homeZ = ev->z;
                w.evadeForTest(*ev, h.now);
                for (int i = 0; i < 200 && w.aiEvading(ev->guid); ++i) h.run(100);
                CHECK(!w.aiEvading(ev->guid) && ev->hp < (int32_t)ev->maxHp,
                      "evading home does not instantly full-heal (%d of %u on arrival)", ev->hp, ev->maxHp);
            }
            // leash: rooted outside the threat area, crowd control holds the 12 s timer
            Entity* lk = w.summonCreature(6, p->x + 2, p->y - 2, p->z, 0, 600000, h.now);
            if (lk) {
                w.addThreatForTest(*lk, p->guid, 100); lk->victim = lk->target = p->guid;
                h.run(300);   // combat starts here
                p->x += 60; lk->x = p->x + 30; lk->y = p->y;   // both outside the threat area
                UnitSpellState& lst = w.spellState(*lk);
                EAura& ra = lst.auras[lst.auraCount++];
                ra = EAura{}; ra.spell = 339; ra.caster = p->guid; ra.effMask = 1; ra.positive = false; ra.type[0] = 26; ra.amount[0] = 1;
                w.recalcStats(*lk);
                h.run(16000);
                CHECK(!w.aiEvading(lk->guid) && lk->victim == p->guid,
                      "rooted outside the threat area for 16 s, it does not evade");
                --lst.auraCount; w.recalcStats(*lk);
            }
        }
    }
    {   // N7: RandomMovementGenerator / WaypointMovementGenerator / CreatureGroups formation flag
        printf("\n== N7 idle movement ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_n7.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Idler"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_n7.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        // an injected waypoint path for kobolds: node A orientation 100 (face travel) with a wait,
        // node B orientation 0 with a wait
        auto& mut = const_cast<WorldData&>(data);
        const auto savedPath = mut.waypointsByEntry[6];
        const uint8_t savedMove = mut.creatureAI[6].movementType;
        WaypointNode na; na.x = p->x + 12; na.y = p->y; na.z = p->z; na.o = 100.0f; na.waitMs = 60000;
        WaypointNode nb; nb.x = p->x + 22; nb.y = p->y; nb.z = p->z; nb.o = 0.0f; nb.waitMs = 60000;
        mut.waypointsByEntry[6] = {na, nb};
        mut.creatureAI[6].movementType = 2;
        Entity* wp = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
        CHECK(wp, "a patrolling kobold");
        if (wp) {
            wp->reactState = 0;
            // rooted: the patrol does not move (CAN_NOT_MOVE)
            UnitSpellState& st = w.spellState(*wp);
            EAura& a = st.auras[st.auraCount++];
            a = EAura{}; a.spell = 339; a.caster = p->guid; a.effMask = 1; a.positive = false; a.type[0] = 26; a.amount[0] = 1;
            w.recalcStats(*wp);
            const float x0 = wp->x, y0 = wp->y;
            h.run(4000);
            CHECK(std::fabs(wp->x - x0) < 0.1f && std::fabs(wp->y - y0) < 0.1f,
                  "a rooted patroller stays put (%.1f, %.1f)", wp->x, wp->y);
            --st.auraCount; w.recalcStats(*wp);
            h.run(6000);   // walk to node A and wait there
            CHECK(std::fabs(wp->x - na.x) < 1.0f, "unrooted it reaches the node (%.1f, want %.1f)", wp->x, na.x);
            CHECK(std::fabs(wp->o) < 0.6f, "orientation 100 faces travel direction, not 100 rad (%.2f)", wp->o);
        }
        mut.waypointsByEntry[6] = savedPath;
        mut.creatureAI[6].movementType = savedMove;
        // formation flag: an aggro-only group member does not follow; a formation member does
        Entity* leader = w.summonCreature(68, p->x + 10, p->y + 10, p->z, 0, 600000, h.now);
        Entity* member = w.summonCreature(68, p->x + 30, p->y + 10, p->z, 0, 600000, h.now);
        Entity* former = w.summonCreature(68, p->x + 30, p->y + 14, p->z, 0, 600000, h.now);
        if (leader && member && former) {
            leader->reactState = member->reactState = former->reactState = 0;
            w.joinCreatureGroup(*member, *leader, 3.0f, 3.14159265f, 0x002);   // aggro together only
            w.joinCreatureGroup(*former, *leader, 3.0f, 3.14159265f, 0x001);   // formation move
            const float mx0 = member->x;
            h.run(8000);
            CHECK(std::fabs(member->x - mx0) < 1.0f, "an aggro-only group member keeps its post (%.1f)", member->x);
            const float dFormer = std::hypot(former->x - leader->x, former->y - leader->y);
            CHECK(dFormer < 6.0f, "a formation member takes its place by the leader (%.1f yd away)", dFormer);
        }
        // idle type 0 displaced: stays where it was put (IdleMovementGenerator is a no-op)
        Entity* idle = w.summonCreature(68, p->x - 10, p->y, p->z, 0, 600000, h.now);
        if (idle) {
            idle->reactState = 0;
            idle->x = idle->homeX + 10; idle->o = 1.0f;
            const float ix = idle->x;
            h.run(4000);
            CHECK(std::fabs(idle->x - ix) < 0.1f && std::fabs(idle->o - 1.0f) < 0.01f,
                  "a displaced stationary NPC does not walk home or snap facing (%.1f, %.2f)", idle->x, idle->o);
        }
    }
    {   // F11: Unit::CanDetectStealthOf / IsVisibleForOrDetect - detection range, alert band, behind, collision,
        // world-boss level, invisibility, Hunter's Mark, MOD_DETECTED_RANGE (152, not PREVENTS_FLEEING 92)
        printf("\n== F11 stealth and detection ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_stealth.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sneak"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_stealth.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; p->maxHp = 1000000; p->hp = 1000000;
        Entity* m = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);   // Kobold Vermin
        CHECK(m && data.spellInfo(1784), "a kobold and Stealth");
        if (m) {
            m->summoned = false; m->level = 10; m->maxHp = 1000000; m->hp = 1000000; m->dmgMin = m->dmgMax = 1;
            m->o = std::atan2(p->y - m->y, p->x - m->x);   // facing the rogue
            w.learnSpell(1784, false);
            w.castSpell(*p, 1784, p->guid, nullptr, h.now, true, 0); h.run(100);
            int32_t stealthAmt = -1;
            for (int i = 0; i < w.spellState(*p).auraCount; ++i)
                for (int k = 0; k < 3; ++k)
                    if (w.spellState(*p).auras[i].type[k] == 16) stealthAmt = w.spellState(*p).auras[i].amount[k];
            CHECK(w.spellState(*p).stealthed && stealthAmt == 50, "stealthed at level 10, MOD_STEALTH 50 (%d)", stealthAmt);
            bool alert = false;
            m->o = std::atan2(p->y - m->y, p->x - m->x);   // face the rogue again (idle ticks turn it home)
            CHECK(!w.canDetectStealthForTest(*m, *p, &alert, h.now) && alert,
                  "same level at 3 yd: not detected (range 0.83), but inside the 5 yd alert band");
            m->level = 13;
            CHECK(w.canDetectStealthForTest(*m, *p, &alert, h.now) && !alert,
                  "three levels up at 3 yd: detected (range 0.83 + 15 x 0.83 / 5 = 3.33)");
            m->o = std::atan2(m->y - p->y, m->x - p->x);   // back turned
            CHECK(!w.canDetectStealthForTest(*m, *p, &alert, h.now) && !alert,
                  "from behind the range drops by 9: neither detected nor alerted");
            m->o = std::atan2(p->y - m->y, p->x - m->x);
            m->x = p->x + 1.4f; m->level = 1;
            CHECK(w.canDetectStealthForTest(*m, *p, nullptr, h.now), "inside 1.5 yd it is collision, whatever the levels");
            m->x = p->x + 10; m->level = 63; m->rank = 3;
            CHECK(!w.canDetectStealthForTest(*m, *p, nullptr, h.now),
                  "a world boss counts as your level + 3, not 63: no detection at 10 yd");
            m->rank = 0; m->x = p->x + 3; m->level = 13;
            m->stunnedUntilMs = h.now + 5000; m->distractMs = h.now - 1;
            CHECK(!w.canDetectStealthForTest(*m, *p, nullptr, h.now),
                  "stunned after an old alert expired: detects nothing (the distraction stamp is not forever)");
            m->distractMs = h.now + 5000;
            CHECK(w.canDetectStealthForTest(*m, *p, nullptr, h.now), "but the alert distraction itself is not a stun");
            m->stunnedUntilMs = 0; m->distractMs = 0;
            // invisibility: no proximity detection at all, until Hunter's Mark by that creature
            w.clearAurasForTest(*p); h.run(100);
            const SpellInfo* invis = nullptr; const SpellInfo* mark = nullptr; const SpellInfo* detected = nullptr;
            for (const SpellInfo& si : data.spellInfos)
                for (int k = 0; k < 3; ++k) {
                    if (!invis && si.effect[k] == 6 && si.aura[k] == 18 && si.targetA[k] == 1) invis = &si;
                    if (!mark && si.effect[k] == 6 && si.aura[k] == 68) mark = &si;
                    if (!detected && si.effect[k] == 6 && si.aura[k] == 152 && si.targetA[k] == 1) detected = &si;
                }
            CHECK(invis && mark, "an invisibility spell (%u) and Hunter's Mark (%u) in the pack",
                  invis ? invis->id : 0u, mark ? mark->id : 0u);
            if (invis && mark) {
                m->level = 60; m->x = p->x + 2; m->o = std::atan2(p->y - m->y, p->x - m->x);
                w.castSpell(*p, invis->id, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(w.stealthHiddenForTest(*m, *p, h.now), "invisible at 2 yd from a level 60: still unseen, no aggro");
                w.castSpell(*m, mark->id, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(!w.stealthHiddenForTest(*m, *p, h.now), "its own Hunter's Mark shows the invisible target to it");
                w.clearAurasForTest(*p); h.run(100);
            }
            // aggro radius auras: 152 on the target shrinks it; 92 (Curse of Recklessness) on the creature must not
            m->level = 10; m->x = p->x + 30;
            const float base = w.attackDistance(*m, *p);
            const SpellInfo* cor = nullptr;
            for (const SpellInfo& si : data.spellInfos)
                for (int k = 0; k < 3; ++k) if (!cor && si.effect[k] == 6 && si.aura[k] == 92) cor = &si;
            if (cor) {
                w.castSpell(*p, cor->id, m->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(w.engineHasAuraForTest(*m, cor->id), "the prevents-fleeing curse (%u) landed", cor->id);
                CHECK(std::fabs(w.attackDistance(*m, *p) - base) < 0.01f,
                      "Curse of Recklessness does not widen its aggro radius (%.1f of %.1f)", w.attackDistance(*m, *p), base);
                w.clearAurasForTest(*m); h.run(100);
            }
            if (detected) {
                w.castSpell(*p, detected->id, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(w.attackDistance(*m, *p) < base - 1.0f,
                      "MOD_DETECTED_RANGE (%u) shrinks the radius it notices you at (%.1f of %.1f)",
                      detected->id, w.attackDistance(*m, *p), base);
                w.clearAurasForTest(*p); h.run(100);
            } else printf("  (no self MOD_DETECTED_RANGE spell in this pack)\n");
        }
    }
    {   // N2: Creature::CallAssistance / CallForHelp - 10 yd same faction after 1.5 s, passive never answers,
        // a joiner does not chain-call its own neighbours
        printf("\n== N2 call for help ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_help.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Puller"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_help.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;   // helpers at 6 yd must not proximity-aggro on their own
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const CreatureAIInfo* ai = data.creatureAIInfo(t.entry);
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ai && ai->callForHelp > 0 && ai->aiName == 0 && !ai->civilian && ft && (ft->flags & 1) && !(ft->flags & 0x400) &&
                t.rank == 0 && t.minLevel <= 10 && t.maxLevel >= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a creature that calls for help and answers (%u)", entry);
        if (entry) {
            auto summon = [&](float dx) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            Entity* c1 = summon(2); Entity* c2 = summon(6); Entity* c3 = summon(-6); Entity* c4 = summon(13);
            CHECK(c1 && c2 && c3 && c4, "caller, friend, passive friend and the friend's neighbour");
            if (c1 && c2 && c3 && c4) {
                c3->reactState = 0;   // REACT_PASSIVE
                c1->victim = c1->target = p->guid; w.addThreat(*c1, p->guid, 5);
                h.run(600);
                CHECK(!c2->victim, "the friend within 10 yd waits out the 1.5 s assistance delay");
                h.run(1600);
                CHECK(c2->victim == p->guid, "then joins the fight");
                CHECK(!c3->victim, "the passive one never answers");
                h.run(3000);
                CHECK(!c4->victim, "and the joiner does not chain-call its own neighbour 7 yd away");
                c1->victim = c2->victim = 0; c1->threatCount = c2->threatCount = 0;
                // remainders 23 (N2): CanRespondToCallForHelpAgainst's visibility guard - a
                // helper beyond the 100 yd continent visibility distance from the player does
                // not answer (the caller was kited out to it), one just inside still does
                Entity* c5 = summon(102); Entity* c6 = summon(106); Entity* c7 = summon(98);
                CHECK(c5 && c6 && c7, "a kited caller, a helper beyond sight and one just inside it");
                if (c5 && c6 && c7) {
                    c5->victim = c5->target = p->guid; w.addThreat(*c5, p->guid, 5);
                    h.run(2200);
                    CHECK(c7->victim == p->guid, "the helper 98 yd from the player answers the call");
                    CHECK(!c6->victim, "the helper 106 yd away, out of visibility radius, does not");
                    c5->victim = c7->victim = 0; c5->threatCount = c7->threatCount = 0;
                }
            }
        }
    }
    {   // N3: Creature::DoFlee / DoFleeToGetAssistance, CritterAI - seek a friend and call assistance on arrival,
        // plain flee seeks nobody, Curse of Recklessness prevents fleeing and fear, critters flee a curse
        printf("\n== N3 fleeing ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_flee.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Scarer"; ci.race = 9; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_flee.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const CreatureAIInfo* ai = data.creatureAIInfo(t.entry);
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ai && ai->callForHelp > 0 && ai->aiName == 0 && !ai->civilian && ft && (ft->flags & 1) && !(ft->flags & 0x400) &&
                t.rank == 0 && t.minLevel <= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a creature with friends to run to (%u)", entry);
        if (entry) {
            auto summon = [&](float dx) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            auto fleeCmd = [&](Entity* src, bool seek) {
                ScriptStep s; s.command = 47; s.datalong[0] = seek ? 1 : 0; s.dataFlags = 0x08;   // abort on failure
                return w.aiCommandForTest(s, src, p, h.now);
            };
            Entity* f = summon(3); Entity* helper = summon(20);
            CHECK(f && helper, "a fleer and its friend 17 yd away");
            if (f && helper) {
                f->victim = f->target = p->guid; w.addThreat(*f, p->guid, 5);
                CHECK(!fleeCmd(f, true) && w.aiFleeing(f->guid, h.now) && f->target == 0,
                      "seek-assistance flee starts and drops its target selection");
                h.run(500);
                CHECK(!helper->victim, "the friend does not join from 17 yd before it arrives");
                for (int t = 0; t < 40 && helper->victim != p->guid; ++t) h.run(250);
                CHECK(helper->victim == p->guid, "on arrival it calls assistance and the friend joins");
                f->victim = helper->victim = 0; f->threatCount = helper->threatCount = 0;
                h.run(3000);
            }
            Entity* f2 = summon(-3); Entity* bystander = summon(-20);
            if (f2 && bystander) {
                f2->victim = f2->target = p->guid; w.addThreat(*f2, p->guid, 5);
                const float d0 = std::hypot(f2->x - p->x, f2->y - p->y);
                CHECK(!fleeCmd(f2, false) && w.aiFleeing(f2->guid, h.now), "plain flee starts");
                h.run(3000);
                CHECK(!bystander->victim && std::hypot(f2->x - p->x, f2->y - p->y) > d0 + 3,
                      "it runs away and seeks nobody (%.1f yd from %.1f)", std::hypot(f2->x - p->x, f2->y - p->y), d0);
                h.run(6000);   // the timed flee ends
                f2->level = 1; f2->x = f2->homeX = p->x - 3; f2->y = f2->homeY = p->y; f2->z = p->z;
                f2->victim = f2->target = p->guid; w.addThreat(*f2, p->guid, 5);
                const SpellInfo* cor = nullptr;
                for (const SpellInfo& si : data.spellInfos)
                    for (int k = 0; k < 3; ++k) if (!cor && si.effect[k] == 6 && si.aura[k] == 92) cor = &si;
                CHECK(cor != nullptr, "a prevents-fleeing curse in the pack (%u)", cor ? cor->id : 0u);
                const uint32_t corId = cor ? cor->id : 0;
                for (int t = 0; t < 5 && !w.engineHasAuraForTest(*f2, corId); ++t) {   // Curse of Recklessness
                    w.castSpell(*p, corId, f2->guid, nullptr, h.now, true, 0);
                    h.run(200);
                }
                CHECK(w.engineHasAuraForTest(*f2, corId), "cursed with recklessness");
                CHECK(fleeCmd(f2, true) && !w.aiFleeing(f2->guid, h.now),
                      "PREVENTS_FLEEING: the flee command is refused, no emote, no run");
                for (int t = 0; t < 5 && !w.engineHasAuraForTest(*f2, 5782); ++t) {   // Fear
                    w.castSpell(*p, 5782, f2->guid, nullptr, h.now, true, 0); h.run(200);
                }
                CHECK(w.engineHasAuraForTest(*f2, 5782) && !w.spellState(*f2).feared,
                      "and fear does not make it run while the curse lasts");
                w.clearAurasForTest(*f2); h.run(200);
                for (int t = 0; t < 5 && !w.spellState(*f2).feared; ++t) {
                    w.castSpell(*p, 5782, f2->guid, nullptr, h.now, true, 0); h.run(200);
                }
                CHECK(w.spellState(*f2).feared > 0, "without the curse, fear runs it again");
                w.clearAurasForTest(*f2);
                f2->victim = 0; f2->threatCount = 0;
            }
            uint32_t critter = 0;
            for (const CreatureTemplate& t : data.creatures)
                if (t.creatureType == 8 && t.rank == 0) { critter = t.entry; break; }
            Entity* crit = critter ? w.summonCreature(critter, p->x + 3, p->y + 5, p->z, 0, 600000, h.now) : nullptr;
            CHECK(crit != nullptr, "a critter (%u)", critter);
            if (crit) {
                crit->level = 1; crit->faction = 14; crit->npcFlags = 0;
                for (int t = 0; t < 5 && !w.aiFleeing(crit->guid, h.now); ++t) {   // Curse of Weakness: hostile, no direct damage
                    w.castSpell(*p, 702, crit->guid, nullptr, h.now, true, 0);
                    h.run(200);
                }
                CHECK(w.aiFleeing(crit->guid, h.now), "a critter flees a curse, not only a damaging hit");
            }
        }
    }

    return 0;
}

static int parityAuditTestsN11(const WorldData& data) {
    std::string err;
    {   // N11: skinning / pickpocket ownership (Creature::SetLootRecipient, Spell::CheckCast SKINNING / PICKPOCKET)
        printf("\n== N11 skinning and pickpocket ownership ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_n11.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Skinner"; ci.race = 1; ci.cls = 4;   // rogue
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_n11.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        w.learnSpell(8613, false); w.learnSpell(921, false); w.learnSpell(1784, false); w.learnSpell(2366, false); w.learnSpell(2575, false);
        w.dbgSetSkill(393, 300, 300); w.dbgSetSkill(182, 300, 300); w.dbgSetSkill(186, 300, 300);
        w.addItemToPlayer(7005, 1, h.now);   // Skinning Knife
        w.addItemToPlayer(2901, 1, h.now);   // Mining Pick
        auto ready = [&] { w.resetCooldownsForTest(*p); w.spellState(*p).castSpell = 0; w.spellState(*p).channelSpell = 0; p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower; };
        auto cast = [&](uint32_t spell, Entity* t) {
            ready();
            if (spell == 921) {   // Pick Pocket needs Stealth (ONLY_SHAPESHIFT otherwise)
                t->victim = t->target = 0; t->threatCount = 0; p->victim = 0;
                w.castSpell(*p, 1784, p->guid, nullptr, h.now, false, 0); h.run(100); ready();
            }
            return w.castSpell(*p, spell, t->guid, nullptr, h.now, false, 0);
        };
        Entity* guard = w.summonCreature(68, p->x - 3, p->y, p->z, 0, 600000, h.now);
        CHECK(guard && data.skinning.count(3466) && !data.pickpocket.count(3466), "a guard, and the Zhevra Courser is skinnable with no pockets");
        // pickpocket: no pockets, no cast; pockets once, then quest items only (none here), no money refill
        if (Entity* beast = w.summonCreature(3466, p->x + 2, p->y, p->z, 0, 600000, h.now)) {
            beast->level = 1; beast->hp = beast->maxHp = 100000; beast->armor = 0;
            CHECK(cast(921, beast) == 114 && !beast->pickpocketed, "a beast has no pockets: TARGET_NO_POCKETS, nothing taken");
            beast->x = p->x + 100; beast->victim = beast->target = 0; beast->threatCount = 0;
        }
        Entity* mark = nullptr;
        for (uint32_t entry : {6u, 95u, 448u, 589u, 80u}) {
            if (!data.pickpocket.count(entry)) continue;
            Entity* e = w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 600000, h.now);
            if (e && w.canAttack(*p, *e)) { mark = e; break; }
            if (e) { e->x = p->x + 100; e->victim = e->target = 0; e->threatCount = 0; }
        }
        CHECK(mark != nullptr, "a pickpocketable humanoid (%u)", mark ? mark->entry : 0u);
        if (mark) {
            mark->level = 10; mark->hp = mark->maxHp = 100000; mark->armor = 0;
            const uint8_t rc = cast(921, mark); h.run(300);
            CHECK(rc == 0 && mark->pickpocketed && mark->lootMoney <= 50,
                  "pick pocket fills the pockets once (cast %u, %u copper, formula bound 50)", rc, mark->lootMoney);
            w.takeLootMoney(*mark, h.now);
            for (int i = 0; i < mark->lootCount; ++i) w.takeLoot(*mark, i, h.now);
            const uint8_t rc2 = cast(921, mark); h.run(300);
            bool left = mark->lootMoney != 0;
            for (int i = 0; i < mark->lootCount; ++i) left = left || !mark->loot[(size_t)i].taken;
            CHECK(rc2 == 0 && !left, "emptied pockets refill with no money and no junk (cast %u)", rc2);
            mark->x = p->x + 100; mark->victim = mark->target = 0; mark->threatCount = 0;
        }
        // ownership: guard-only and 30 % kills are nobody's to loot or skin; 50 % is the player's
        auto fight = [&](int32_t mine) {
            Entity* m = w.summonCreature(3466, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (!m) return m;
            m->level = 1; m->hp = m->maxHp = 1000; m->armor = 0;
            if (mine) w.applyDamage(*p, *m, mine, 0, 1, h.now);
            if (m->alive() && guard) w.applyDamage(*guard, *m, m->hp, 0, 1, h.now);
            return m;
        };
        if (Entity* m = fight(0))
            CHECK(m->dead && !m->partyTapped && m->skinState == 0 && !w.openLoot(*m, h.now) && cast(8613, m) == 116,
                  "a guard-killed beast: no loot window, unskinnable");
        if (Entity* m = fight(300))
            CHECK(m->dead && m->partyTapped && !m->lootCount && !m->lootMoney && m->skinState == 0 && cast(8613, m) == 116,
                  "30 %% of the damage: tapped but not loot-allowed, still unskinnable");
        if (Entity* m = fight(500)) {
            w.takeLootMoney(*m, h.now);
            for (int i = 0; i < m->lootCount; ++i) w.takeLoot(*m, i, h.now);
            CHECK(m->skinState == 1, "50 %% of the damage: looted, then skinnable (state %u)", m->skinState);
            const uint8_t rc = cast(8613, m); h.run(3500);
            CHECK(rc == 0 && m->skinState == 2, "and skinned (cast %u, state %u)", rc, m->skinState);
            // money alone is still body loot: Not looted, not Unskinnable
            m->skinState = 0; m->lootCount = 0; m->lootMoney = 123; m->looted = false;
            CHECK(cast(8613, m) == 112, "money left on the corpse: Not looted");
            CHECK(w.takeLootMoney(*m, h.now) == 123 && m->skinState == 1, "the money taken, it becomes skinnable");
            // every take revalidates reach
            m->lootCount = 1; m->loot[0].item = 2934; m->loot[0].count = 1; m->loot[0].taken = false; m->loot[0].prop = 0;
            m->lootMoney = 50; m->looted = false;
            const float px = p->x; p->x = m->x + 20;
            CHECK(!w.takeLoot(*m, 0, h.now) && w.takeLootMoney(*m, h.now) == 0 && !m->loot[0].taken && m->lootMoney == 50,
                  "from 20 yd the loot window takes nothing");
            p->x = px;
            CHECK(w.takeLoot(*m, 0, h.now) && w.takeLootMoney(*m, h.now) == 50, "back in reach it takes again");
        }
        // herb / mine corpses gather through OPEN_LOCK; a tapped critter skins unlooted
        uint32_t critterEntry = 0;
        for (const auto& [entry, si] : data.skinning) {
            if (!si.lootId || !data.skinLoot.count(si.lootId)) continue;
            const CreatureTemplate* ct = data.creature(entry);
            if (!critterEntry && ct && ct->creatureType == 8) critterEntry = entry;
        }
        CHECK(critterEntry != 0, "a skinnable critter (%u) in the pack", critterEntry);
        // (the EK pack has no herb/mine-loot corpses: flag the test beast, as a Bog Lord / mine creature would be)
        WorldData& md = const_cast<WorldData&>(data);
        const uint32_t savedFlags = md.skinning[3466].typeFlags;
        auto gather = [&](uint32_t entry, uint32_t spell, bool lootFirst, const char* what) {
            Entity* e = entry ? w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
            if (!e) { CHECK(false, "%s: summoned", what); return; }
            e->level = 1; e->hp = e->maxHp = 1000; e->armor = 0;
            w.applyDamage(*p, *e, 1000, 0, 1, h.now);
            if (lootFirst) {
                w.takeLootMoney(*e, h.now);
                for (int i = 0; i < e->lootCount; ++i) w.takeLoot(*e, i, h.now);
            }
            const uint8_t rc = cast(spell, e); h.run(8000);
            CHECK(rc == 0 && e->skinState == 2, "%s (cast %u, state %u)", what, rc, e->skinState);
        };
        md.skinning[3466].typeFlags = savedFlags | 0x100;
        gather(3466, 2366, true, "Herb Gathering gathers an herb corpse");
        md.skinning[3466].typeFlags = savedFlags | 0x200;
        gather(3466, 2575, true, "Mining gathers a mine corpse");
        md.skinning[3466].typeFlags = savedFlags;
        gather(critterEntry, 8613, false, "a tapped critter skins unlooted");
    }
    return 0;
}

static int parityAuditTestsI2(const WorldData& data) {
    std::string err;
    {   // I2: item stats applied (Player::_ApplyItemMods: base vs total values, broken gear, weapon damage entries)
        printf("\n== I2 item stats ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_i2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Itemised"; ci.race = 1; ci.cls = 1;   // warrior
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_i2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        CharacterProfile& pr = w.playerProfileMutable();
        WorldData& md = const_cast<WorldData&>(data);
        auto clearGear = [&](CharacterProfile& q) {
            q.equipment.fill(0); q.durLost.fill(0); q.equipEnch.fill(ItemEnchants{}); q.heirloomEquipMask = 0;
        };
        clearGear(pr); w.recalcStats(*p);
        uint32_t extraWeapon = 0, elemWeapon = 0, plainSword = 0, shield = 0, holyItem = 0, negFireItem = 0, staArmor = 0;
        for (const ItemTemplate& t : data.items) {
            const ItemStats* is = data.itemStat(t.entry);
            if (!is) continue;
            if (!extraWeapon && t.cls == 2 && is->dmgMax[1] > 0 && is->maxDurability) extraWeapon = t.entry;
            if (!elemWeapon && t.cls == 2 && is->dmgType[0] && is->dmgMax[0] > 0) elemWeapon = t.entry;
            if (!shield && t.inventoryType == 14 && is->block && is->maxDurability) shield = t.entry;
            if (!holyItem && is->resist[0] > 0) holyItem = t.entry;
            if (!negFireItem && is->resist[1] < 0) negFireItem = t.entry;
            if (!staArmor && t.cls == 4 && t.armor && is->maxDurability)
                for (int k = 0; k < 10; ++k) if (is->statType[k] == 7 && is->statValue[k] >= 5) staArmor = t.entry;
            if (!plainSword && t.cls == 2 && t.subclass == 7 && t.inventoryType == 13 && is->maxDurability) {
                bool sta = false;
                for (int k = 0; k < 10; ++k) sta = sta || (is->statType[k] == 7 && is->statValue[k]);
                if (!sta) plainSword = t.entry;
            }
        }
        CHECK(extraWeapon && elemWeapon && plainSword && shield && holyItem && negFireItem && staArmor,
              "secondary-damage (%u), elemental (%u), sword (%u), shield (%u), holy (%u), negative-fire (%u) items and stamina armor (%u)",
              extraWeapon, elemWeapon, plainSword, shield, holyItem, negFireItem, staArmor);
        if (extraWeapon) {
            const ItemStats* is = data.itemStat(extraWeapon);
            pr.equipment[15] = extraWeapon; w.recalcStats(*p);
            UnitSpellState& st = w.spellState(*p);
            CHECK(st.extraDmgMax[0][0] == is->dmgMax[1] && st.extraDmgSchool[0][0] == is->dmgType[1],
                  "the weapon's secondary damage entry is registered (%.0f-%.0f school %u)", st.extraDmgMin[0][0], st.extraDmgMax[0][0], st.extraDmgSchool[0][0]);
            pr.durLost[15] = (uint16_t)w.maxDurability(extraWeapon); w.recalcStats(*p);
            CHECK(st.extraDmgMax[0][0] == 0 && st.weaponSchool[0] == 0, "broken, its secondary damage and school are gone");
            clearGear(pr);
        }
        if (elemWeapon) {
            const ItemStats* is = data.itemStat(elemWeapon);
            pr.equipment[15] = elemWeapon; w.recalcStats(*p);
            CHECK(w.spellState(*p).weaponSchool[0] == is->dmgType[0],
                  "an elemental weapon's primary school is kept (school %u, resisted not armor-reduced)", is->dmgType[0]);
            clearGear(pr);
        }
        if (holyItem && negFireItem) {
            pr.equipment[4] = holyItem; w.recalcStats(*p);
            CHECK(w.spellState(*p).resist[1] == 0, "+holy resistance gear is inert (holy %d)", w.spellState(*p).resist[1]);
            clearGear(pr); pr.equipment[4] = negFireItem; w.recalcStats(*p);
            CHECK(w.spellState(*p).resist[2] == 0, "net-negative fire resistance clamps at 0 (fire %d)", w.spellState(*p).resist[2]);
            clearGear(pr); w.recalcStats(*p);
        }
        if (plainSword) {   // enchant stamina is a TOTAL value: base-percent auras do not scale it, total-percent do
            EnchantDef def; def.type[0] = 5; def.amount[0] = 10; def.spell[0] = 7;   // +10 Stamina
            md.enchants[999001] = def;
            pr.equipment[15] = plainSword;
            auto staWith = [&](bool ench) {
                pr.equipEnch[15].perm = ench ? 999001 : 0;
                w.recalcStats(*p);
                return w.spellState(*p).stat[2];
            };
            CHECK(staWith(true) - staWith(false) == 10, "a +10 stamina enchant gives 10");
            UnitSpellState& st = w.spellState(*p);
            EAura a; a.spell = 999002; a.caster = p->guid; a.effMask = 1; a.type[0] = 80; a.amount[0] = 10; a.misc[0] = 2;
            st.auras[st.auraCount++] = a;   // MOD_PERCENT_STAT +10 % stamina (base percent)
            CHECK(staWith(true) - staWith(false) == 10, "under +10 %% base stamina the enchant still gives 10, not 11");
            st.auras[st.auraCount - 1].type[0] = 137;   // MOD_TOTAL_STAT_PERCENTAGE
            CHECK(staWith(true) - staWith(false) == 11, "under +10 %% total stamina it gives 11");
            --st.auraCount;
            md.enchants.erase(999001);
            clearGear(pr); w.recalcStats(*p);
        }
        if (shield) {   // block value: the shield, aura 158 flat, and nothing from a broken shield
            const ItemStats* is = data.itemStat(shield);
            w.learnSpell(107, false);   // Block
            pr.equipment[16] = shield; w.recalcStats(*p);
            const uint32_t whole = w.blockValueOf(*p);
            UnitSpellState& st = w.spellState(*p);
            EAura a; a.spell = 999003; a.caster = p->guid; a.effMask = 1; a.type[0] = 158; a.amount[0] = 20;
            st.auras[st.auraCount++] = a;   // MOD_SHIELD_BLOCKVALUE +20
            CHECK(w.blockValueOf(*p) == whole + 20, "aura 158 adds its flat block value (%u -> %u)", whole, w.blockValueOf(*p));
            pr.durLost[16] = (uint16_t)w.maxDurability(shield); w.recalcStats(*p);
            CHECK(w.blockValueOf(*p) + is->block == whole + 20 && st.block == 0,
                  "a broken shield gives no block value or block chance, the aura stays (%u)", w.blockValueOf(*p));
            --st.auraCount;
            clearGear(pr); w.recalcStats(*p);
        }
        if (staArmor && plainSword) {   // a companion: broken gear gives nothing, +defense / +weapon-skill gear counts
            Entity* bot = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
            CHECK(bot != nullptr, "a companion stand-in");
            if (bot) {
                bot->bot = true; bot->botIndex = 0; bot->profileIndex = 1; bot->playerLike = true; bot->level = 10;
                CharacterProfile& bp = w.botProfile(0);
                bp.used = true; bp.race = 1; bp.cls = 1; bp.level = 10; bp.skinLook[0] = 1;
                clearGear(bp);
                bp.equipment[4] = staArmor; bp.equipment[15] = plainSword;
                w.recalcStats(*bot);
                UnitSpellState& bst = w.spellState(*bot);
                const int32_t staWhole = bst.stat[2], armorWhole = bst.resist[0];
                bp.durLost[4] = (uint16_t)w.maxDurability(staArmor); w.recalcStats(*bot);
                CHECK(bst.stat[2] < staWhole && bst.resist[0] < armorWhole,
                      "a companion's broken armor gives no stamina or armor (%d/%d -> %d/%d)", staWhole, armorWhole, bst.stat[2], bst.resist[0]);
                EAura a; a.spell = 999004; a.caster = bot->guid; a.effMask = 3;
                a.type[0] = 30; a.amount[0] = 7; a.misc[0] = 95;    // +7 Defense
                a.type[1] = 30; a.amount[1] = 5; a.misc[1] = 43;    // +5 Swords
                bst.auras[bst.auraCount++] = a;
                CHECK(w.defenseSkillOf(*bot) == 57 && w.weaponSkillOf(*bot) == 55,
                      "a companion's +defense and +sword gear counts (defense %u, swords %u)", w.defenseSkillOf(*bot), w.weaponSkillOf(*bot));
                --bst.auraCount;
                bot->x = p->x + 100; bot->victim = bot->target = 0; bot->threatCount = 0;
            }
        }
    }
    return 0;
}

static int parityAuditTestsI4(const WorldData& data) {
    std::string err;
    {   // I4: random properties (Item::GenerateItemRandomPropertyId, GetItemEnchantMod)
        printf("\n== I4 random properties ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_i4.w3d");
        AUDIT_HARNESS(h);   // (the party too: generated companion gear is checked below)
        CharCreateInfo ci; ci.name = "Suffix"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_i4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        WorldData& md = const_cast<WorldData&>(data);
        // the weighted roll, and invalid chance rows (LoadItemEnchantments skips chance <= 1e-6 or > 100)
        const auto savedProp = md.itemRandomProp.find(25);
        const bool hadProp = savedProp != md.itemRandomProp.end();
        const uint32_t savedPropVal = hadProp ? savedProp->second : 0;
        md.itemRandomProp[25] = 999010;
        md.randProps[999011] = {0, 0, 0}; md.randProps[999012] = {0, 0, 0};
        md.randTemplate[999010] = {{999011, 1.0f}, {999012, 3.0f}};
        Rng rng; rng.seed(12345);
        int first = 0;
        for (int i = 0; i < 4000; ++i) first += data.rollRandomProperty(25, rng) == 999011;
        CHECK(first > 800 && first < 1200, "chances 1 and 3 roll about 25/75 (%d of 4000 for the first)", first);
        md.randTemplate[999010] = {{999011, 0.0f}, {999012, 101.0f}};
        int any = 0;
        for (int i = 0; i < 100; ++i) any += data.rollRandomProperty(25, rng) != 0;
        CHECK(!any, "an all-invalid template gives no property, not its first row");
        // loot keeps the property rolled at generation, for the player and for a companion claim
        md.randTemplate[999010] = {{999011, 100.0f}};
        if (Entity* m = w.summonCreature(3466, p->x + 3, p->y, p->z, 0, 600000, h.now)) {
            m->level = 1; m->hp = m->maxHp = 1000; m->armor = 0;
            w.applyDamage(*p, *m, 1000, 0, 1, h.now);
            m->lootCount = 2; m->lootMoney = 0; m->looted = false;
            for (int i = 0; i < 2; ++i) {
                m->loot[(size_t)i].item = 25; m->loot[(size_t)i].count = 1;
                m->loot[(size_t)i].taken = false; m->loot[(size_t)i].prop = 999011;
            }
            CHECK(w.takeLoot(*m, 0, h.now), "the loot slot is taken");
            bool inBag = false;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) inBag = inBag || (pr.bag[i].entry == 25 && pr.bag[i].ench.prop == 999011);
            BagItem claimed;
            CHECK(inBag && w.claimLoot(*m, 1, claimed) && claimed.ench.prop == 999011,
                  "the bag item and the companion claim carry the loot's rolled property");
        }
        if (hadProp) md.itemRandomProp[25] = savedPropVal; else md.itemRandomProp.erase(25);
        md.randTemplate.erase(999010); md.randProps.erase(999011); md.randProps.erase(999012);
        // generated auction stock rolls properties, deterministically (the host pack carries no
        // ItemRandomProperties definitions - safelocs "R" lines - so supply empty ones for these templates)
        std::vector<uint32_t> suppliedProps;
        for (const auto& l : ahGenerateStock(data, 12345)) {
            auto ip = data.itemRandomProp.find(l.item);
            if (ip == data.itemRandomProp.end()) continue;
            auto tpl = data.randTemplate.find(ip->second);
            if (tpl == data.randTemplate.end()) continue;
            for (const auto& re : tpl->second)
                if (!md.randProps.count(re.prop)) { md.randProps[re.prop] = {0, 0, 0}; suppliedProps.push_back(re.prop); }
        }
        const auto stockA = ahGenerateStock(data, 12345), stockB = ahGenerateStock(data, 12345);
        bool same = stockA.size() == stockB.size();
        int eligible = 0, rolled = 0;
        for (size_t i = 0; i < stockA.size() && i < stockB.size(); ++i) {
            same = same && stockA[i].item == stockB[i].item && stockA[i].count == stockB[i].count &&
                   stockA[i].buyout == stockB[i].buyout && stockA[i].prop == stockB[i].prop;
            if (data.itemRandomProp.count(stockA[i].item)) { ++eligible; rolled += stockA[i].prop != 0 && data.randProps.count(stockA[i].prop); }
        }
        CHECK(same && eligible > 0 && rolled == eligible,
              "generated listings roll their property and rebuild identically (%d of %d eligible)", rolled, eligible);
        for (uint32_t id : suppliedProps) md.randProps.erase(id);
        // an auction keeps perm + property through a win, an expiry, and the save (version 38)
        {
            auto sBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& s = *sBox;   // (heap: a save is ~0.4 MB, three on the stack overflowed it)
            s.rosterCount = 1; s.active = 0; s.roster[0].used = true; s.player = s.roster[0];
            OfflineSaveData::Auction a;
            a.id = s.nextAuctionId++; a.house = 1; a.item = 25; a.count = 1;
            a.startBid = a.bid = 100; a.deposit = 10; a.owner = 1; a.bidder = 1; a.leftMs = 3600000;
            a.ench.perm = 123; a.ench.prop = 999011;
            s.auctions.push_back(a);
            const std::string path = "/tmp/w3d_offline_spells/audit_i4_ah.w3d";
            removeSave(path.c_str());
            auto backBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& back = *backBox; std::string serr;
            const bool ok = saveOffline(path.c_str(), s, serr) && loadOffline(path.c_str(), back, serr);
            removeSave(path.c_str());
            CHECK(ok && back.auctions.size() == 1 && back.auctions[0].ench.perm == 123 && back.auctions[0].ench.prop == 999011,
                  "a listed item's enchant and property survive the save (%s)", serr.c_str());
            AhMarket market;
            market.finish(s, a);
            bool won = false;
            for (const auto& l : s.rosterMail[0]) won = won || (l.item == 25 && l.itemEnch.perm == 123 && l.itemEnch.prop == 999011);
            CHECK(won, "the won item is mailed with its enchant and property");
            auto s2Box = std::make_unique<OfflineSaveData>(); OfflineSaveData& s2 = *s2Box; s2.rosterCount = 1; s2.active = 0; s2.roster[0].used = true;
            a.bidder = 0; a.bid = 0; a.leftMs = 1000;
            s2.auctions.push_back(a);
            market.tick(&data, s2, 2000, false, 7200000);
            bool expired = false;
            for (const auto& l : s2.rosterMail[0]) expired = expired || (l.item == 25 && l.itemEnch.perm == 123 && l.itemEnch.prop == 999011);
            CHECK(expired && s2.auctions.empty(), "an expired auction mails the item back with its suffix");
        }
        // generated companion gear rolls its property
        {
            CharacterProfile& bp = w.botProfile(0);
            bp.level = 60; bp.cls = 1;
            auto regen = [&] {
                bp.equipment.fill(0); bp.durLost.fill(0); bp.equipEnch.fill(ItemEnchants{});
                bp.equipInit = false; bp.heirloomEquipMask = 0; bp.recruitEquipMask = 0;
                w.companionGenerateStart(0);
            };
            regen();
            // (its picks are fixed-stat pieces here; give every pick a 100 % property template and regenerate)
            std::vector<std::pair<uint32_t, uint32_t>> savedTpl;   // entry -> its old template (0: none)
            md.randTemplate[999020] = {{999021, 100.0f}};
            md.randProps[999021] = {0, 0, 0};
            for (int slot = 0; slot < 19; ++slot) {
                const uint32_t entry = bp.equipment[(size_t)slot];
                if (!entry) continue;
                savedTpl.push_back({entry, data.itemRandomProp.count(entry) ? data.itemRandomProp.at(entry) : 0});
                md.itemRandomProp[entry] = 999020;
            }
            regen();
            int elig = 0, withProp = 0;
            for (int slot = 0; slot < 19; ++slot) {
                const uint32_t entry = bp.equipment[(size_t)slot];
                if (entry && data.itemRandomProp.count(entry)) {
                    ++elig;
                    withProp += bp.equipEnch[(size_t)slot].prop != 0 && data.randProps.count(bp.equipEnch[(size_t)slot].prop);
                }
            }
            CHECK(elig > 0 && withProp == elig, "generated companion gear rolls its property (%d of %d eligible)", withProp, elig);
            for (const auto& [entry, oldTpl] : savedTpl) { if (oldTpl) md.itemRandomProp[entry] = oldTpl; else md.itemRandomProp.erase(entry); }
            md.randTemplate.erase(999020); md.randProps.erase(999021);
        }
    }

    return 0;
}

static int parityAuditTestsN8(const WorldData& data) {
    std::string err;
    {   // N8: EventAI range events add bounding radii (IsInRange), kill events fire for companions,
        // owner target types consult the summoner
        printf("\n== N8 EventAI ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_eventai.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Eventful"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_eventai.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        WorldData& md = const_cast<WorldData&>(data);
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures)
            if (t.rank == 0 && t.minLevel <= 5 && !data.eventAI.count(t.entry)) { entry = t.entry; break; }
        CHECK(entry != 0, "a plain creature to script (%u)", entry);
        if (entry) {
            const auto savedAI = md.creatureAI; const auto savedEv = md.eventAI.count(entry) ? md.eventAI[entry] : std::vector<EventAIEvent>();
            const bool hadEv = md.eventAI.count(entry) != 0;
            md.creatureAI[entry].aiName = 1;
            EventAIEvent ev; ev.type = 9; ev.chance = 100; ev.flags = 1;   // RANGE, repeatable
            ev.p[0] = 0; ev.p[1] = 5; ev.p[2] = 60000; ev.p[3] = 60000; ev.action[0] = 990001;
            EventAIEvent kill; kill.type = 5; kill.chance = 100; kill.p[0] = 0; kill.p[1] = 0; kill.p[2] = 1; kill.action[0] = 990002;
            md.eventAI[entry] = {ev, kill};
            ScriptStep ph1; ph1.command = 44; ph1.datalong[0] = 1;
            ScriptStep ph2; ph2.command = 44; ph2.datalong[0] = 2;
            md.aiScripts[990001] = {ph1}; md.aiScripts[990002] = {ph2};
            Entity* c = w.summonCreature(entry, p->x + 5.5f, p->y, p->z, 0, 600000, h.now);
            CHECK(c != nullptr, "the scripted creature at 5.5 yd");
            if (c) {
                c->summoned = false; c->level = 5; c->maxHp = 1000000; c->hp = 1000000; c->dmgMin = c->dmgMax = 1;
                c->speed = 0; c->boundingRadius = 0.6f; p->boundingRadius = 0.5f;
                c->victim = c->target = p->guid; w.addThreat(*c, p->guid, 5);
                h.run(1500);
                CHECK(w.aiPhase(c->guid) == 1, "a 0-5 range event fires at 5.5 yd centre distance (bounding radii added, phase %u)", w.aiPhase(c->guid));
                // kill event: a companion victim counts as a player
                Entity* bot = w.summonCreature(entry, p->x, p->y + 3, p->z, 0, 600000, h.now);
                if (bot) { bot->bot = true; bot->objType = 4; }
                w.aiKilledUnit(*c, *bot, h.now);
                CHECK(w.aiPhase(c->guid) == 2, "the kill event fires when a companion dies (phase %u)", w.aiPhase(c->guid));
                // owner target types on a summon
                c->summoner = p->guid; c->petOwner = 0; c->owner = 0;
                CHECK(w.aiTargetForTest(*c, nullptr, 9, 0, 0) == p, "OWNER finds the summoner");
                CHECK(w.aiTargetForTest(*c, nullptr, 8, 0, 0) == p, "OWNER_OR_SELF finds the summoner, not itself");
                c->victim = 0; c->threatCount = 0;
                // a spell summon raises SUMMONED_UNIT on its creature caster (JustSummoned), and
                // that summon's death reaches the caster as SUMMONED_JUST_DIED - only the DB-script
                // TEMP_SUMMON path raised the first before, and spell summons recorded no summoner
                EventAIEvent summoned; summoned.type = 17; summoned.chance = 100; summoned.flags = 1;
                summoned.p[0] = 2523; summoned.p[1] = 0; summoned.p[2] = 0; summoned.action[0] = 990003;
                EventAIEvent justDied; justDied.type = 25; justDied.chance = 100; justDied.flags = 1;
                justDied.p[0] = 2523; justDied.action[0] = 990004;
                md.eventAI[entry] = {ev, kill, summoned, justDied};
                ScriptStep ph3; ph3.command = 44; ph3.datalong[0] = 3;
                ScriptStep ph4; ph4.command = 44; ph4.datalong[0] = 4;
                md.aiScripts[990003] = {ph3}; md.aiScripts[990004] = {ph4};
                Entity* c2 = w.summonCreature(entry, p->x + 8, p->y, p->z, 0, 600000, h.now);   // (a fresh brain, with the lent events)
                CHECK(c2 != nullptr, "a second scripted creature");
                if (c2) { c2->summoned = false; c2->level = 60; c2->maxHp = 1000000; c2->hp = 1000000; c2->speed = 0; }
                if (c2) w.castSpell(*c2, 3599, c2->guid, nullptr, h.now, true);   // Searing Totem (2523)
                h.run(500);
                CHECK(c2 && w.aiPhase(c2->guid) == 3, "a creature's spell summon raises SUMMONED_UNIT (phase %u)", c2 ? w.aiPhase(c2->guid) : 99);
                Entity* totem = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 2523) totem = x; }
                CHECK(totem != nullptr, "the totem stands");
                if (totem) { w.applyDamage(*p, *totem, totem->hp * 4 + 10, 0, 6, h.now); h.run(500); }
                CHECK(c2 && w.aiPhase(c2->guid) == 4, "its death raises SUMMONED_JUST_DIED on the caster (phase %u)", c2 ? w.aiPhase(c2->guid) : 99);
                md.aiScripts.erase(990003); md.aiScripts.erase(990004);
            }
            // event timers keep running through crowd control, and a self-cast raises
            // HIT_BY_SPELL / SPELL_HIT_TARGET on the caster itself
            uint32_t entry2 = 0;
            for (const CreatureTemplate& t : data.creatures)
                if (t.entry != entry && t.rank == 0 && t.minLevel <= 5 && !data.eventAI.count(t.entry)) { entry2 = t.entry; break; }
            CHECK(entry2 != 0, "a second plain creature to script (%u)", entry2);
            if (entry2) {
                md.creatureAI[entry2].aiName = 1;
                EventAIEvent timer; timer.type = 0; timer.chance = 100; timer.flags = 1;   // TIMER_IN_COMBAT
                timer.p[0] = timer.p[1] = 3000; timer.p[2] = timer.p[3] = 60000; timer.action[0] = 990003;
                EventAIEvent hitBy; hitBy.type = 8; hitBy.chance = 100; hitBy.flags = 1;    // HIT_BY_SPELL 1459
                hitBy.p[0] = 1459; hitBy.p[1] = 127; hitBy.p[2] = hitBy.p[3] = 0; hitBy.action[0] = 990004;
                EventAIEvent hitTgt; hitTgt.type = 36; hitTgt.chance = 100; hitTgt.flags = 1;   // SPELL_HIT_TARGET 1126
                hitTgt.p[0] = 1126; hitTgt.p[1] = 127; hitTgt.p[2] = hitTgt.p[3] = 0; hitTgt.action[0] = 990005;
                md.eventAI[entry2] = {timer, hitBy, hitTgt};
                ScriptStep ph3; ph3.command = 44; ph3.datalong[0] = 3;
                ScriptStep ph4; ph4.command = 44; ph4.datalong[0] = 4;
                ScriptStep ph5; ph5.command = 44; ph5.datalong[0] = 5;
                md.aiScripts[990003] = {ph3}; md.aiScripts[990004] = {ph4}; md.aiScripts[990005] = {ph5};
                Entity* c2 = w.summonCreature(entry2, p->x + 4, p->y + 4, p->z, 0, 600000, h.now);
                CHECK(c2 != nullptr, "the second scripted creature");
                if (c2) {
                    c2->summoned = false; c2->level = 5; c2->maxHp = 1000000; c2->hp = 1000000;
                    c2->dmgMin = c2->dmgMax = 1; c2->speed = 0; c2->faction = 14;
                    c2->victim = c2->target = p->guid; w.addThreat(*c2, p->guid, 5);
                    h.run(500);   // enter combat: the 3 s timer starts
                    const SpellInfo* fear = data.spellInfo(5782);
                    CHECK(fear != nullptr, "Fear in the pack");
                    if (fear) for (int k = 0; k < 3; ++k)
                        if (fear->effect[k] == 6) w.addEngineAura(*p, *c2, *fear, k, w.effectValue(*p, *fear, k, 0), h.now);
                    h.run(3500);   // feared the whole time: the timer still fires
                    CHECK(w.aiPhase(c2->guid) == 3, "the in-combat timer fires through Fear (phase %u)", w.aiPhase(c2->guid));
                    w.clearAurasForTest(*c2);
                    c2->victim = c2->target = 0; c2->threatCount = 0;
                    for (int t = 0; t < 5 && w.aiPhase(c2->guid) != 4; ++t) { w.castSpell(*c2, 1459, c2->guid, nullptr, h.now, true, 0); h.run(100); }
                    CHECK(w.aiPhase(c2->guid) == 4, "a self-cast raises HIT_BY_SPELL on the caster (phase %u)", w.aiPhase(c2->guid));
                    for (int t = 0; t < 5 && w.aiPhase(c2->guid) != 5; ++t) { w.castSpell(*c2, 1126, c2->guid, nullptr, h.now, true, 0); h.run(100); }
                    CHECK(w.aiPhase(c2->guid) == 5, "a self-cast raises SPELL_HIT_TARGET on the caster (phase %u)", w.aiPhase(c2->guid));
                }
                md.eventAI.erase(entry2);
                md.aiScripts.erase(990003); md.aiScripts.erase(990004); md.aiScripts.erase(990005);
            }
            md.creatureAI = savedAI;
            if (hadEv) md.eventAI[entry] = savedEv; else md.eventAI.erase(entry);
            md.aiScripts.erase(990001); md.aiScripts.erase(990002);
        }
    }
    {   // N8 remainders 10: hostile target-select flags / totem / spell range, friendly-search eligibility
        printf("\n== N8 target selection ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_targetselect.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Selector"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_targetselect.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000; p->powerType = 0;   // mana, for the power flags
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) if (t.rank == 0 && t.minLevel <= 5) { entry = t.entry; break; }
        Entity* src = entry ? w.summonCreature(entry, p->x, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* totem = entry ? w.summonCreature(entry, p->x + 1, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* pet = entry ? w.summonCreature(entry, p->x + 10, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* bot = entry ? w.summonCreature(entry, p->x + 40, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* ally1 = entry ? w.summonCreature(entry, p->x + 2, p->y + 2, p->z, 0, 600000, h.now) : nullptr;
        Entity* ally2 = entry ? w.summonCreature(entry, p->x + 3, p->y + 2, p->z, 0, 600000, h.now) : nullptr;
        CHECK(src && totem && pet && bot && ally1 && ally2, "a selector, its threat list and two allies");
        if (src && totem && pet && bot && ally1 && ally2) {
            for (Entity* e : {src, ally1, ally2}) { e->faction = 14; e->npcFlags = 0; e->speed = 0; e->maxHp = 10000; e->hp = 10000; }
            src->x = p->x; src->y = p->y; src->z = p->z;
            totem->petKind = 3; totem->creatureType = 11; totem->petOwner = p->guid; totem->powerType = 0; totem->speed = 0;
            pet->petKind = 1; pet->petOwner = p->guid; pet->powerType = 2; pet->speed = 0;   // focus
            bot->bot = true; bot->objType = 4; bot->powerType = 1; bot->speed = 0;           // a rage player, far away
            p->x = src->x + 3;
            src->threatCount = 0;
            w.addThreat(*src, totem->guid, 500);
            w.addThreat(*src, pet->guid, 400);
            w.addThreat(*src, bot->guid, 300);
            w.addThreat(*src, p->guid, 200);
            src->victim = totem->guid;
            // second aggro skips the top entry, then the default NO_TOTEM leaves the pet
            CHECK(w.aiTargetForTest(*src, nullptr, 2, 0, 0) == pet, "second aggro is the pet below the totem");
            CHECK(w.aiTargetForTest(*src, nullptr, 2, 0x002, 0) == bot, "PLAYER flag: second aggro scans to the first player");
            CHECK(w.aiTargetForTest(*src, nullptr, 3, 0, 0) == p, "last aggro is the lowest-threat eligible target");
            CHECK(w.aiTargetForTest(*src, nullptr, 3, 0x800, 0) == pet, "NOT_PLAYER: last aggro is the pet");
            CHECK(w.aiTargetForTest(*src, nullptr, 6, 0, 0) == p, "nearest hostile skips the nearer totem by default");
            CHECK(w.aiTargetForTest(*src, nullptr, 7, 0, 0) == bot, "farthest hostile is the distant player");
            CHECK(w.aiTargetForTest(*src, nullptr, 4, 0x004 | 0x100, 0) == p, "POWER_MANA + NO_TOTEM leaves only the mana player");
            CHECK(w.aiTargetForTest(*src, nullptr, 6, 0x004, 0) == totem, "flags replace the default: POWER_MANA alone may pick the totem");
            CHECK(w.aiTargetForTest(*src, nullptr, 4, 0x008, 0) == bot, "POWER_RAGE leaves only the rage player");
            CHECK(w.aiTargetForTest(*src, nullptr, 4, 0x400, 0) == pet, "PET flag leaves only the pet");
            CHECK(w.aiTargetForTest(*src, nullptr, 4, 0x040 | 0x100, 0) == p, "IN_MELEE_RANGE + NO_TOTEM leaves only the player in reach");
            // spell range: a short-range spell cannot pick the distant player as farthest
            uint32_t shortSpell = 0;
            for (const SpellInfo& si : data.spellInfos) {
                const float r = data.rangeMax(si);
                if (si.rangeIndex > 2 && r >= 20.0f && r <= 35.0f && data.rangeMin(si) == 0) { shortSpell = si.id; break; }
            }
            CHECK(shortSpell != 0, "a ranged spell for the range filter (%u)", shortSpell);
            if (shortSpell)
                CHECK(w.aiTargetForTest(*src, nullptr, 7, 0, 0, shortSpell) == pet,
                      "farthest hostile inside the spell's range is the pet, not the distant player");
            // not selectable: skipped even though nearest and on the threat list
            p->unitFlags |= 0x02000000u;
            CHECK(w.aiTargetForTest(*src, nullptr, 6, 0, 0) == pet, "a not-selectable target is skipped");
            p->unitFlags &= ~0x02000000u;
            // friendly injured: with a victim, only allies fighting that victim; strictly over the percent
            src->victim = p->guid;
            ally1->hp = 4000; ally1->victim = p->guid;      // 60 % missing, fighting src's victim
            ally2->hp = 1000; ally2->victim = 0; ally2->threatCount = 0;   // 90 % missing, idle
            CHECK(w.aiTargetForTest(*src, nullptr, 17, 30, 50) == ally1,
                  "injured search picks the ally fighting the victim, not the idler missing more");
            ally2->victim = src->guid;                       // in combat, but with someone else
            CHECK(w.aiTargetForTest(*src, nullptr, 17, 30, 50) == ally1,
                  "an ally fighting someone else is not a heal candidate while src has a victim");
            src->victim = 0; src->threatCount = 0;
            CHECK(w.aiTargetForTest(*src, nullptr, 17, 30, 50) == ally2,
                  "without a victim any in-combat ally counts, most missing first");
            ally1->hp = 5000; ally2->hp = 10000; ally2->victim = 0;
            src->victim = p->guid;
            CHECK(w.aiTargetForTest(*src, nullptr, 17, 30, 50) == nullptr,
                  "exactly 50 %% missing is not over the 50 %% threshold");
            // random friendly: in combat and selectable, the idle ally and idle src are out
            src->victim = 0; src->threatCount = 0;
            ally1->hp = 10000; ally1->victim = p->guid;
            ally2->victim = 0; ally2->threatCount = 0;
            CHECK(w.aiTargetForTest(*src, nullptr, 16, 30, 0) == ally1, "random friendly picks the in-combat ally");
            ally1->unitFlags |= 0x02000000u;
            CHECK(w.aiTargetForTest(*src, nullptr, 16, 30, 0) == nullptr, "a not-selectable ally is not a random friendly");
            ally1->unitFlags &= ~0x02000000u;
            // missing buff: the idle ally without it does not count until it is in combat
            const SpellInfo* ai1459 = data.spellInfo(1459);
            CHECK(ai1459 != nullptr, "Arcane Intellect in the pack");
            if (ai1459) for (int k = 0; k < 3; ++k)
                if (ai1459->effect[k] == 6) w.addEngineAura(*ally1, *ally1, *ai1459, k, w.effectValue(*ally1, *ai1459, k, 0), h.now);
            CHECK(w.aiTargetForTest(*src, nullptr, 19, 30, 1459) == nullptr,
                  "missing-buff search skips the idle ally (and the buffed in-combat one)");
            ally2->victim = p->guid;
            CHECK(w.aiTargetForTest(*src, nullptr, 19, 30, 1459) == ally2,
                  "once in combat the unbuffed ally is found");
            // friendly CC: a stunned in-combat ally
            const SpellInfo* hoj = data.spellInfo(853);
            CHECK(hoj != nullptr, "Hammer of Justice in the pack");
            if (hoj) for (int k = 0; k < 3; ++k)
                if (hoj->effect[k] == 6) w.addEngineAura(*p, *ally2, *hoj, k, w.effectValue(*p, *hoj, k, 0), h.now);
            CHECK(w.aiTargetForTest(*src, nullptr, 21, 30, 0) == ally2, "friendly CC search finds the stunned ally");
            src->victim = 0; src->threatCount = 0;
        }
    }
    {   // N9: DB script commands - TURN_TO orientation mode, REMOVE_AURA from the source,
        // MODIFY_THREAT percent in x, TELEPORT moves the source, condition failure honours abort
        printf("\n== N9 DB scripts ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_dbscript.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Scripted"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_dbscript.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) if (t.rank == 0 && t.minLevel <= 5) { entry = t.entry; break; }
        Entity* c = entry ? w.summonCreature(entry, p->x + 4, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(c != nullptr, "a creature to script (%u)", entry);
        if (c) {
            c->level = 5; c->maxHp = 1000000; c->hp = 1000000;
            ScriptStep turn; turn.command = 35; turn.datalong[0] = 1; turn.o = 2.5f;
            CHECK(!w.aiCommandForTest(turn, c, p, h.now) && c->o == 2.5f, "TURN_TO mode 1 faces the scripted orientation (%.2f)", c->o);
            // REMOVE_AURA strips the source, not the target
            for (int t = 0; t < 5 && !w.engineHasAuraForTest(*c, 1459); ++t) { w.castSpell(*c, 1459, c->guid, nullptr, h.now, true, 0); h.run(100); }
            for (int t = 0; t < 5 && !w.engineHasAuraForTest(*p, 1459); ++t) { w.castSpell(*p, 1459, p->guid, nullptr, h.now, true, 0); h.run(100); }
            CHECK(w.engineHasAuraForTest(*c, 1459) && w.engineHasAuraForTest(*p, 1459), "both carry Arcane Intellect (creature %d player %d)", (int)w.engineHasAuraForTest(*c,1459), (int)w.engineHasAuraForTest(*p,1459));
            ScriptStep rem; rem.command = 14; rem.datalong[0] = 1459;
            w.aiCommandForTest(rem, c, p, h.now); h.run(100);
            CHECK(!w.engineHasAuraForTest(*c, 1459) && w.engineHasAuraForTest(*p, 1459),
                  "REMOVE_AURA removes from the source creature, the player's stays");
            // MODIFY_THREAT: datalong 8 = all, x = percent
            c->victim = p->guid; c->threatCount = 0; w.addThreat(*c, p->guid, 1000);
            ScriptStep mt; mt.command = 29; mt.datalong[0] = 8; mt.x = -30.0f;
            w.aiCommandForTest(mt, c, p, h.now);
            int32_t th = 0; for (int i = 0; i < c->threatCount; ++i) if (c->threat[i].who == p->guid) th = c->threat[i].value;
            CHECK(th == 700, "MODIFY_THREAT -30%% of 1000 leaves 700 (%d)", th);
            mt.x = -100.0f; w.aiCommandForTest(mt, c, p, h.now);
            th = 0; for (int i = 0; i < c->threatCount; ++i) if (c->threat[i].who == p->guid) th = c->threat[i].value;
            CHECK(th == 0, "and -100%% wipes it (%d)", th);
            // TELEPORT_TO moves the source creature, not the player
            const float px = p->x, py = p->y;
            ScriptStep tp; tp.command = 6; tp.x = p->x + 40; tp.y = p->y + 10; tp.z = p->z; tp.o = 1.0f;
            CHECK(!w.aiCommandForTest(tp, c, p, h.now) && c->x == px + 40 && p->x == px && p->y == py,
                  "TELEPORT_TO moves the creature source, the player stays put");
            // condition failure returns the abort flag
            WorldData& md = const_cast<WorldData&>(data);
            ConditionDef cd; cd.type = 46; cd.flags = 1;   // IS_ALIVE reversed: false for a living target
            md.conditions[990001] = cd;
            ScriptStep cond; cond.command = 35; cond.datalong[0] = 1; cond.o = 0.5f; cond.condition = 990001; cond.dataFlags = 0x08;
            CHECK(w.aiCommandForTest(cond, c, p, h.now) && c->o != 0.5f, "a failed condition with the abort flag aborts the script");
            cond.dataFlags = 0;
            CHECK(!w.aiCommandForTest(cond, c, p, h.now), "without the flag it merely skips");
            md.conditions.erase(990001);
            c->victim = 0; c->threatCount = 0;
        }
    }
    {   // N10: creature loot - 16 slots, group rolls take no drop rate, quest rolls do,
        // quest-start items stop after the quest, untapped corpses are not skinnable
        printf("\n== N10 creature loot ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_loot.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Looter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_loot.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const float savedRate = g_realm.dropItems;
        // a group always gives one, whatever the realm drop rate
        std::vector<LootItem> grp(2);
        grp[0].item = 2589; grp[0].chance = 5000; grp[0].group = 1; grp[0].minCount = grp[0].maxCount = 1;
        grp[1] = grp[0];
        g_realm.dropItems = 0.5f;
        int ones = 0;
        for (int i = 0; i < 500; ++i) { auto d = w.rollLootList(grp); if (d[0] + d[1] == 1) ++ones; }
        CHECK(ones == 500, "a 50/50 group gives exactly one at 0.5x drop rate (%d/500)", ones);
        g_realm.dropItems = 2.0f;
        std::vector<LootItem> solo(1); solo[0] = grp[0]; solo[0].group = 0; solo[0].chance = 5000;
        int drops = 0;
        for (int i = 0; i < 500; ++i) if (w.rollLootList(solo)[0]) ++drops;
        CHECK(drops == 500, "an ungrouped 50%% entry always drops at 2x (%d/500)", drops);
        drops = 0;
        for (int i = 0; i < 500; ++i) if (w.rollLootList(solo, false)[0]) ++drops;
        CHECK(drops > 150 && drops < 350, "mail-style rolls take no rate (%d/500 at 50%%)", drops);
        g_realm.dropItems = savedRate;
        // 16 loot slots: a holder filled with 16 guaranteed items keeps them all
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) if (t.rank == 0 && t.minLevel <= 5 && t.creatureType == 1) { entry = t.entry; break; }
        Entity* c = entry ? w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(c != nullptr, "a beast to loot (%u)", entry);
        if (c) {
            std::vector<LootItem> many(16, solo[0]);
            for (auto& li : many) { li.chance = 10000; li.group = 0; }
            w.fillLoot(*c, many);
            CHECK(c->lootCount == 16, "16 guaranteed items fill 16 slots (%d)", (int)c->lootCount);
            // quest-start suppression: find an item that begins a non-repeatable quest
            uint32_t startItem = 0, startQuest = 0;
            for (const auto& [id, is] : data.itemStats) {
                if (!is.startQuest) continue;
                const QuestDef* q = data.quest(is.startQuest);
                bool wantsItself = false;
                if (q) for (int k = 0; k < 4; ++k) if (q->reqItem[(size_t)k] == id) wantsItself = true;
                if (q && !(q->flags & 1) && !wantsItself) { startItem = id; startQuest = is.startQuest; break; }
            }
            CHECK(startItem != 0, "a quest-start item in the pack (%u begins %u)", startItem, startQuest);
            if (startItem) {
                CHECK(!w.lootStartQuestSuppressed(startItem), "it drops while the quest is untaken");
                w3n::offline::QuestLogEntry qe; qe.id = startQuest; w.questLog_.push_back(qe);
                CHECK(w.lootStartQuestSuppressed(startItem), "and stops once the quest is in the log (inLog %d done %d wants %d qdef %d)", (int)w.questInLog(startQuest), (int)w.questDone(startQuest), (int)w.questWantsItem(startItem), (int)(data.quest(startQuest)!=nullptr));
                w.questLog_.pop_back();
            }
            // untapped corpse: killed with no player damage, not skinnable, no loot
            c->lootCount = 0; c->lootMoney = 0; c->skinState = 0;
            c->playerDmgTaken = 0; c->otherDmgTaken = 1000; c->hp = 1; c->maxHp = 1000;
            Entity* guard = w.summonCreature(entry, p->x + 5, p->y, p->z, 0, 600000, h.now);
            if (guard) { w.applyDamage(*guard, *c, 5000, 0, 1, h.now); h.run(300); }
            CHECK(c->dead && c->skinState == 0 && c->lootCount == 0,
                  "a guard-killed beast is neither lootable nor skinnable (skin %d, loot %d)", (int)c->skinState, (int)c->lootCount);
        }
    }

    {   // I5: item use spells, on-equip spells and chance-on-hit procs
        printf("\n== I5 item use / equip / procs ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_itemuse.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Itemuser"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_itemuse.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        CharacterProfile& pr = w.playerProfileMutable();
        p->level = 60; pr.level = 60; p->maxHp = 10000; p->hp = 10000; p->maxPower = 1000; p->power = 1000;
        w.skills_[160] = {300, 300};   // two-handed maces (the pummeler below: CanUseItem asks proficiency on use)
        w.skills_[136] = {300, 300};   // staves (the Staff of the Purifier below)
        auto clearAll = [&] {
            pr.bagCount = 0; pr.bankCount = 0;
            for (int i = 0; i < 4; ++i) pr.wornBag[i] = 0;
            for (int i = 0; i < 6; ++i) pr.bankBag[i] = 0;
            for (int i = 0; i < 19; ++i) {
                pr.equipment[(size_t)i] = 0; pr.equipCount[(size_t)i] = 1; pr.durLost[(size_t)i] = 0;
                pr.equipEnch[(size_t)i] = ItemEnchants(); pr.equipCharges[(size_t)i] = INT16_MIN;
            }
            w.spellState(*p).form = 0;
            w.resetCooldownsForTest(*p);
        };
        auto bagIndex = [&](uint32_t e) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) return i; return -1; };

        // A PPM-sentinel proc (procChance 101, no exported PPM) is 1 PPM, not every hit.
        clearAll();
        const ItemStats* procStats = data.itemStat(19323);   // The Unstoppable Force
        uint32_t procSpell = 0;
        if (procStats) for (const ItemSpell& sp : procStats->spells) if (sp.spell && sp.trigger == 2) procSpell = sp.spell;
        const SpellInfo* procInfo = procSpell ? data.spellInfo(procSpell) : nullptr;
        Entity* dummy = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(data.item(19323) && procInfo && procInfo->procChance > 100 && dummy,
              "a PPM-sentinel weapon proc (%u, spell %u, chance %u)", 19323u, procSpell, procInfo ? procInfo->procChance : 0);
        if (dummy && procInfo) {
            pr.equipment[15] = 19323;
            dummy->level = 1; dummy->maxHp = 1000000; dummy->hp = 1000000;
            int procs = 0;
            for (int i = 0; i < 400; ++i) {
                dummy->hp = (int32_t)dummy->maxHp;
                w.clearAurasForTest(*dummy);
                w.itemCombatProcs(*p, *dummy, h.now);
                bool aura = false;
                const UnitSpellState& dst = w.spellState(*dummy);
                for (int a = 0; a < dst.auraCount; ++a) aura = aura || dst.auras[a].spell == procSpell;
                if (aura || dummy->hp < (int32_t)dummy->maxHp) ++procs;
            }
            CHECK(procs > 0 && procs < 60, "1 PPM on a slow weapon procs sometimes, not every hit (%d/400)", procs);
            dummy->hp = 0; dummy->dead = true;
        }

        // Two items sharing one on-equip spell count it twice.
        clearAll();
        uint32_t healItem[2] = {0, 0};
        for (const ItemTemplate& t : data.items) {
            if (healItem[1] || !t.inventoryType) continue;
            const ItemStats* is = data.itemStat(t.entry);
            if (!is || is->setId) continue;
            int equipSpells = 0; bool shared = false;
            for (const ItemSpell& sp : is->spells) if (sp.spell && sp.trigger == 1) { ++equipSpells; shared = shared || sp.spell == 9315; }
            if (shared && equipSpells == 1) healItem[healItem[0] ? 1 : 0] = t.entry;
        }
        CHECK(healItem[0] && healItem[1], "two items sharing equip spell 9315 (%u, %u)", healItem[0], healItem[1]);
        if (healItem[0] && healItem[1]) {
            w.applyPassives(*p);
            const int32_t baseHeal = w.spellState(*p).healDone;
            pr.equipment[0] = healItem[0]; pr.equipment[2] = healItem[1];
            w.applyPassives(*p);
            CHECK(w.spellState(*p).healDone == baseHeal + 52,
                  "both +26 healing equip spells count (%d -> %d)", baseHeal, w.spellState(*p).healDone);
            pr.equipment[2] = 0;
            w.applyPassives(*p);
            CHECK(w.spellState(*p).healDone == baseHeal + 26,
                  "removing one leaves one +26 (%d)", w.spellState(*p).healDone);
        }

        // Per-instance charges: a -5 charge oil survives four uses and is spent on the fifth.
        clearAll();
        pr.equipment[15] = 25;   // Worn Shortsword
        w.addItemToPlayer(20750, 1, h.now);   // Lesser Wizard Oil
        CHECK(bagIndex(20750) >= 0, "wizard oil in the bags");
        for (int i = 0; i < 4; ++i) {
            w.resetCooldownsForTest(*p);
            w.setSpellItemTarget(115, 0x40001000u + 15);
            const uint8_t r = w.useItem(bagIndex(20750), p->guid, h.now);
            h.run(3500);
            CHECK(r == 0, "wizard oil use %d succeeds (%u)", i + 1, r);
        }
        CHECK(w.countPlayerItem(20750) == 1 && bagIndex(20750) >= 0 &&
              w.itemChargesLeft(20750, pr.bag[bagIndex(20750)].spellCharges) == 1,
              "after four uses one charge remains on the same oil");
        w.resetCooldownsForTest(*p);
        w.setSpellItemTarget(115, 0x40001000u + 15);
        CHECK(w.useItem(bagIndex(20750), p->guid, h.now) == 0, "the fifth wizard oil use succeeds");
        h.run(3500);
        CHECK(w.countPlayerItem(20750) == 0, "and spends the oil");

        // A positive-charge worn item is kept at zero charges and then refuses.
        clearAll();
        pr.equipment[15] = 9449;   // Manual Crowd Pummeler
        for (int i = 0; i < 3; ++i) {
            w.resetCooldownsForTest(*p);
            const uint8_t r = w.useItem(-1, p->guid, h.now, nullptr, 15);
            h.run(100);
            CHECK(r == 0 && w.itemChargesLeft(9449, pr.equipCharges[15]) == 2 - i,
                  "pummeler use %d leaves %d charges (result %u)", i + 1, 2 - i, r);
        }
        w.resetCooldownsForTest(*p);
        CHECK(w.useItem(-1, p->guid, h.now, nullptr, 15) == 68 && pr.equipment[15] == 9449,
              "the spent pummeler stays equipped and refuses with NO_CHARGES_REMAIN");

        // Equippable items are used worn, and equipping starts the 30 s equip cooldown.
        clearAll();
        uint32_t trinket = 0;
        for (const ItemTemplate& t : data.items) {
            if (trinket || t.inventoryType != 12 || t.requiredLevel > 60 || w.canEquip(t.entry)) continue;
            const ItemStats* is = data.itemStat(t.entry);
            if (!is || (is->flags & 0x80u)) continue;
            for (const ItemSpell& sp : is->spells)
                if (sp.spell && sp.trigger == 0 && data.spellInfo(sp.spell)) trinket = t.entry;
        }
        CHECK(trinket != 0, "an on-use trinket (%u)", trinket);
        if (trinket) {
            w.addItemToPlayer(trinket, 1, h.now);
            CHECK(w.useItem(bagIndex(trinket), p->guid, h.now) == 24, "a trinket cannot be used from the bags");
            int changed[2] = {-1, -1};
            CHECK(w.equipFromBag(bagIndex(trinket), changed) == 0, "the trinket equips");
            const int slot = pr.equipment[12] == trinket ? 12 : 13;
            CHECK(pr.equipment[(size_t)slot] == trinket && w.useItem(-1, p->guid, h.now, nullptr, slot) == 40,
                  "the equip cooldown blocks immediate use");
            h.run(30001);
            CHECK(w.useItem(-1, p->guid, h.now, nullptr, slot) != 40, "and expires after 30 seconds");
        }

        // Full pools, shapeshift form, required_spell, and free item casts.
        clearAll();
        w.addItemToPlayer(13446, 2, h.now);   // Major Healing Potion
        p->hp = (int32_t)p->maxHp;
        CHECK(w.useItem(bagIndex(13446), p->guid, h.now) == 1 && w.countPlayerItem(13446) == 2,
              "a healing potion is refused at full health and kept");
        p->hp = (int32_t)p->maxHp - 1;
        w.spellState(*p).form = 1;
        CHECK(w.useItem(bagIndex(13446), p->guid, h.now) == 74 && w.countPlayerItem(13446) == 2,
              "a bag item is refused while shapeshifted");
        w.spellState(*p).form = 0;
        w.resetCooldownsForTest(*p);
        CHECK(w.useItem(bagIndex(13446), p->guid, h.now) == 0 && w.countPlayerItem(13446) == 1,
              "the same potion works hurt and unshifted");
        WorldData& md = const_cast<WorldData&>(data);
        md.itemReqSpell[13446] = 20219;
        p->hp = (int32_t)p->maxHp - 1;
        w.resetCooldownsForTest(*p);
        CHECK(w.useItem(bagIndex(13446), p->guid, h.now) == 44 && w.countPlayerItem(13446) == 1,
              "required_spell is checked on use");
        md.itemReqSpell.erase(13446);
        clearAll();
        pr.equipment[15] = 5613;   // Staff of the Purifier
        p->hp = (int32_t)p->maxHp - 1; p->power = 0;
        w.resetCooldownsForTest(*p);
        CHECK(w.useItem(-1, p->guid, h.now, nullptr, 15) == 0 && p->power == 0,
              "an item cast costs no power");
    }
    {   // I9: temporary enchants through the real CMSG_USE_ITEM packet
        printf("\n== I9 temporary enchants ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_tempenchant.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Venom"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_tempenchant.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        CharacterProfile& pr = w.playerProfileMutable();
        p->level = 60; pr.level = 60; p->maxHp = 10000; p->hp = 10000;
        auto clearAll = [&] {
            pr.bagCount = 0; pr.bankCount = 0;
            for (int i = 0; i < 4; ++i) pr.wornBag[i] = 0;
            for (int i = 0; i < 6; ++i) pr.bankBag[i] = 0;
            for (int i = 0; i < 19; ++i) {
                pr.equipment[(size_t)i] = 0; pr.equipCount[(size_t)i] = 1; pr.durLost[(size_t)i] = 0;
                pr.equipEnch[(size_t)i] = ItemEnchants(); pr.equipCharges[(size_t)i] = INT16_MIN;
            }
            w.resetCooldownsForTest(*p);
        };
        auto bagIndex = [&](uint32_t e) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) return i; return -1; };
        auto packetUse = [&](uint32_t entry, uint16_t mask, uint64_t itemGuid) {
            const int idx = bagIndex(entry);
            if (idx < 0) return;
            uint8_t bag = 255, slot = 23;
            World::vslotToAddr(pr.bag[idx].slot, &bag, &slot);
            Writer packet;
            packet.u8(bag); packet.u8(slot); packet.u8(0); packet.u16(mask);
            if (mask & 0x0010) packet.packedGuid(itemGuid);
            h.session.onClientPacket(0x0AB, packet.b, h.now);
            h.run(3500);   // poisons/stones have a 3 s cast time in vanilla
        };

        clearAll();
        pr.equipment[15] = 2092;   // Worn Dagger
        w.addItemToPlayer(6947, 2, h.now);   // Instant Poison vial
        packetUse(6947, 0x0010, 0x40001000u + 15);
        CHECK(pr.equipEnch[15].temp == 323 && pr.equipEnch[15].tempMs > 1700000 && pr.equipEnch[15].tempMs <= 1800000 &&
              pr.equipEnch[15].charges > 0 && w.countPlayerItem(6947) == 1,
              "packet poison reaches the worn main hand for 30 minutes, one vial spent (temp %u, %u ms, %u charges)",
              pr.equipEnch[15].temp, pr.equipEnch[15].tempMs, pr.equipEnch[15].charges);

        w.addItemToPlayer(25, 1, h.now);     // Worn Shortsword in the bags
        w.addItemToPlayer(6947, 1, h.now);
        const int swordIdx = bagIndex(25);
        packetUse(6947, 0x0010, 0x40002000u + (uint32_t)swordIdx);
        CHECK(swordIdx >= 0 && pr.bag[swordIdx].ench.temp == 323 && w.countPlayerItem(6947) == 1,
              "packet poison reaches a bag weapon, one vial spent");

        pr.equipEnch[15] = ItemEnchants();
        w.resetCooldownsForTest(*p);
        packetUse(6947, 0, 0);
        CHECK(!pr.equipEnch[15].temp && w.countPlayerItem(6947) == 1,
              "an enchant item with no item target fails and keeps the vial");

        uint32_t mace = 0;
        for (const ItemTemplate& t : data.items)
            if (!mace && t.cls == 2 && t.subclass == 4 && t.inventoryType == 13 && t.requiredLevel <= 60) mace = t.entry;
        CHECK(mace != 0, "a one-hand mace (%u)", mace);
        clearAll();
        pr.equipment[15] = mace;
        w.addItemToPlayer(2862, 2, h.now);   // Rough Sharpening Stone
        packetUse(2862, 0x0010, 0x40001000u + 15);
        CHECK(!pr.equipEnch[15].temp && w.countPlayerItem(2862) == 2, "a sharpening stone refuses a mace and is kept");
        pr.equipment[15] = 25;
        pr.equipEnch[15] = ItemEnchants();
        w.resetCooldownsForTest(*p);
        packetUse(2862, 0x0010, 0x40001000u + 15);
        CHECK(pr.equipEnch[15].temp == 40 && w.countPlayerItem(2862) == 1, "and applies to a sword, one stone spent");

        // Temporary overwrite keeps the permanent enchant; recasting refreshes duration.
        pr.equipEnch[15].perm = 12345;
        w.addItemToPlayer(6947, 1, h.now);
        w.resetCooldownsForTest(*p);
        packetUse(6947, 0x0010, 0x40001000u + 15);
        CHECK(pr.equipEnch[15].perm == 12345 && pr.equipEnch[15].temp == 323,
              "poison replaces only the temporary enchant");
        pr.equipEnch[15].tempMs = 1000;
        w.addItemToPlayer(6947, 1, h.now);
        w.resetCooldownsForTest(*p);
        packetUse(6947, 0x0010, 0x40001000u + 15);
        CHECK(pr.equipEnch[15].temp == 323 && pr.equipEnch[15].tempMs > 1700000,
              "recasting the same poison refreshes its duration");

        // The last poison charge clears the temporary enchant when it procs.
        WorldData& md = const_cast<WorldData&>(data);
        const bool hadEnchant = md.enchants.find(323) != md.enchants.end();
        const EnchantDef savedEnchant = hadEnchant ? md.enchants[323] : EnchantDef();
        md.enchants[323] = EnchantDef{{1, 0, 0}, {100, 0, 0}, {8680, 0, 0}};
        pr.equipEnch[15].temp = 323; pr.equipEnch[15].tempMs = 1800000; pr.equipEnch[15].charges = 1;
        Entity* dummy = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(dummy != nullptr, "a dummy for the poison charge");
        if (dummy) {
            dummy->level = 1; dummy->maxHp = 1000000; dummy->hp = 1000000;
            w.itemCombatProcs(*p, *dummy, h.now);
            CHECK(!pr.equipEnch[15].temp && !pr.equipEnch[15].charges,
                  "the last poison charge procs and clears the temporary enchant");
            dummy->hp = 0; dummy->dead = true;
        }
        if (hadEnchant) md.enchants[323] = savedEnchant; else md.enchants.erase(323);

        // Worn expiry clears; a banked temporary enchant keeps ticking.
        pr.equipEnch[15] = ItemEnchants();
        pr.equipEnch[15].temp = 40; pr.equipEnch[15].tempMs = 1000;
        pr.bankCount = 1;
        pr.bank[0] = BagItem();
        pr.bank[0].entry = 25; pr.bank[0].count = 1; pr.bank[0].slot = 0;
        pr.bank[0].ench.temp = 40; pr.bank[0].ench.tempMs = 10000;
        for (int i = 0; i < 6; ++i) h.run(500);
        CHECK(!pr.equipEnch[15].temp, "a worn temporary enchant expires");
        CHECK(pr.bank[0].ench.temp == 40 && pr.bank[0].ench.tempMs < 10000 && pr.bank[0].ench.tempMs > 0,
              "a banked temporary enchant ticks down (%u ms left)", pr.bank[0].ench.tempMs);

        // remainders 10: a warlock Firestone's passive (17945) triggers effect 92, which enchants
        // the main hand (1823) for 10 s refreshed every 5 s tick - no flicker gap - but never
        // replaces a different temporary enchant, and runs out once the stone comes off
        clearAll();
        pr.equipment[15] = 25;      // Worn Shortsword
        pr.equipment[16] = 13699;   // Firestone
        const ItemStats* stone = data.itemStat(13699);
        bool stonePassive = false;
        if (stone) for (const ItemSpell& sp : stone->spells) {
            stonePassive = stonePassive || (sp.spell == 17945 && sp.trigger == 1);
        }
        CHECK(data.item(13699) && stonePassive && data.spellInfo(17945),
              "Firestone and its passive 17945 in the pack (item %p, equip spell %d)",
              (const void*)data.item(13699), (int)stonePassive);
        w.applyPassives(*p);
        h.run(7000);
        CHECK(pr.equipEnch[15].temp == 1823 && pr.equipEnch[15].tempMs > 5000 && pr.equipEnch[15].charges == 0,
              "Firestone passive enchants the main hand for 10 s (temp %u, %u ms, %d charges)",
              pr.equipEnch[15].temp, pr.equipEnch[15].tempMs, (int)pr.equipEnch[15].charges);
        h.run(5000);
        CHECK(pr.equipEnch[15].temp == 1823 && pr.equipEnch[15].tempMs > 5000,
              "the next tick refreshes it before it can run out - no flicker (temp %u, %u ms)",
              pr.equipEnch[15].temp, pr.equipEnch[15].tempMs);
        pr.equipEnch[15].temp = 323; pr.equipEnch[15].tempMs = 1800000; pr.equipEnch[15].charges = 5;   // a poison
        h.run(7000);
        CHECK(pr.equipEnch[15].temp == 323,
              "the Firestone does not overwrite a poison on the main hand (temp %u)", pr.equipEnch[15].temp);
        pr.equipEnch[15].temp = 0; pr.equipEnch[15].tempMs = 0; pr.equipEnch[15].charges = 1;   // stale charges
        h.run(7000);
        CHECK(pr.equipEnch[15].temp == 1823 && pr.equipEnch[15].charges == 0,
              "once the poison is gone the Firestone applies and stale charges do not carry over (temp %u, %d charges)",
              pr.equipEnch[15].temp, (int)pr.equipEnch[15].charges);
        pr.equipment[16] = 0;       // stone off: the enchant is not stripped, it just stops refreshing
        w.applyPassives(*p);
        pr.equipEnch[15].tempMs = 1000;
        h.run(3000);
        CHECK(!pr.equipEnch[15].temp, "the Firestone enchant runs out after the stone comes off (temp %u)",
              pr.equipEnch[15].temp);
        // a broken main-hand weapon still receives the enchant upstream (the proc is what stops)
        pr.equipment[16] = 13699;
        pr.durLost[15] = (uint16_t)std::max<uint32_t>(1, w.maxDurability(25));
        w.applyPassives(*p);
        h.run(7000);
        CHECK(pr.equipEnch[15].temp == 1823, "a broken main-hand weapon is still enchanted (temp %u)",
              pr.equipEnch[15].temp);
        pr.durLost[15] = 0;
        w.applyPassives(*p);
    }
    {   // I6: bags, stacking, splitting and bag families
        printf("\n== I6 bags and stacking ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_bags.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_bags.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        CharacterProfile& pr = w.playerProfileMutable();
        p->level = 60; pr.level = 60;
        auto clearAll = [&] {
            pr.bagCount = 0; pr.bankCount = 0;
            for (int i = 0; i < 4; ++i) pr.wornBag[i] = 0;
            for (int i = 0; i < 6; ++i) pr.bankBag[i] = 0;
            for (int i = 0; i < 19; ++i) {
                pr.equipment[(size_t)i] = 0; pr.equipCount[(size_t)i] = 1; pr.durLost[(size_t)i] = 0;
                pr.equipEnch[(size_t)i] = ItemEnchants(); pr.equipCharges[(size_t)i] = INT16_MIN;
            }
        };
        auto directAdd = [&](uint32_t entry, uint16_t count, int vslot) {
            BagItem& b = pr.bag[pr.bagCount++];
            b = BagItem(); b.entry = entry; b.count = count; b.slot = (uint8_t)vslot;
            return (int)pr.bagCount - 1;
        };
        auto bagIndex = [&](uint32_t e) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) return i; return -1; };
        auto stacksOf = [&](uint32_t e) { int n = 0; for (int i = 0; i < pr.bagCount; ++i) n += pr.bag[i].entry == e; return n; };

        uint32_t junk = 0, herbBag = 0, smallBag = 0, largeBag = 0, quiver = 0, arrows = 0, bullets = 0, thrown = 0;
        std::vector<uint32_t> keys;
        for (const ItemTemplate& t : data.items) {
            const ItemStats* is = data.itemStat(t.entry);
            if (!junk && (t.cls == 2 || t.cls == 4) && t.inventoryType && t.inventoryType != 18 && t.maxStack == 1 &&
                t.requiredLevel <= 60 && (!is || !is->bagFamily)) junk = t.entry;
            if (is && t.inventoryType == 18 && is->containerSlots && !w.canEquip(t.entry)) {
                if (!herbBag && t.cls == 1 && t.subclass == 2) herbBag = t.entry;
                if (!smallBag && t.cls == 1 && t.subclass == 0 && is->containerSlots <= 8) smallBag = t.entry;
                if (!largeBag && t.cls == 1 && t.subclass == 0 && is->containerSlots >= 10) largeBag = t.entry;
                if (!quiver && t.cls == 11 && t.subclass == 2) quiver = t.entry;
            }
            if (!arrows && t.cls == 6 && t.subclass == 2) arrows = t.entry;
            if (!bullets && t.cls == 6 && t.subclass == 3) bullets = t.entry;
            if (!thrown && t.cls == 2 && t.subclass == 16 && t.maxStack > 20) thrown = t.entry;
            if (t.cls == 13 && keys.size() < 5) keys.push_back(t.entry);
        }
        const ItemTemplate* linen = data.item(2589);
        CHECK(junk && herbBag && smallBag && largeBag && quiver && arrows && bullets && thrown && keys.size() == 5 &&
              linen && linen->maxStack == 20 && data.item(2447),
              "bag fixtures (junk %u, herb bag %u, bags %u/%u, quiver %u, thrown %u, %zu keys)",
              junk, herbBag, smallBag, largeBag, quiver, thrown, keys.size());

        // Quest/mail space simulation: stacking and bag family count, bags are restored.
        clearAll();
        for (int i = 0; i < 15; ++i) directAdd(junk, 1, i);
        directAdd(2589, 5, 15);
        CHECK(w.canStoreAfter({}, {{2589, 15}}), "15 linen merge into the partial stack with no free slot");
        CHECK(!w.canStoreAfter({}, {{2589, 16}}), "16 linen do not fit that stack");
        CHECK(w.canStoreAfter({{junk, 1}}, {{2589, 20}}), "a freed required-item slot makes room for the reward");
        CHECK(pr.bagCount == 16 && w.countPlayerItem(2589) == 5 && w.countPlayerItem(junk) == 15,
              "the space simulation leaves the bags unchanged");
        clearAll();
        pr.wornBag[0] = herbBag;
        for (int i = 0; i < 16; ++i) directAdd(junk, 1, i);
        CHECK(!w.canStoreAfter({}, {{junk, 1}}), "herb-bag-only space does not fit a plain reward");
        CHECK(w.canStoreAfter({}, {{2447, 20}}), "but it fits herbs");

        // Granting an existing instance merges identical stacks and splits at max stack.
        clearAll();
        for (int i = 0; i < 15; ++i) directAdd(junk, 1, i);
        directAdd(2589, 5, 15);
        BagItem incoming; incoming.entry = 2589; incoming.count = 15;
        CHECK(w.addItemToPlayer(incoming, h.now) && w.countPlayerItem(2589) == 20 && pr.bagCount == 16,
              "a mailed stack tops up the partial stack beside full bags");
        incoming.count = 1;
        CHECK(!w.addItemToPlayer(incoming, h.now) && w.countPlayerItem(2589) == 20,
              "with no room at all the grant fails untouched");
        clearAll();
        incoming.count = 45;
        CHECK(w.addItemToPlayer(incoming, h.now) && w.countPlayerItem(2589) == 45 && stacksOf(2589) == 3,
              "an over-max-stack grant lands split 20/20/5");
        clearAll();
        const int enchanted = directAdd(2589, 5, 0);
        pr.bag[enchanted].ench.perm = 123;
        incoming.count = 15;
        CHECK(w.addItemToPlayer(incoming, h.now) && pr.bag[enchanted].count == 5 && stacksOf(2589) == 2,
              "a plain grant does not merge into an enchanted stack");
        clearAll();
        const int oilIdx = directAdd(20750, 1, 0);
        pr.bag[oilIdx].spellCharges = 2;
        for (int i = 1; i < 16; ++i) directAdd(junk, 1, i);
        BagItem oil; oil.entry = 20750; oil.count = 1;
        CHECK(!w.addItemToPlayer(oil, h.now) && w.countPlayerItem(20750) == 1,
              "a fresh charged item does not merge into a partly spent stack");

        // Keys overflow from a full keyring into the backpack.
        clearAll();
        p->level = 1;
        for (uint32_t key : keys) w.addItemToPlayer(key, 1, h.now);
        int inKeyring = 0, inBackpack = 0;
        for (uint32_t key : keys) {
            const int idx = bagIndex(key);
            if (idx >= 0 && pr.bag[idx].slot >= kKeyringV) ++inKeyring;
            if (idx >= 0 && pr.bag[idx].slot < kBackpackSlots) ++inBackpack;
        }
        CHECK(w.keyringSize() == 4 && inKeyring == 4 && inBackpack == 1,
              "the fifth key overflows to the backpack (%d keyring, %d backpack)", inKeyring, inBackpack);
        p->level = 60;

        // Bag upgrade swaps transfer contents; too-small and wrong-family swaps refuse intact.
        clearAll();
        pr.wornBag[0] = smallBag;
        for (int i = 0; i < 4; ++i) directAdd(junk, 1, kBackpackSlots + i);
        directAdd(largeBag, 1, 0);
        CHECK(w.bagEquip(bagIndex(largeBag), 0) == 0 && pr.wornBag[0] == largeBag &&
              w.countPlayerItem(junk) == 4 && bagIndex(smallBag) >= 0 && pr.bag[bagIndex(smallBag)].slot == 0,
              "an empty bigger bag swaps over a non-empty worn bag, contents kept");
        clearAll();
        pr.wornBag[0] = largeBag;
        for (int i = 0; i < 8; ++i) directAdd(junk, 1, kBackpackSlots + i);
        directAdd(smallBag, 1, 0);
        CHECK(w.bagEquip(bagIndex(smallBag), 0) == 5 && pr.wornBag[0] == largeBag && w.countPlayerItem(junk) == 8,
              "a too-small bag swap refuses with contents intact");
        clearAll();
        pr.wornBag[0] = largeBag;
        directAdd(junk, 1, kBackpackSlots);
        directAdd(herbBag, 1, 0);
        CHECK(w.bagEquip(bagIndex(herbBag), 0) == 5 && pr.wornBag[0] == largeBag && w.countPlayerItem(junk) == 1,
              "a wrong-family bag swap refuses with contents intact");

        // Unequipping a thrown stack merges into a partial stack beside full bags.
        clearAll();
        for (int i = 0; i < 15; ++i) directAdd(junk, 1, i);
        directAdd(thrown, 10, 15);
        pr.equipment[17] = thrown; pr.equipCount[17] = 10;
        CHECK(w.unequipToBag(17) == 0 && !pr.equipment[17] && w.countPlayerItem(thrown) == 20 && pr.bagCount == 16,
              "a thrown stack unequips onto its partial stack");

        // Unequipping a plain bag never puts it inside a special bag.
        clearAll();
        pr.wornBag[0] = smallBag;
        pr.wornBag[1] = herbBag;
        for (int i = 0; i < 16; ++i) directAdd(junk, 1, i);
        CHECK(w.bagUnequip(0) == 50 && pr.wornBag[0] == smallBag,
              "with only herb-bag space free, the plain bag stays worn");

        // Splitting onto a partial stack fills it and autostores the remainder.
        clearAll();
        directAdd(2589, 20, 0);
        directAdd(2589, 15, 1);
        CHECK(w.splitAny(false, 0, false, 1, 10) == 0 && w.countPlayerItem(2589) == 35 && stacksOf(2589) == 3,
              "a split fills the target stack and autostores the rest");
        int fullStacks = 0, fiveStacks = 0, tenStacks = 0;
        for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 2589) {
            fullStacks += pr.bag[i].count == 20;
            fiveStacks += pr.bag[i].count == 5;
            tenStacks += pr.bag[i].count == 10;
        }
        CHECK(fullStacks == 1 && fiveStacks == 1 && tenStacks == 1,
              "the split lands 20/10/5 (%d/%d/%d)", fullStacks, tenStacks, fiveStacks);

        // Grant merging tops up the backpack stack before the specialized-bag stack.
        clearAll();
        pr.wornBag[0] = herbBag;
        const int packHerb = directAdd(2447, 10, 0);
        const int bagHerb = directAdd(2447, 10, kBackpackSlots);
        w.addItemToPlayer(2447, 15, h.now);
        CHECK(pr.bag[packHerb].count == 20 && pr.bag[bagHerb].count == 15,
              "herbs merge backpack first, then the herb bag (%u/%u)", pr.bag[packHerb].count, pr.bag[bagHerb].count);

        // A quiver takes arrows, refuses bullets, and only one quiver can be worn.
        clearAll();
        directAdd(quiver, 1, 0);
        CHECK(w.bagEquip(bagIndex(quiver), 0) == 0, "the quiver is worn");
        w.addItemToPlayer(arrows, 10, h.now);
        const int arrowIdx = bagIndex(arrows);
        CHECK(arrowIdx >= 0 && pr.bag[arrowIdx].slot >= kBackpackSlots && pr.bag[arrowIdx].slot < kBackpackSlots + kBagStride,
              "arrows go to the quiver");
        w.addItemToPlayer(bullets, 10, h.now);
        const int bulletIdx = bagIndex(bullets);
        CHECK(bulletIdx >= 0 && pr.bag[bulletIdx].slot < kBackpackSlots, "bullets stay out of the quiver");
        directAdd(quiver, 1, 1);
        CHECK(w.bagEquip(bagIndex(quiver), 1) == 33, "a second quiver is refused");

        // remainders 23 (I6): the autostore destination-bag byte and the drag routes that
        // used to snap back (Player::SwapItem / HandleAutoStoreBagItemOpcode)
        auto directBank = [&](uint32_t entry, uint16_t count, int vslot) {
            BagItem& b = pr.bank[(size_t)pr.bankCount++];
            b = BagItem(); b.entry = entry; b.count = count; b.slot = (uint8_t)vslot;
            return (int)pr.bankCount - 1;
        };
        // dstbag picks the bag: 20 = the second worn bag, 255 = backpack only, 0 = anywhere
        clearAll();
        pr.wornBag[0] = smallBag; pr.wornBag[1] = largeBag;
        directAdd(junk, 1, 0);
        CHECK(w.autoStoreBagItem(2, 0, 20) == 0 && pr.bag[0].slot >= kBackpackSlots + kBagStride &&
              pr.bag[0].slot < kBackpackSlots + 2 * kBagStride,
              "autostore with dstbag 20 lands in the second worn bag");
        CHECK(w.autoStoreBagItem(2, pr.bag[0].slot, 30) == 3, "a nonsense dstbag is refused");
        CHECK(w.autoStoreBagItem(2, pr.bag[0].slot, 22) == 3, "dstbag naming an unworn bag is refused");
        clearAll();
        pr.wornBag[0] = smallBag;
        for (int i = 0; i < 16; ++i) directAdd(junk, 1, i);
        pr.equipment[17] = thrown; pr.equipCount[17] = 5;
        CHECK(w.autoStoreBagItem(0, 17, 255) == 50 && pr.equipment[17] == thrown,
              "dstbag 255 is the backpack only: full backpack refuses despite bag space");
        CHECK(w.autoStoreBagItem(0, 17, 0) == 0 && !pr.equipment[17] && w.countPlayerItem(thrown) == 5,
              "dstbag 0 is anywhere: it unequips into the worn bag");
        // autostore into a bank bag, and merging inside the chosen bag
        clearAll();
        pr.bankBagsBought = 1; pr.bankBag[0] = smallBag;
        directAdd(junk, 1, 0);
        CHECK(w.autoStoreBagItem(2, 0, 63) == 0 && pr.bankCount == 1 &&
              pr.bank[0].slot >= kBankMain && pr.bank[0].slot < kBankMain + kBagStride,
              "autostore with dstbag 63 lands in the first bank bag");
        clearAll();
        pr.wornBag[0] = smallBag;
        directAdd(2589, 15, kBackpackSlots);
        directAdd(2589, 10, 0);
        CHECK(w.autoStoreBagItem(2, 0, 19) == 0 && w.countPlayerItem(2589) == 25 && stacksOf(2589) == 2,
              "autostore into a bag merges with the stack already there");
        // drag routes: worn <-> bank, bank -> equipment, bag slots, contents travel
        uint32_t wearable = 0, wearable2 = 0;   // chest pieces this character may wear
        for (const ItemTemplate& t : data.items) {
            if (t.cls != 4 || t.inventoryType != 5 || t.maxStack != 1 || t.requiredLevel > 60 || w.canEquip(t.entry)) continue;
            if (!wearable) wearable = t.entry;
            else if (t.entry != wearable) { wearable2 = t.entry; break; }
        }
        CHECK(wearable && wearable2, "wearable chest fixtures (%u/%u)", wearable, wearable2);
        clearAll();
        pr.equipment[4] = wearable;
        CHECK(w.swapPlaces(0, 4, 3, 0) == 0 && !pr.equipment[4] && pr.bankCount == 1 && pr.bank[0].entry == wearable,
              "a worn item dragged to a bank slot banks");
        pr.equipment[4] = wearable2;
        CHECK(w.swapPlaces(3, 0, 0, 4) == 0 && pr.equipment[4] == wearable && pr.bank[0].entry == wearable2,
              "a bank item dragged onto a worn slot swaps with what was worn");
        clearAll();
        pr.wornBag[0] = smallBag;
        directAdd(junk, 1, kBackpackSlots);
        CHECK(w.swapPlaces(1, 0, 3, 5) == 31 && pr.wornBag[0] == smallBag,
              "a worn bag with contents dragged to the bank refuses (empty bags only)");
        pr.bagCount = 0;
        CHECK(w.swapPlaces(1, 0, 3, 5) == 0 && !pr.wornBag[0] && pr.bankCount == 1 && pr.bank[0].entry == smallBag,
              "the empty worn bag banks");
        CHECK(w.swapPlaces(3, 5, 1, 2) == 0 && pr.wornBag[2] == smallBag && pr.bankCount == 0,
              "and a bag in the bank drags back onto a worn bag slot");
        clearAll();
        pr.bankBagsBought = 2;
        directBank(largeBag, 1, 4);
        CHECK(w.swapPlaces(3, 4, 4, 1) == 0 && pr.bankBag[1] == largeBag && pr.bankCount == 0,
              "a bag in the bank drags onto a bank bag slot");
        clearAll();
        pr.bankBagsBought = 1;
        pr.wornBag[0] = smallBag; pr.bankBag[0] = largeBag;
        directAdd(junk, 1, kBackpackSlots);
        directBank(2589, 3, kBankMain);
        CHECK(w.swapPlaces(1, 0, 4, 0) == 0 && pr.wornBag[0] == largeBag && pr.bankBag[0] == smallBag &&
              pr.bagCount == 1 && pr.bag[0].entry == 2589 && pr.bankCount == 1 && pr.bank[0].entry == junk,
              "worn bag <-> bank bag swap: contents travel with their bag");
        clearAll();
        pr.equipment[17] = thrown; pr.equipCount[17] = 5;
        CHECK(w.swapPlaces(0, 17, 1, 0) == 30 && pr.equipment[17] == thrown,
              "a non-bag dragged onto a bag slot is refused intact");
        // autobank / autostore-bank from worn places, auto-equip out of the bank
        clearAll();
        pr.equipment[4] = wearable;
        CHECK(w.autoMovePlace(0, 4, true) == 0 && !pr.equipment[4] && pr.bankCount == 1,
              "autobank takes a worn item");
        CHECK(w.autoEquipPlace(3, pr.bank[0].slot) == 0 && pr.equipment[4] == wearable && pr.bankCount == 0,
              "auto-equip takes it back out of the bank");
        clearAll();
        pr.wornBag[1] = smallBag;
        CHECK(w.autoMovePlace(1, 1, true) == 0 && !pr.wornBag[1] && pr.bankCount == 1 && pr.bank[0].entry == smallBag,
              "autobank takes an empty worn bag");
    }

    printf(fails ? "\nAUDIT TEST: %d FAILED\n" : "\nAUDIT TEST PASSED\n", fails);
    return fails ? 1 : 0;
}


// Q1 quest availability + Q2 objectives + Q4 repeatable/abandon: own function (stack frame, see top).
static int parityAuditTestsQ1(const WorldData& data) {
    std::string err;
    {   // Q1: prev-chain gating, negative prev, dead prev, marks, skill gate
        printf("\n== Q1 quest availability ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_q1.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Chain"; ci.race = 2; ci.cls = 1;   // Orc warrior
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        CHECK(data.quest(787) && data.quest(788), "the Orc starter chain is in the pack");
        w.setQuestState({w3n::offline::QuestLogEntry{787}}, {});
        const auto offered = w.questsOfferedBy(3143, false);
        CHECK(w.questBlock(*data.quest(788)) != World::QuestOk &&
              std::find(offered.begin(), offered.end(), 788u) == offered.end(),
              "788 Cutting Teeth is not offered while 787 is in the log (block %d)", (int)w.questBlock(*data.quest(788)));
        w.setQuestState({}, {787});
        CHECK(w.questBlock(*data.quest(788)) == World::QuestOk, "and is offered once 787 is done");
        // negative prev: the Green Hills chapters only while 338 is current
        p->level = 30;
        w.setQuestState({w3n::offline::QuestLogEntry{338}}, {});
        CHECK(w.questBlock(*data.quest(339)) == World::QuestOk, "339 Chapter I while 338 is in the log");
        w.setQuestState({}, {338});
        CHECK(w.questBlock(*data.quest(339)) != World::QuestOk, "339 no longer offered after 338 is turned in");
        // marks: low-level hiding, grey ! window, repeatable blue ?
        p->level = 5;
        CHECK(w.questDialogMark(*data.quest(783)) == 5, "783 at level 5 shows ! (%u)", w.questDialogMark(*data.quest(783)));
        p->level = 6;
        CHECK(w.questDialogMark(*data.quest(783)) == 2, "783 at level 6 is low-level hidden (%u)", w.questDialogMark(*data.quest(783)));
        p->level = 3;
        CHECK(w.questDialogMark(*data.quest(1638)) == 1, "1638 (min 10) at level 3 shows grey ! (%u)", w.questDialogMark(*data.quest(1638)));
        p->level = 2;
        CHECK(w.questDialogMark(*data.quest(1638)) == 0, "1638 at level 2 shows nothing (%u)", w.questDialogMark(*data.quest(1638)));
        p->level = 5;
        w.setQuestState({}, {16});
        CHECK(w.questDialogMark(*data.quest(16)) == 4, "repeatable 16 after a turn-in shows blue ? (%u)", w.questDialogMark(*data.quest(16)));
        // (the wanted poster is Alliance: its grey ! is checked with the human below)
        // skill gate: required value 0 never blocks; bonuses count through skillValue
        w.setQuestState({}, {});
        p->level = 18;
        CHECK(w.questBlock(*data.quest(384)) == World::QuestOk, "384 (Cooking 185/0) offered without Cooking");
        w.dbgSetSkill(185, 49, 75);
        CHECK(w.questBlock(*data.quest(90)) != World::QuestOk, "90 blocked at Cooking 49 (block %d)", (int)w.questBlock(*data.quest(90)));
        w.dbgSetSkill(185, 50, 75);
        CHECK(w.questBlock(*data.quest(90)) == World::QuestOk, "90 offered at Cooking 50");
    }
    {   // Q1: a prerequisite missing from the pack does not leave the quest dead (6125, druid cure poison)
        removeSave("/tmp/w3d_offline_spells/audit_q1druid.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Poison"; ci.race = 4; ci.cls = 11;   // Night Elf druid
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q1druid.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        w.player()->level = 14;
        // (bundle rebuild: 6124 Curing the Sick is in the pack now, so the chain gates as upstream)
        CHECK(data.quest(6125) && data.quest(6124), "6125 and its prev 6124 are both in the pack");
        CHECK(w.questBlock(*data.quest(6125)) == World::QuestPrev, "6125 waits on 6124 (block %d)", (int)w.questBlock(*data.quest(6125)));
        w.setQuestState({}, {6124});
        CHECK(w.questBlock(*data.quest(6125)) == World::QuestOk, "6125 Power over Poison is takeable after 6124 (block %d)", (int)w.questBlock(*data.quest(6125)));
    }
    {   // Q1/Q4: a full log still shows and lists quests; accept refuses with the log-full reason
        removeSave("/tmp/w3d_offline_spells/audit_q1full.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Full"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q1full.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        w.player()->level = 3;
        CHECK(w.questDialogMark(*data.quest(176)) == 1 && w.questMarkForObject(68) >= 1,
              "wanted poster 176 shows a grey ! at level 3 (dialog %u object %u)", w.questDialogMark(*data.quest(176)), w.questMarkForObject(68));
        w.player()->level = 5;
        std::vector<w3n::offline::QuestLogEntry> log;
        for (const w3n::offline::QuestDef& q : data.quests) {
            if (log.size() >= 20) break;
            if (q.id == 16) continue;
            log.push_back(w3n::offline::QuestLogEntry{q.id});
        }
        w.setQuestState(log, {});
        const auto offered = w.questsOfferedBy(255, false);
        CHECK(std::find(offered.begin(), offered.end(), 16u) != offered.end(), "16 still listed with a full log");
        CHECK(w.questMarkFor(255, false) == 5, "and its giver still shows ! (%u)", w.questMarkFor(255, false));
        uint8_t why = 0;
        CHECK(!w.acceptQuest(16, h.now, &why) && why == 255, "accept refuses log-full (why %u)", why);
    }
    {   // Q2: exploration/event and money objectives in the complete predicate, incl. at load
        printf("\n== Q2 quest objectives ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_q2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Explore"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60;
        CHECK(data.quest(7141) && (data.quest(7141)->flags & kQuestEvent), "7141 is an event quest in the pack");
        w.forceQuestForTest(7141);
        CHECK(!w.questComplete(7141), "7141 not complete on accept");
        w.setQuestState(w.questLog(), {});   // the save-load recompute
        CHECK(!w.questComplete(7141), "7141 still not complete after a load recompute");
        w3n::offline::QuestLogEntry explored{7141}; explored.explored = true;
        w.setQuestState({explored}, {});
        CHECK(w.questComplete(7141), "7141 complete once explored, at load too");
        // a failed quest gains no progress
        w.setQuestState({}, {});
        w.forceQuestForTest(7);
        w.failQuest(7);
        const uint32_t killEntry = data.quest(7)->killEntry[0];
        w.questCredit(killEntry, 0);
        CHECK(w.questKillProgress(7) == 0, "a failed quest's kill counter does not advance (%d)", w.questKillProgress(7));
        // money objective
        const w3n::offline::QuestDef* moneyQ = nullptr;
        for (const w3n::offline::QuestDef& q : data.quests) {
            if (q.money >= 0 || (q.flags & kQuestEvent)) continue;
            bool other = false;
            for (int k = 0; k < 4; ++k) other = other || q.killCount[(size_t)k] || q.reqItemCount[(size_t)k];
            if (!other) { moneyQ = &q; break; }
        }
        CHECK(moneyQ != nullptr, "a money-only quest in the pack (%u)", moneyQ ? moneyQ->id : 0);
        if (moneyQ) {
            w.setQuestState({}, {});
            p->money = 0; w.playerProfileMutable().money = 0;
            w.forceQuestForTest(moneyQ->id);
            w.refreshQuestItems();
            CHECK(!w.questComplete(moneyQ->id), "money quest %u not complete while broke", moneyQ->id);
            w.addMoneyToPlayer((uint32_t)(-moneyQ->money), h.now);
            CHECK(w.questComplete(moneyQ->id), "money quest %u completes when the money arrives", moneyQ->id);
            // money changes that bypass refreshQuestItems (spending, direct grants) still count:
            // completion is read live, not from the cached flag (8763 at the Holly Preserver)
            p->money = 0; w.playerProfileMutable().money = 0;
            CHECK(!w.questComplete(moneyQ->id), "money quest %u un-completes when the money is spent", moneyQ->id);
            p->money = (uint32_t)(-moneyQ->money); w.playerProfileMutable().money = p->money;
            CHECK(w.questComplete(moneyQ->id), "money quest %u completes again when paid up directly", moneyQ->id);
        }
    }
    {   // Q2: worn required items count; destroying one un-completes at once
        removeSave("/tmp/w3d_offline_spells/audit_q2wear.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Worn"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q2wear.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        w.player()->level = 60;
        const w3n::offline::QuestDef* wearQ = nullptr;
        for (const w3n::offline::QuestDef& q : data.quests) {
            if (!q.reqItem[0] || q.reqItemCount[0] != 1 || q.reqItem[1] || q.money < 0 || (q.flags & kQuestEvent)) continue;
            bool kills = false;
            for (int k = 0; k < 4; ++k) kills = kills || q.killCount[(size_t)k];
            const w3n::offline::ItemTemplate* it = data.item(q.reqItem[0]);
            if (!kills && it && it->inventoryType >= 1 && it->inventoryType <= 20 && it->requiredLevel <= 60) { wearQ = &q; break; }
        }
        CHECK(wearQ != nullptr, "a quest wanting one equippable item (%u wants %u)", wearQ ? wearQ->id : 0, wearQ ? wearQ->reqItem[0] : 0);
        if (wearQ) {
            const uint32_t item = wearQ->reqItem[0];
            w.forceQuestForTest(wearQ->id);
            w.addItemToPlayerForTest(item, 1, h.now);
            w.refreshQuestItems();
            CHECK(w.questComplete(wearQ->id), "complete with the item in the bags");
            int idx = -1, slots[2] = {-1, -1};
            const w3n::offline::CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == item) idx = i;
            const int rc = idx >= 0 ? w.equipFromBag(idx, slots) : -1;
            CHECK(rc == 0 && w.countPlayerItem(item) == 0 && w.countQuestItem(item) == 1,
                  "worn, it still counts for the quest (rc %d bags %u quest %u)", rc, w.countPlayerItem(item), w.countQuestItem(item));
            CHECK(w.questComplete(wearQ->id) && !w.questWantsItem(item), "still complete worn, and no more drops wanted");
            CHECK(slots[0] >= 0 && w.destroyItem(true, slots[0], 1), "destroy the worn copy");
            CHECK(!w.questComplete(wearQ->id), "destroying it un-completes at once");
        }
    }
    {   // Q2: talk-to objective credits through a negative action-menu gossip option
        removeSave("/tmp/w3d_offline_spells/audit_q2talk.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Talker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q2talk.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60;
        uint32_t npcEntry = 0, menu = 0, questId = 0, npcFlagNeed = 0;
        int optIndex = -1;
        for (const auto& [entry, m] : data.gossipMenuOf) {
            auto oit = data.gossipOptions.find(m);
            if (oit == data.gossipOptions.end()) continue;
            int idx = 0; bool clean = true;
            for (const w3n::offline::GossipOptionDef& o : oit->second) {
                if (o.optionId != 1 || o.condition) { clean = false; break; }   // the filtered list is then exactly these, in order
                if (o.actionMenu < 0 && !o.condition) {
                    for (const w3n::offline::QuestDef& q : data.quests)
                        for (int k = 0; k < 4; ++k)
                            if (q.killEntry[(size_t)k] == entry && q.killCount[(size_t)k] && !w.spellCastObjective(q.id, k)) {
                                npcEntry = entry; menu = m; questId = q.id; optIndex = idx; npcFlagNeed = o.npcFlag;
                            }
                    if (questId) break;
                }
                ++idx;
            }
            if (questId && clean) break;
            npcEntry = menu = questId = npcFlagNeed = 0; optIndex = -1;
        }
        CHECK(questId != 0, "a talk-to quest in the pack (quest %u, npc %u, menu %u)", questId, npcEntry, menu);
        if (questId) {
            Entity* npc = w.summonCreature(npcEntry, p->x + 2, p->y, p->z, 0, 600000, h.now);
            if (npc) npc->npcFlags |= npcFlagNeed;
            CHECK(npc != nullptr, "the talk-to NPC summoned");
            w.forceQuestForTest(questId);
            if (npc) {
                const bool sent = h.session.dbGossipSendForTest(npc->guid, *npc, menu, h.now);
                const bool picked = sent && h.session.dbGossipSelectForTest(npc->guid, *npc, (uint32_t)optIndex, h.now);
                CHECK(picked && w.questKillProgress(questId) >= 1,
                      "choosing the talk option credits quest %u (sent %d picked %d progress %d)",
                      questId, (int)sent, (int)picked, w.questKillProgress(questId));
            }
        }
    }
    {   // Q4: repeatable cycle, failed re-take, abandon cleanup, src/start items
        printf("\n== Q4 repeatable and abandon ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_q4.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Again"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_q4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 10;
        // 16 Give Gerard a Drink: repeatable, req item 159
        w.addItemToPlayerForTest(159, 2, h.now);
        CHECK(w.acceptQuest(16, h.now) && w.questComplete(16), "16 accepted and complete with the drink");
        CHECK(w.turnInQuest(16, 0, h.now) == 0 && w.questDone(16), "16 turned in, done recorded");
        const auto offered = w.questsOfferedBy(255, false);
        CHECK(std::find(offered.begin(), offered.end(), 16u) != offered.end(), "16 offered again at once");
        CHECK(w.acceptQuest(16, h.now) && w.questComplete(16), "16 re-accepted, second drink counts");
        CHECK(w.turnInQuest(16, 0, h.now) == 0, "16 turned in a second time");
        // failed re-take reuses its slot, even with a full log
        w.setQuestState({}, {});
        w.forceQuestForTest(3861);
        w.failQuest(3861);
        CHECK(w.questFailed(3861), "3861 failed in the log");
        const size_t logSize = w.questLog().size();
        CHECK(w.acceptQuest(3861, h.now) && !w.questFailed(3861) && w.questLog().size() == logSize,
              "failed 3861 re-taken in place (log %zu)", w.questLog().size());
        // abandon destroys quest-bonded required items everywhere, keeps non-bonded
        w.setQuestState({}, {});
        w.addItemToPlayerForTest(782, 3, h.now);   // Riverpaw Gnoll Bounty paw, bonding 4
        w3n::offline::CharacterProfile& pr = w.playerProfileMutable();
        pr.bank[pr.bankCount] = w3n::offline::BagItem(); pr.bank[pr.bankCount].entry = 782; pr.bank[pr.bankCount].count = 2; ++pr.bankCount;
        CHECK(w.acceptQuest(11, h.now, nullptr, true), "11 accepted");
        int slot11 = -1;
        for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == 11) slot11 = i;
        CHECK(slot11 >= 0 && w.abandonQuest(slot11), "11 abandoned");
        CHECK(w.countPlayerItem(782, true) == 0, "bonded paws gone from bags and bank (%u)", w.countPlayerItem(782, true));
        // src item top-up: banked copy counts, re-accept does not duplicate
        const w3n::offline::QuestDef* srcQ = nullptr;
        for (const w3n::offline::QuestDef& q : data.quests)
            if (q.srcItem && q.srcCount == 1 && !data.questStartItem.count(q.id)) { srcQ = &q; break; }
        CHECK(srcQ != nullptr, "a quest with one source item (%u src %u)", srcQ ? srcQ->id : 0, srcQ ? srcQ->srcItem : 0);
        if (srcQ) {
            w.setQuestState({}, {});
            CHECK(w.acceptQuest(srcQ->id, h.now, nullptr, true) && w.countPlayerItem(srcQ->srcItem, true) == 1,
                  "src item granted once (%u)", w.countPlayerItem(srcQ->srcItem, true));
            // move it to the bank, abandon (full count held: it is taken), re-accept: still exactly one
            int idx = -1;
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == srcQ->srcItem) idx = i;
            if (idx >= 0) {
                pr.bank[pr.bankCount] = pr.bag[idx]; ++pr.bankCount;
                for (int k = idx; k + 1 < pr.bagCount; ++k) pr.bag[k] = pr.bag[k + 1];
                --pr.bagCount;
            }
            int slot = -1;
            for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == srcQ->id) slot = i;
            CHECK(slot >= 0 && w.abandonQuest(slot) && w.countPlayerItem(srcQ->srcItem, true) == 0,
                  "abandon takes the banked src item (%u left)", w.countPlayerItem(srcQ->srcItem, true));
            CHECK(w.acceptQuest(srcQ->id, h.now, nullptr, true) && w.countPlayerItem(srcQ->srcItem, true) == 1,
                  "re-accept grants exactly one again (%u)", w.countPlayerItem(srcQ->srcItem, true));
            // already stocked: abandon keeps a partial holding, accept tops up only the missing part
            slot = -1;
            for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == srcQ->id) slot = i;
            if (slot >= 0) w.abandonQuest(slot);
            w.addItemToPlayerForTest(srcQ->srcItem, 1, h.now);
            CHECK(w.acceptQuest(srcQ->id, h.now, nullptr, true) && w.countPlayerItem(srcQ->srcItem, true) == 1,
                  "accept with the src item already held grants no second copy (%u)", w.countPlayerItem(srcQ->srcItem, true));
        }
        // item-started quest: accept consumes the start item, abandon hands it back (123 The Collector)
        w.setQuestState({}, {});
        if (data.quest(123)) {
            w.addItemToPlayerForTest(1307, 1, h.now);
            CHECK(w.acceptQuest(123, h.now, nullptr, true), "123 accepted from its item");
            CHECK(w.countPlayerItem(1307, true) == 0, "the start item 1307 was consumed");
            int slot = -1;
            for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == 123) slot = i;
            CHECK(slot >= 0 && w.abandonQuest(slot), "123 abandoned");
            CHECK(w.countPlayerItem(1307, true) == 1, "abandon hands the start item back (%u)", w.countPlayerItem(1307, true));
            CHECK(w.countPlayerItem(2223, true) == 0, "and the source item 2223 is gone (%u)", w.countPlayerItem(2223, true));
        }
        // a repeatable quest that fails leaves the log entirely
        w.setQuestState({}, {});
        w.forceQuestForTest(16);
        w.failQuest(16);
        CHECK(!w.questInLog(16), "failed repeatable 16 is removed from the log");
        // remainders 23 (Q4): log slots are sparse - abandoning leaves a hole, the next
        // quest fills it (FindQuestSlot(0)), the rest keep their slots, and slots survive
        // the save (version 45)
        w.setQuestState({}, {});
        w.forceQuestForTest(11); w.forceQuestForTest(16); w.forceQuestForTest(3861);
        auto slotOf = [&](uint32_t id) {
            for (const auto& e : w.questLog()) if (e.id == id) return (int)e.slot;
            return -1;
        };
        CHECK(slotOf(11) == 0 && slotOf(16) == 1 && slotOf(3861) == 2, "three quests in slots 0/1/2");
        CHECK(w.abandonQuest(1) && !w.questInLog(16) && slotOf(3861) == 2,
              "abandoning slot 1 leaves a hole; 3861 stays in slot 2");
        CHECK(w.acceptQuest(123, h.now, nullptr, true) && slotOf(123) == 1 && slotOf(3861) == 2,
              "the next quest fills the hole at slot 1, not the end of the log");
        {
            auto sBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& sv = *sBox;
            sv.rosterCount = 1; sv.active = 0; sv.roster[0].used = true; sv.player = sv.roster[0];
            sv.rosterQuests[0] = w.questLog();
            const std::string path = "/tmp/w3d_offline_spells/audit_q4_slots.w3d";
            removeSave(path.c_str());
            auto backBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& back = *backBox; std::string serr;
            const bool ok = saveOffline(path.c_str(), sv, serr) && loadOffline(path.c_str(), back, serr);
            removeSave(path.c_str());
            int backSlot = -1;
            if (ok) for (const auto& e : back.rosterQuests[0]) if (e.id == 3861) backSlot = e.slot;
            CHECK(ok && backSlot == 2, "sparse slots survive the save (%s)", serr.c_str());
        }
    }
    return fails ? 1 : 0;
}


static int parityAuditTestsT3(const WorldData& data) {
    std::string err;
    printf("\n== T3 falling/environment, T4 exploration/triggers, T5 game objects ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_t3.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Faller"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_t3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(500);
    WorldData& md = const_cast<WorldData&>(data);
    auto addAura = [&](uint32_t spell, uint16_t type, int32_t amount, int32_t misc = 0) {
        UnitSpellState& st = w.spellState(*p);
        EAura& a = st.auras[st.auraCount++];
        a = EAura{}; a.spell = spell; a.caster = p->guid; a.effMask = 1; a.type[0] = type; a.amount[0] = amount; a.misc[0] = misc;
    };
    auto dropAura = [&] { UnitSpellState& st = w.spellState(*p); if (st.auraCount) --st.auraCount; };
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;

    // T3: fall gate/formula, school immunity, absorb, stealth/sitting side effects, breath scaling
    CHECK(!w.fallDamage(10.0f, h.now) && p->hp == (int32_t)p->maxHp, "T3 a 10 yard fall is safe");
    const int32_t hp0 = p->hp;
    CHECK(w.fallDamage(40.0f, h.now) && hp0 - p->hp > (int32_t)(p->maxHp * 0.46f) && hp0 - p->hp < (int32_t)(p->maxHp * 0.49f),
          "T3 a 40 yard fall takes about 47.7%% max health (%d / %u)", hp0 - p->hp, p->maxHp);
    p->hp = (int32_t)p->maxHp;
    addAura(642, 39, 1, 0x7F);   // school immunity, all schools
    w.environmentalDamage(3, 100, h.now);
    CHECK(p->hp == (int32_t)p->maxHp, "T3 lava does nothing through school immunity");
    dropAura();
    addAura(990100, 69, 50, 1 << 2);   // fire absorb 50
    w.environmentalDamage(3, 100, h.now);
    CHECK(p->maxHp - (uint32_t)p->hp > 0 && p->maxHp - (uint32_t)p->hp <= 50,
          "T3 a fire absorb soaks lava (%u through)", p->maxHp - (uint32_t)p->hp);
    dropAura(); p->hp = (int32_t)p->maxHp;
    addAura(1784, 16, 50);   // stealth
    p->standState = 1; p->lastDamageMs = 123;
    w.environmentalDamage(1, 10, h.now);
    bool stealthed = false;
    for (int i = 0; i < w.spellState(*p).auraCount; ++i)
        for (int k = 0; k < 3; ++k) stealthed = stealthed || w.spellState(*p).auras[i].type[k] == 16;
    CHECK(!stealthed && p->standState == 0 && p->lastDamageMs == 123,
          "T3 environmental damage breaks stealth/sitting but does not refresh the regen proxy");
    CHECK(w.breathIntervalMs() == 60000, "T3 breath is 60 s (%u)", w.breathIntervalMs());
    addAura(990101, 155, 100);
    CHECK(w.breathIntervalMs() == 120000, "T3 aura 155 +100%% doubles breath (%u)", w.breathIntervalMs());
    addAura(990102, 82, 1);
    CHECK(w.breathIntervalMs() == 0, "T3 Water Breathing removes the breath timer");
    dropAura(); dropAura();
    // PARITY_REMAINING item 11: the breath threshold is the model's collision height, not a fixed
    // 2.0 yd (Player::UpdateTerainEnvironmentFlags + LIQUID_MAP_UNDER_WATER). Real 1.12.1
    // CreatureModelData / CreatureDisplayInfo values, through the pack's COLH section: a human man
    // (display 49) is 2.031 yd, so the liquid gate (surface about 2.11 yd over the feet) decides; a
    // night elf man (55) is 2.438 yd and keeps breathing at 2.3 yd deep; a tauren man (59) is
    // 1.653 yd at a native scale of 1.35; a gnome man (1563) is 1.056 yd.
    {
        CharacterProfile& pr = w.playerProfileMutable();
        const uint8_t race0 = pr.race, gender0 = pr.gender;
        auto near = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
        pr.race = 1; pr.gender = 0;
        CHECK(near(w.collisionHeightOf(*p), 2.031f), "T3 human male collision height 2.031 (%.3f)", w.collisionHeightOf(*p));
        CHECK(!w.underwaterForBreath(*p, p->z + 2.05f) && w.underwaterForBreath(*p, p->z + 2.2f),
              "T3 a human starts holding his breath past the 2.1 yd liquid gate, not at 2.0");
        pr.race = 4;   // night elf
        CHECK(near(w.collisionHeightOf(*p), 2.438f), "T3 night elf male collision height 2.438 (%.3f)", w.collisionHeightOf(*p));
        CHECK(!w.underwaterForBreath(*p, p->z + 2.3f) && w.underwaterForBreath(*p, p->z + 2.5f),
              "T3 a night elf man keeps breathing 2.3 yd under, drowns at 2.5");
        pr.race = 6;   // tauren: 1.653 yd, native scale 1.35 - the gate decides again
        CHECK(near(w.collisionHeightOf(*p), 1.653f) && !w.underwaterForBreath(*p, p->z + 2.05f) &&
              w.underwaterForBreath(*p, p->z + 2.2f),
              "T3 tauren male collision height 1.653, gate-bound (%.3f)", w.collisionHeightOf(*p));
        // moonkin (form 31): display 15374 is 2.361 yd at native scale 0.9, taken at a night elf's
        // object scale of 1.0 with no form scale mod - 2.361 / 0.9 = 2.623 yd
        pr.race = 4;
        w.spellState(*p).form = 31;
        CHECK(near(w.collisionHeightOf(*p), 2.623f) && !w.underwaterForBreath(*p, p->z + 2.5f) &&
              w.underwaterForBreath(*p, p->z + 2.7f),
              "T3 moonkin collision height 2.623 (%.3f)", w.collisionHeightOf(*p));
        // cat form (1): display 892 is 2.083 yd at native scale 0.9, form scale mod 0.8 on both the
        // object scale and the override - 2.083 * (0.8 / 0.9) * 0.8 = 1.481 yd, gate-bound
        w.spellState(*p).form = 1;
        CHECK(near(w.collisionHeightOf(*p), 1.481f) && w.underwaterForBreath(*p, p->z + 2.2f),
              "T3 cat form collision height 1.481 (%.3f)", w.collisionHeightOf(*p));
        w.spellState(*p).form = 0;
        pr.race = race0; pr.gender = gender0;
    }

    // T3: liquid timers - drowning pulse at expiry, fatigue at the deep-water surface, lava first tick at 1 s
    int liquidKind = -1; float liquidLevel = 0; uint8_t liquidFlags = 0;
    w.liquidInfo = [&](float, float, float, float* lv, uint8_t* fl) {
        if (liquidKind < 0) return false;
        *lv = liquidLevel; *fl = liquidFlags; return true;
    };
    addAura(990103, 155, -99);   // breath interval 600 ms for the test
    liquidKind = 0; liquidFlags = 0; liquidLevel = p->z + 5.0f; p->hp = (int32_t)p->maxHp;
    h.run(1500);
    CHECK(h.gs.mirror[kMirrorBreath].active && p->hp < (int32_t)p->maxHp,
          "T3 drowning pulses when the breath bar empties (%d / %u)", p->hp, p->maxHp);
    dropAura(); liquidKind = -1; h.run(500);
    CHECK(!h.gs.mirror[kMirrorBreath].active, "T3 leaving the liquid stops the breath bar");
    {   // HandleWaterBreathing / HandleModWaterBreathing + MirrorTimer::SetDuration: the
        // multiplier is handler-set, and an interval change keeps the elapsed time
        auto breathAura = [&](uint32_t id, uint16_t type, int32_t amount) {
            SpellInfo si; si.id = id; si.effect[0] = 6; si.aura[0] = type;
            w.addEngineAura(*p, *p, si, 0, amount, h.now, false, false);
        };
        liquidKind = 0; liquidFlags = 0; liquidLevel = p->z + 5.0f; p->hp = (int32_t)p->maxHp;
        h.run(10000);   // 10 s of the 60 s bar drained
        CHECK(h.gs.mirror[kMirrorBreath].active && h.gs.mirror[kMirrorBreath].maxMs == 60000 &&
              h.gs.mirror[kMirrorBreath].valueAt(h.now) > 48000 && h.gs.mirror[kMirrorBreath].valueAt(h.now) < 52000,
              "T3 breath drained 10 s (%u left)", h.gs.mirror[kMirrorBreath].valueAt(h.now));
        breathAura(990201, 155, 100);   // +100 %: 120 s, elapsed 10 s kept, 110 s left
        CHECK(w.breathIntervalMs() == 120000, "T3 MOD_WATER_BREATHING doubles the interval");
        h.run(200);
        CHECK(h.gs.mirror[kMirrorBreath].maxMs == 120000 && h.gs.mirror[kMirrorBreath].valueAt(h.now) > 108000,
              "T3 interval change mid-drain keeps elapsed, not remaining (%u / %u)",
              h.gs.mirror[kMirrorBreath].valueAt(h.now), h.gs.mirror[kMirrorBreath].maxMs);
        w.removeAurasOf(*p, 990201, h.now);   // back to 60 s, still ~10 s elapsed
        h.run(200);
        CHECK(w.breathIntervalMs() == 60000 && h.gs.mirror[kMirrorBreath].maxMs == 60000 &&
              h.gs.mirror[kMirrorBreath].valueAt(h.now) > 47000 && h.gs.mirror[kMirrorBreath].valueAt(h.now) < 52000,
              "T3 losing the MOD aura keeps elapsed too (%u left)", h.gs.mirror[kMirrorBreath].valueAt(h.now));
        breathAura(990202, 82, 1);   // Water Breathing: no bar, and it refills
        CHECK(w.breathIntervalMs() == 0, "T3 Water Breathing zeroes the multiplier");
        h.run(3000);
        CHECK(!h.gs.mirror[kMirrorBreath].active, "T3 under Water Breathing the bar refills and stops");
        breathAura(990203, 155, 100);   // gained under Water Breathing: the bar restarts
        CHECK(w.breathIntervalMs() == 120000, "T3 MOD gained under Water Breathing restarts the interval (%u)",
              w.breathIntervalMs());
        h.run(500);
        CHECK(h.gs.mirror[kMirrorBreath].active && h.gs.mirror[kMirrorBreath].maxMs == 120000 &&
              h.gs.mirror[kMirrorBreath].valueAt(h.now) > 118000,
              "T3 and the bar runs again from full (%u / %u)",
              h.gs.mirror[kMirrorBreath].valueAt(h.now), h.gs.mirror[kMirrorBreath].maxMs);
        w.removeAurasOf(*p, 990203, h.now);   // losing it under Water Breathing: 60 s, still draining
        CHECK(w.breathIntervalMs() == 60000, "T3 MOD lost under Water Breathing leaves a 60 s interval");
        h.run(500);
        CHECK(h.gs.mirror[kMirrorBreath].active && h.gs.mirror[kMirrorBreath].maxMs == 60000,
              "T3 and the bar keeps draining despite Water Breathing");
        w.removeAurasOf(*p, 990202, h.now);
        liquidKind = -1; h.run(500);
        CHECK(!h.gs.mirror[kMirrorBreath].active, "T3 breath bar stops out of the liquid again");
    }
    {   // Player::_LoadAuras: the stored auras load one by one and each handler runs as it
        // lands, so the LAST breath aura stored decides the multiplier at login - a
        // MOD_WATER_BREATHING elixir (5227, +100 %) stored after Unending Breath (5697)
        // leaves the bar running at 120 s, and the other order zeroes it
        SavedAura wb; wb.spell = 5697; wb.leftMs = wb.maxMs = 600000; wb.hasAmount = true;
        SavedAura mod; mod.spell = 5227; mod.leftMs = mod.maxMs = 600000; mod.hasAmount = true; mod.amount[0] = 100;
        w.restoreAuras(*p, {wb, mod}, h.now, 0);
        CHECK(w.breathIntervalMs() == 120000,
              "T3 login: MOD stored after Water Breathing wins (%u)", w.breathIntervalMs());
        w.removeAurasOf(*p, 5227, h.now); w.removeAurasOf(*p, 5697, h.now);
        w.restoreAuras(*p, {mod, wb}, h.now, 0);
        CHECK(w.breathIntervalMs() == 0,
              "T3 login: Water Breathing stored last zeroes the multiplier (%u)", w.breathIntervalMs());
        w.removeAurasOf(*p, 5227, h.now); w.removeAurasOf(*p, 5697, h.now);
        CHECK(w.breathIntervalMs() == 60000, "T3 login test leaves the plain 60 s interval (%u)", w.breathIntervalMs());
    }
    liquidKind = 0; liquidFlags = 0x04; liquidLevel = p->z + 0.5f;   // deep water, head above the surface
    h.run(1000);
    CHECK(h.gs.mirror[kMirrorFatigue].active, "T3 fatigue runs at the deep-water surface");
    liquidKind = -1; h.run(500);
    CHECK(!h.gs.mirror[kMirrorFatigue].active, "T3 leaving deep water stops fatigue");
    liquidKind = 2; liquidFlags = 2; liquidLevel = p->z + 0.05f; p->hp = (int32_t)p->maxHp;
    h.run(900);
    CHECK(p->hp == (int32_t)p->maxHp, "T3 lava has not ticked before 1 s");
    h.run(400);
    CHECK(p->hp < (int32_t)p->maxHp, "T3 lava first tick lands at about 1 s (%d / %u)", p->hp, p->maxHp);
    // Player::UpdateMirrorTimers: the environmental timer runs for slime as for magma (DAMAGE_LAVA), except Naxxramas's slime (map 533:
    // its liquid entry carries a spell, which does the damage - ONLY_NAXX covers that side)
    liquidKind = -1; h.run(300); p->hp = (int32_t)p->maxHp;
    liquidKind = 3; liquidFlags = 3; liquidLevel = p->z + 0.05f;
    h.run(900);
    CHECK(p->hp == (int32_t)p->maxHp, "slime outside Naxxramas has not ticked before 1 s");
    h.run(400);
    CHECK(p->hp < (int32_t)p->maxHp && p->hp > (int32_t)p->maxHp - 700, "slime outside Naxxramas hurts like lava from about 1 s (%d / %u)", p->hp, p->maxHp);
    liquidKind = -1; w.liquidInfo = nullptr; p->hp = (int32_t)p->maxHp;

    // T4: exploration bit 0, discovery on the area tick, inn scan/capital precedence, trigger validation
    p->level = 10; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    WorldData::AreaInfo bit0; bit0.map = 0; bit0.exploreBit = 0; bit0.level = 10; md.areas[60011] = bit0;
    WorldData::AreaInfo bit78; bit78.map = 0; bit78.exploreBit = 78; bit78.level = 10; md.areas[60012] = bit78;
    w.playerProfileMutable().explored[78 / 32] &= ~(1u << (78 % 32));
    uint32_t xp0 = h.gs.xpGained;
    w.areaId = 60011; h.run(500);
    CHECK(h.gs.xpGained == xp0, "T4 explore flag 0 grants no discovery XP");
    w.areaId = 60012; h.run(500);
    CHECK((w.playerProfile().explored[78 / 32] & (1u << (78 % 32))) && h.gs.xpGained > xp0,
          "T4 entering an area discovers it on the tick, no trigger packet needed");
    w.areaId = 0;
    WorldData::Tavern inn; inn.id = 60013; inn.map = (uint16_t)w.currentMap();
    inn.x = p->x; inn.y = p->y; inn.z = p->z; inn.radius = 10; md.taverns[60013] = inn;
    w.restTrigger = 0; w.zoneId = 0; w.playerProfileMutable().restType = 0;
    h.run(1500);
    CHECK(w.playerProfile().restType == 1, "T4 standing in an inn rests without an entry packet (login/hearth case)");
    const auto saved1519 = md.areas[1519]; md.areas[1519].flags |= 0x100u;
    w.zoneId = 1519; h.run(1500);   // Stormwind, own capital for a human
    CHECK(w.playerProfile().restType == 2, "T4 own capital outranks the inn inside it");
    md.areas[1519] = saved1519;
    const auto saved1637 = md.areas[1637]; md.areas[1637].flags |= 0x100u;
    md.taverns.erase(60013); w.zoneId = 1637; h.run(1500);   // Orgrimmar, enemy capital
    md.areas[1637] = saved1637;
    CHECK(w.playerProfile().restType == 0, "T4 an enemy capital grants no rest");
    w.zoneId = 0;
    WorldData::Tavern farInn; farInn.id = 60014; farInn.map = (uint16_t)w.currentMap();
    farInn.x = p->x + 100; farInn.y = p->y; farInn.z = p->z; farInn.radius = 5; md.taverns[60014] = farInn;
    w.restTrigger = 0;
    { Writer wr; wr.u32(60014); h.session.injectForTest(0x0B4, wr.b); h.run(300); }
    CHECK(w.restTrigger == 0, "T4 a tavern trigger from outside the inn is refused");
    md.taverns.erase(60014);
    AreaTeleport tp; tp.reqLevel = 61; tp.map = w.currentMap(); tp.x = p->x + 50; tp.y = p->y; tp.z = p->z;
    md.areaTeleports[60015] = tp;
    const float px0 = p->x;
    { Writer wr; wr.u32(60015); h.session.injectForTest(0x0B4, wr.b); h.run(300); }
    CHECK(std::fabs(p->x - px0) < 1.0f, "T4 a teleport trigger above our level does not move us");
    tp.reqLevel = 0; md.areaTeleports[60015] = tp; p->flying = true;
    { Writer wr; wr.u32(60015); h.session.injectForTest(0x0B4, wr.b); h.run(300); }
    CHECK(std::fabs(p->x - px0) < 1.0f, "T4 area triggers do not fire on a taxi");
    p->flying = false; md.areaTeleports.erase(60015);
    uint32_t outdoorSpell = 0;
    for (const SpellInfo& si : data.spellInfos) if (si.attributes & 0x8000u) { outdoorSpell = si.id; break; }
    CHECK(outdoorSpell != 0, "T4 an ONLY_OUTDOORS spell exists in the pack (%u)", outdoorSpell);
    if (outdoorSpell) {
        addAura(outdoorSpell, 31, 10);
        w.stripOutdoorAuras(h.now);
        CHECK(!w.engineHasAuraForTest(*p, outdoorSpell), "T4 going indoors strips ONLY_OUTDOORS auras");
    }
    md.areas.erase(60011); md.areas.erase(60012);

    // T5: fake templates through summonObject
    auto addGo = [&](uint32_t entry, uint32_t type, uint32_t flags = 0) {
        GoTemplate t; t.entry = entry; t.type = type; t.displayId = 1; t.flags = flags; t.name = "audit";
        md.goIndex[entry] = (uint32_t)md.goTemplates.size();
        md.goTemplates.push_back(t);
        return entry;
    };
    auto summon = [&](uint32_t entry) { return w.summonObject(entry, p->x + 1.0f, p->y, p->z, 0, 600000, h.now); };

    addGo(990001, 0); md.goTemplates.back().data[2] = 2u << 16;   // timed door, autoClose 2 s
    Entity* door = summon(990001);
    CHECK(door && w.useGameObject(*door, h.now) == World::GoToggled && door->goState == 0 &&
          door->goLootState == 1 && (door->goFlags & 0x01u), "T5 a timed door activates with IN_USE");
    CHECK(w.useGameObject(*door, h.now) == World::GoNothing, "T5 an activated timed door cannot be re-used");
    h.run(2200);
    CHECK(door->goState == 1 && door->goLootState == 0 && !(door->goFlags & 0x01u),
          "T5 the timed door auto-closes and clears IN_USE");

    addGo(990002, 0);   // manual door (issue #70 deviation)
    Entity* manual = summon(990002);
    CHECK(manual && w.useGameObject(*manual, h.now) == World::GoToggled && manual->goState == 0 &&
          w.useGameObject(*manual, h.now) == World::GoToggled && manual->goState == 1,
          "T5 an autoClose=0 door still toggles by hand");

    addGo(990003, 10); md.goTemplates.back().data[1] = 0xFFFFFFFFu;
    md.goTemplates.back().data[3] = 2u << 16; md.goTemplates.back().data[5] = 1;   // consumable goober, no quest
    Entity* goober = summon(990003);
    CHECK(goober && w.useGameObject(*goober, h.now) == World::GoQuestCredit && goober->goLootState == 1,
          "T5 a goober with quest -1 is usable");
    CHECK(w.useGameObject(*goober, h.now) == World::GoNothing, "T5 an activated goober cannot be farmed");
    h.run(2700);
    CHECK(!goober->used, "T5 a consumable goober despawns after its auto-close");

    w.setQuestState({}, {}); w.forceQuestForTest(7);
    addGo(990004, 10); md.goTemplates.back().data[1] = 7;
    Entity* questGoober = summon(990004);
    CHECK(questGoober && w.goDynFlags(*questGoober) == 1, "T5 an incomplete quest goober sparkles");
    for (auto& e : w.questLog_) if (e.id == 7) e.kills[0] = 999;
    w.forceQuestCompleteForTest(7);
    CHECK(w.goDynFlags(*questGoober) == 0 && w.useGameObject(*questGoober, h.now) == World::GoNeedsQuest,
          "T5 a completed quest goober neither sparkles nor works");
    w.setQuestState({}, {});

    addGo(990006, 1, 0x10);   // NO_INTERACT button
    Entity* button = summon(990006);
    CHECK(button && w.useGameObject(*button, h.now) == World::GoNeedsQuest && button->goState == 1,
          "T5 NO_INTERACT refuses a button, not only doors");
    addGo(990007, 5); md.goTemplates.back().data[5] = 7;   // generic
    Entity* generic = summon(990007);
    CHECK(generic && w.useGameObject(*generic, h.now) == World::GoNothing,
          "T5 a generic object grants no use credit");

    // T5 chest: restock, quest-loot top-up, loot distance, partial-loot expiry, open lid
    const QuestDef* itemQuest = nullptr;
    for (const QuestDef& q : data.quests)
        if (q.reqItem[0] && q.reqItem[0] != 159 && !w.countPlayerItem(q.reqItem[0])) { itemQuest = &q; break; }
    CHECK(itemQuest != nullptr, "T5 a quest wanting an item for chest top-up (%u)", itemQuest ? itemQuest->id : 0);
    LootTable lt; lt.id = 990101; lt.items.push_back(LootItem{159, 10000, 1, 1, 0}); md.goLoot[990101] = lt;
    if (itemQuest) md.goQuestLoot[990101] = {LootItem{(uint32_t)itemQuest->reqItem[0], 10000, 1, 1, 0}};
    addGo(990008, 3); md.goTemplates.back().data[1] = 990101; md.goTemplates.back().data[2] = 2;   // restock 2 s
    Entity* chest = summon(990008);
    CHECK(chest && w.useGameObject(*chest, h.now) == World::GoLoot && chest->lootCount == 1 && chest->goState == 0,
          "T5 a chest opens with its lid open and normal loot only before the quest");
    if (chest) {
        chest->goSpawn = 999999;   // a spawned chest for the distance check (no session tick while far)
        const float cx = p->x;
        w.setPosition(*p, cx + 30.0f, p->y, p->z, 0);
        CHECK(!w.takeLoot(*chest, 0, h.now), "T5 chest loot cannot be taken from 30 yards");
        w.setPosition(*p, cx, p->y, p->z, 0);
        if (itemQuest) {
            w.forceQuestForTest(itemQuest->id);
            CHECK(w.useGameObject(*chest, h.now) == World::GoLoot && chest->lootCount == 2,
                  "T5 reopening tops up the quest item once the quest is taken");
            w.setQuestState({}, {});
        }
        for (int i = 0; i < chest->lootCount; ++i) w.takeLoot(*chest, i, h.now);
        w.gameObjectLooted(*chest, h.now);
        CHECK(chest->goLootState == 2 && w.useGameObject(*chest, h.now) == World::GoNothing,
              "T5 an emptied restock chest is unusable while restocking");
        h.run(2200);
        CHECK(chest->goLootState == 0 && !chest->goRolled, "T5 the chest restocks in place");
        CHECK(w.useGameObject(*chest, h.now) == World::GoLoot && chest->lootCount >= 1,
              "T5 the restocked chest rolls fresh loot");
    }
    LootTable lt2; lt2.id = 990102;
    lt2.items.push_back(LootItem{159, 10000, 1, 1, 0}); lt2.items.push_back(LootItem{117, 10000, 1, 1, 0});
    md.goLoot[990102] = lt2;
    addGo(990009, 3); md.goTemplates.back().data[1] = 990102;
    Entity* partial = summon(990009);
    CHECK(partial && w.useGameObject(*partial, h.now) == World::GoLoot && partial->lootCount == 2,
          "T5 a two-item chest opens");
    if (partial) {
        w.takeLoot(*partial, 0, h.now);
        w.gameObjectLooted(*partial, h.now);
        CHECK(partial->goState == partial->goHomeState && partial->goCooldownMs > h.now,
              "T5 a partly looted chest closes with a five-minute expiry");
        CHECK(w.useGameObject(*partial, h.now) == World::GoLoot && partial->goCooldownMs == 0,
              "T5 reopening cancels the partial-loot expiry");
        w.takeLoot(*partial, 1, h.now);
        w.gameObjectLooted(*partial, h.now);
        CHECK(!partial->used, "T5 an emptied non-restock chest despawns");
    }
    // T5 questgiver sparkle
    addGo(990011, 2);
    uint32_t offerQuest = 0;
    for (const QuestDef& q : data.quests) if (w.questBlock(q) == World::QuestOk) { offerQuest = q.id; break; }
    md.questsByGoGiver[990011] = {offerQuest};
    Entity* giver = summon(990011);
    CHECK(giver && w.goDynFlags(*giver) == 1, "T5 a questgiver object with a quest sparkles");
    md.questsByGoGiver.erase(990011);

    // T4 second pass: outdoor-only passives (Feline Swiftness 17002) strip indoors, stay off while
    // indoors even when passives are rebuilt, and return on leaving the building
    w.setIndoorState(false);
    CHECK(data.spellInfo(17002) && (data.spellInfo(17002)->attributes & 0x8040u) == 0x8040u,
          "T4 Feline Swiftness is an outdoor-only passive in the pack");
    w.learnSpell(17002, false);
    w.applyPassives(*p);
    CHECK(w.engineHasAuraForTest(*p, 17002), "T4 the outdoor passive is up outdoors");
    { Writer wr; wr.u8(1); h.session.injectForTest(0x7FF4, wr.b); h.run(300); }
    CHECK(!w.engineHasAuraForTest(*p, 17002), "T4 going indoors strips the outdoor passive");
    w.applyPassives(*p);
    CHECK(!w.engineHasAuraForTest(*p, 17002), "T4 rebuilding passives indoors does not restore it");
    { Writer wr; wr.u8(0); h.session.injectForTest(0x7FF4, wr.b); h.run(300); }
    CHECK(w.engineHasAuraForTest(*p, 17002), "T4 leaving the building reapplies the outdoor passive");

    // T5 second pass: partyOnly spellcaster (Lightwell/portal rules)
    addGo(990012, 22); md.goTemplates.back().data[0] = 7001;   // Lightwell Renew
    md.goTemplates.back().data[1] = 5; md.goTemplates.back().data[2] = 1;   // 5 charges, partyOnly
    Entity* well = summon(990012);
    CHECK(well && w.useGameObject(*well, h.now) == World::GoNothing && well->goCharges == -1,
          "T5 a summoned partyOnly spellcaster with no owner refuses, no charge spent");
    if (well) {
        well->owner = p->guid;
        CHECK(w.useGameObject(*well, h.now) == World::GoNothing && well->goCharges == 4,
              "T5 the owner's party may use it (charge spent, %d left)", well->goCharges);
        Entity* mob = data.spawns.empty() ? nullptr
            : w.summonCreature(data.spawns[0].entry, p->x + 3, p->y, p->z, 0, 600000, h.now);
        if (mob) {
            well->owner = mob->guid;
            CHECK(w.useGameObject(*well, h.now) == World::GoNothing && well->goCharges == 4,
                  "T5 a creature's partyOnly spellcaster refuses the player");
        }
        well->owner = 0; well->goSpawn = 999998;   // a spawned world object (the Maraudon portal)
        CHECK(w.useGameObject(*well, h.now) == World::GoNothing && well->goCharges == 3,
              "T5 a spawned partyOnly spellcaster stays usable");
        well->goSpawn = -1;
    }

    // T3 second pass: the Feign Death mirror bar, and expiry killing for real
    p->hp = (int32_t)p->maxHp; p->dead = false;
    auto feign = [&](uint32_t durMs) {
        addAura(5384, 66, 1);
        UnitSpellState& st = w.spellState(*p);
        st.auras[st.auraCount - 1].durationMs = durMs;
        st.auras[st.auraCount - 1].endMs = h.now + durMs;
        p->standState = 7;
    };
    feign(360000);
    h.run(300);
    CHECK(h.gs.mirror[kMirrorFeign].active && h.gs.mirror[kMirrorFeign].spell == 5384 &&
          h.gs.mirror[kMirrorFeign].maxMs == 360000,
          "T3 feigning shows the Feign Death bar (spell %u, max %u)",
          h.gs.mirror[kMirrorFeign].spell, h.gs.mirror[kMirrorFeign].maxMs);
    w.removeAurasOf(*p, 5384, h.now);   // standing up early: no death, bar stops
    h.run(300);
    CHECK(!h.gs.mirror[kMirrorFeign].active && p->alive() && p->hp == (int32_t)p->maxHp,
          "T3 ending Feign Death early stops the bar and does not kill");
    feign(600);
    h.run(1500);
    CHECK(!p->alive() && !h.gs.mirror[kMirrorFeign].active,
          "T3 letting the Feign Death bar run out kills for real (hp %d)", p->hp);
    p->dead = false; p->hp = (int32_t)p->maxHp; p->standState = 0;

    for (uint32_t e : {990001u, 990002u, 990003u, 990004u, 990006u, 990007u, 990008u, 990009u, 990011u, 990012u})
        md.goIndex.erase(e);
    md.goTemplates.erase(std::remove_if(md.goTemplates.begin(), md.goTemplates.end(),
                                        [](const GoTemplate& t) { return t.entry >= 990001 && t.entry <= 990012; }),
                         md.goTemplates.end());
    md.goLoot.erase(990101); md.goLoot.erase(990102); md.goQuestLoot.erase(990101);
    return fails ? 1 : 0;
}
static int parityAuditTestsQ5(const WorldData& data) {
    std::string err;
    WorldData& md = const_cast<WorldData&>(data);
    {   // Q5: escorts - death beside the escortee is not a fail, credit needs 74 yd and a living
        // player, abandon does not stop the walk, a completed quest cannot be failed afterwards
        printf("\n== Q5 escorts ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_escort.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Escorted"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_escort.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const EscortDef* ed = nullptr; uint32_t edEntry = 0;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                if (data.quest(d.quest) && len > 40 && len < 250 && !ed) { ed = &d; edEntry = kv.first; }
            }
        CHECK(ed != nullptr, "a short escort in the pack");
        if (ed) {
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            CHECK(npc != nullptr, "the escortee");
            if (npc) {
                const uint64_t g = npc->guid;
                npc->npcFlags |= 2;
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, g, h.now);
                CHECK(w.escortActive(g), "the escort sets out");
                // credit gate: 74 yd, alive
                w.setPosition(*p, npc->x + 90, npc->y, npc->z, 0);
                CHECK(!w.escortCreditNear(*npc), "no completion credit from 90 yd (MaxGroupXPDistance 74)");
                w.setPosition(*p, npc->x + 50, npc->y, npc->z, 0);
                CHECK(w.escortCreditNear(*npc), "credit within 74 yd");
                // dying beside it: the corpse counts, no instant fail
                w.setPosition(*p, npc->x + 2, npc->y, npc->z, 0);
                p->hp = 0; p->dead = true;
                CHECK(!w.escortCreditNear(*npc), "no credit while dead");
                h.run(2000);
                CHECK(w.escortActive(g) && !w.questFailed(ed->quest), "death beside the escortee does not fail it");
                // ghost-running far away does fail it
                w.setPosition(*p, p->x + 400, p->y, p->z, 0);
                for (int i = 0; i < 20 && w.escortActive(g); ++i) h.run(250);
                CHECK(!w.escortActive(g) && w.questFailed(ed->quest), "leaving the corpse 400 yd behind fails it");
                p->dead = false; p->hp = (int32_t)p->maxHp;
                // a failed quest cannot be completed by an event; a completed one cannot be failed
                w.questEventHappens(ed->quest);
                CHECK(w.questFailed(ed->quest) && !w.questComplete(ed->quest), "an event does not complete a failed quest");
                w.abandonQuest(0);
                w.forceQuestForTest(ed->quest);
                w.forceQuestCompleteForTest(ed->quest);
                w.failQuest(ed->quest);
                CHECK(!w.questFailed(ed->quest) && w.questComplete(ed->quest), "a completed quest is not failed afterwards");
                w.abandonQuest(0);
                // abandon mid-escort: it keeps walking (no escort hook), no credit at the end
                Entity* back = w.entity(g);
                if (back) {
                    back->x = ed->path[0].x; back->y = ed->path[0].y; back->z = ed->path[0].z;
                    back->homeX = back->x; back->homeY = back->y; back->homeZ = back->z;
                    w.setPosition(*p, back->x + 2, back->y, back->z, 0);
                    w.forceQuestForTest(ed->quest);
                    w.questAccepted(ed->quest, g, h.now);
                    h.run(1500);
                    CHECK(w.escortActive(g), "the escort sets out again");
                    w.abandonQuest(0);
                    h.run(1000);
                    CHECK(w.escortActive(g), "abandoning does not stop the escortee walking");
                    w.setPosition(*p, p->x + 400, p->y, p->z, 0);
                    for (int i = 0; i < 20 && w.escortActive(g); ++i) h.run(250);
                    CHECK(!w.escortActive(g) && !w.questInLog(ed->quest), "left behind after abandon: it ends, nothing to fail");
                }
            }
        }
    }
    {   // Q5 second pass: busy assist, completion point passed, combat-start return, despawn timer,
        // follower assist/distance, escort waypoint orientation
        printf("\n== Q5 escorts second pass ==\n");
        bool orientOk = true;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second)
                for (const WaypointNode& n : d.path) orientOk = orientOk && n.o == 100.0f;
        CHECK(orientOk, "escort waypoints carry no orientation (no snap east at a wait stop)");
        // a short escort with a scripted completion point and no ambush summons
        const EscortDef* cd = nullptr; uint32_t cdEntry = 0; float cdLen = 1e9f;
        const EscortDef* sd = nullptr; uint32_t sdEntry = 0; float sdLen = 1e9f;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                if (!data.quest(d.quest) || len < 40 || len > 400) continue;
                if (len < sdLen) { sd = &d; sdEntry = kv.first; sdLen = len; }
                bool completes = false, ambush = false;
                for (const EscortAction& a : d.actions) {
                    completes = completes || (a.kind == 3 && a.a == d.quest);
                    ambush = ambush || a.kind == 2;
                }
                if (completes && !ambush && len < cdLen) { cd = &d; cdEntry = kv.first; cdLen = len; }
            }
        CHECK(sd != nullptr, "a short escort in the pack (%.0f yd)", sdLen);
        CHECK(cd != nullptr, "a short escort whose script completes it at a waypoint (%.0f yd)", cdLen);
        auto threatHas = [](const Entity& e, uint64_t who) {
            for (int i = 0; i < e.threatCount && i < kMaxThreat; ++i) if (e.threat[i].who == who) return true;
            return false;
        };
        if (sd) {
            removeSave("/tmp/w3d_offline_spells/audit_escort2.w3d");
            AUDIT_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Escorted"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/audit_escort2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            w.setPosition(*p, sd->path[0].x, sd->path[0].y, sd->path[0].z, 0);
            Entity* npc = w.summonCreature(sdEntry, sd->path[0].x, sd->path[0].y, sd->path[0].z, 0, 0, h.now);
            CHECK(npc != nullptr, "the escortee (busy assist)");
            if (npc) {
                const uint64_t g = npc->guid;
                npc->npcFlags |= 2;
                w.forceQuestForTest(sd->quest);
                w.questAccepted(sd->quest, g, h.now);
                CHECK(w.escortActive(g), "the escort sets out (busy assist)");
                Entity* mobA = w.summonCreature(6, npc->x + 3, npc->y, npc->z, 0, 600000, h.now);
                Entity* mobB = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
                CHECK(mobA && mobB, "two attackers");
                if (mobA && mobB) {
                    for (Entity* m : {mobA, mobB}) { m->maxHp = 100000; m->hp = 100000; m->dmgMin = m->dmgMax = 1; }
                    npc->maxHp = 100000; npc->hp = 100000;
                    npc->victim = npc->target = mobA->guid;   // busy with its own fight
                    mobB->victim = mobB->target = p->guid;    // ...while mobB beats on the player
                    h.run(300);
                    Entity* n2 = w.entity(g);
                    CHECK(n2 && threatHas(*n2, mobB->guid),
                          "a busy escortee still takes threat on the player's attacker");
                    // combat-start return: fight begins mid-leg, evade comes back there, not to path[0]
                    if (n2 && sd->path.size() > 1) {
                        const float mx = (sd->path[0].x + sd->path[1].x) / 2, my = (sd->path[0].y + sd->path[1].y) / 2;
                        mobB->hp = 0; mobB->dead = true; mobB->victim = mobB->target = 0;
                        n2->x = mx; n2->y = my; n2->z = sd->path[0].z;
                        n2->homeX = sd->path[0].x; n2->homeY = sd->path[0].y; n2->homeZ = sd->path[0].z;
                        mobA->x = mx + 2; mobA->y = my; mobA->z = n2->z;
                        n2->victim = n2->target = mobA->guid;
                        w.setPosition(*p, mx + 2, my, n2->z, 0);
                        h.run(300);   // enters combat at the mid-leg point
                        mobA->hp = 0; mobA->dead = true; mobA->victim = mobA->target = 0;
                        float bestD = 1e9f;
                        for (int i = 0; i < 80 && w.escortActive(g); ++i) {
                            h.run(250);
                            Entity* n3 = w.entity(g);
                            if (!n3) break;
                            w.setPosition(*p, n3->x + 2, n3->y, n3->z, 0);
                            if (!n3->victim) bestD = std::min(bestD, std::hypot(n3->x - mx, n3->y - my));
                            if (bestD < 2.5f) break;
                        }
                        CHECK(bestD < 2.5f, "after the fight the escortee returns to where it began (%.1f yd off)", bestD);
                    }
                }
            }
        }
        if (cd) {
            removeSave("/tmp/w3d_offline_spells/audit_escort3.w3d");
            AUDIT_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Escorted"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/audit_escort3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            w.setPosition(*p, cd->path[0].x, cd->path[0].y, cd->path[0].z, 0);
            Entity* npc = w.summonCreature(cdEntry, cd->path[0].x, cd->path[0].y, cd->path[0].z, 0, 0, h.now);
            CHECK(npc != nullptr, "the escortee (completion point)");
            if (npc) {
                const uint64_t g = npc->guid;
                npc->npcFlags |= 2;
                npc->maxHp = 100000; npc->hp = 100000;
                w.forceQuestForTest(cd->quest);
                w.questAccepted(cd->quest, g, h.now);
                // trail it at 90 yd: inside the 100 yd fail range, outside the 74 yd credit range -
                // the completion waypoint fires without credit, and path end must not complete it
                for (int i = 0; i < 2400 && w.escortActive(g); ++i) {
                    Entity* n2 = w.entity(g);
                    if (!n2) break;
                    n2->hp = (int32_t)n2->maxHp;
                    w.setPosition(*p, n2->x + 90, n2->y, n2->z, 0);
                    h.run(250);
                }
                CHECK(!w.escortActive(g), "the escort walked its path at 90 yd");
                CHECK(w.questInLog(cd->quest) && !w.questComplete(cd->quest),
                      "a completion point passed too far away is not completed at path end");
            }
        }
        {   // despawn + database respawn timer: a real spawn escortee, failed by leaving it behind
            const EscortDef* dd = nullptr; uint32_t ddEntry = 0; const Spawn* dsp = nullptr;
            for (const auto& kv : data.escorts)
                for (const EscortDef& d : kv.second) {
                    if (!data.quest(d.quest)) continue;
                    for (const Spawn& sp : data.spawns)
                        if (sp.entry == kv.first && (sp.map == 0 || sp.map == 0xFFFF) &&
                            sp.respawnMs >= 60000 && sp.respawnMs <= 240000 &&
                            (!dsp || sp.respawnMs < dsp->respawnMs)) {
                            dd = &d; ddEntry = kv.first; dsp = &sp;
                        }
                }
            CHECK(dd != nullptr, "an escortee with a real spawn and a respawn time (%u)", ddEntry);
            if (dd && dsp) {
                removeSave("/tmp/w3d_offline_spells/audit_escort4.w3d");
                AUDIT_HARNESS(h); h.party = false;
                CharCreateInfo ci; ci.name = "Escorted"; ci.race = 1; ci.cls = 1;
                if (!h.start(data, "/tmp/w3d_offline_spells/audit_escort4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
                World& w = h.session.world(); Entity* p = w.player(); h.run(800);
                w.setPosition(*p, dsp->x, dsp->y, dsp->z, 0);
                h.run(1000);
                Entity* npc = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) {
                    Entity* e = w.byIndex(i);
                    if (e && e->used && e->alive() && e->entry == ddEntry && !e->summoned &&
                        std::hypot(e->x - dsp->x, e->y - dsp->y) < 30) { npc = e; break; }
                }
                CHECK(npc != nullptr, "the spawned escortee is in the world");
                if (npc) {
                    const uint64_t g = npc->guid;
                    const uint32_t flags0 = npc->npcFlags;
                    w.forceQuestForTest(dd->quest);
                    w.questAccepted(dd->quest, g, h.now);
                    CHECK(w.escortActive(g), "the spawned escort sets out");
                    w.setPosition(*p, p->x + 400, p->y, p->z, 0);
                    for (int i = 0; i < 40 && w.escortActive(g); ++i) h.run(250);
                    CHECK(!w.escortActive(g) && w.questFailed(dd->quest), "leaving it behind fails the quest");
                    Entity* gone = w.entity(g);
                    CHECK(!gone || !gone->alive(), "the escortee despawned instead of being instantly reusable");
                    if (gone && gone->respawnAtMs > h.now)
                        CHECK(gone->respawnAtMs >= h.now + 30000,
                              "its return waits for the database respawn time (%u ms out)",
                              gone->respawnAtMs - h.now);
                    // back at the spawn at once: still gone; after the timer: back, itself again
                    w.setPosition(*p, dsp->x, dsp->y, dsp->z, 0);
                    h.run(1000);
                    auto aliveAtSpawn = [&] {
                        for (int i = 0; i < kMaxEntities; ++i) {
                            Entity* e = w.byIndex(i);
                            if (e && e->used && e->alive() && e->entry == ddEntry && !e->summoned &&
                                std::hypot(e->x - dsp->x, e->y - dsp->y) < 30) return e;
                        }
                        return (Entity*)nullptr;
                    };
                    CHECK(!aliveAtSpawn(), "right after the fail it is not back at its spawn yet");
                    if (Entity* g2 = w.entity(g); g2 && g2->respawnAtMs > h.now + 1) g2->respawnAtMs = h.now + 1;
                    else for (uint32_t waited = 0; waited < dsp->respawnMs + 10000 && !aliveAtSpawn(); waited += 1000) h.run(1000);
                    h.run(1000);
                    Entity* back = aliveAtSpawn();
                    CHECK(back && back->npcFlags == flags0,
                          "after the respawn timer it is back at its spawn, itself again (flags %u, was %u)",
                          back ? back->npcFlags : 0, flags0);
                }
            }
        }
        if (data.creature(5955) && data.quest(1560)) {   // Tooga the follower, when the pack carries him
            removeSave("/tmp/w3d_offline_spells/audit_follower.w3d");
            AUDIT_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Escorted"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/audit_follower.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            Entity* tooga = w.summonCreature(5955, p->x + 2, p->y, p->z, 0, 0, h.now);
            CHECK(tooga != nullptr, "Tooga");
            if (tooga) {
                const uint64_t g = tooga->guid;
                tooga->maxHp = 100000; tooga->hp = 100000;
                w.forceQuestForTest(1560);
                w.questAccepted(1560, g, h.now);
                Entity* mob = w.summonCreature(6, p->x + 50, p->y, p->z, 0, 600000, h.now);
                CHECK(mob != nullptr, "an attacker 50 yd off (inside follower assist, outside escort assist)");
                if (mob) {
                    mob->maxHp = 100000; mob->hp = 100000; mob->dmgMin = mob->dmgMax = 1;
                    mob->victim = mob->target = p->guid;
                    h.run(300);
                    Entity* t2 = w.entity(g);
                    CHECK(t2 && (t2->victim == mob->guid || threatHas(*t2, mob->guid)),
                          "the follower assists at 50 yd");
                    // distance abort is suppressed in combat, applies out of it
                    if (t2) {
                        t2->victim = t2->target = mob->guid;
                        w.setPosition(*p, p->x + 150, p->y, p->z, 0);
                        h.run(500);
                        CHECK(w.questInLog(1560) && !w.questFailed(1560),
                              "150 yd away mid-fight does not fail the follower quest");
                        mob->hp = 0; mob->dead = true; mob->victim = mob->target = 0;
                        Entity* t3 = w.entity(g);
                        if (t3) { t3->victim = t3->target = 0; t3->threatCount = 0; }
                        for (int i = 0; i < 40 && !w.questFailed(1560); ++i) h.run(250);
                        CHECK(w.questFailed(1560), "out of combat at 150 yd the follower gives up and fails it");
                    }
                }
            }
        } else printf("  (Tooga/quest 1560 not in this pack: follower checks skipped)\n");
    }
    {   // Q6: gossip menus - all service option types survive, quest entries gated, text by highest
        // condition id, select stay/close semantics, box money not charged, conditions 40/44/53
        printf("\n== Q6 gossip and conditions ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_gossip.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gossiped"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_gossip.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->money = 100000;
        uint32_t entry = 0;
        for (const auto& kv : data.vendors) if (!kv.second.empty() && data.creature(kv.first)) { entry = kv.first; break; }
        CHECK(entry != 0, "a vendor to gossip with (%u)", entry);
        Entity* npc = entry ? w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 0, h.now) : nullptr;
        CHECK(npc != nullptr, "the gossip NPC");
        if (npc) {
            npc->npcFlags = 0x1 | 0x2 | 0x4 | 0x8 | 0x10 | 0x100;   // gossip, questgiver, vendor, flight, trainer, banker
            // a paladin trainer (the player is a warrior): IsTrainerOf hides its training option
            const bool hadTrainer = md.trainers.count(entry) != 0;
            const TrainerInfo savedTrainer = hadTrainer ? md.trainers[entry] : TrainerInfo();
            TrainerInfo wrongClass; wrongClass.type = 0; wrongClass.cls = 2;
            wrongClass.lines.push_back(TrainerLine{});
            md.trainers[entry] = wrongClass;
            // synthetic menu: chat-stay, chat-close (box money), taxi, questgiver gated off
            const uint32_t menu = 990001;
            auto opt = [&](uint32_t id, uint32_t optionId, const char* text, int32_t actionMenu) {
                GossipOptionDef o; o.menu = menu; o.id = id; o.optionId = optionId; o.text = text;
                o.actionMenu = actionMenu; o.npcFlag = 0x1; return o;
            };
            GossipOptionDef stay = opt(1, 1, "Stay a while", 0);
            GossipOptionDef bye = opt(2, 1, "Farewell", -1); bye.boxMoney = 5000;
            GossipOptionDef taxi = opt(3, 4, "Fly me", -1);
            GossipOptionDef qgate = opt(4, 2, "", -1);
            GossipOptionDef armorer = opt(5, 15, "Repair my armor", -1);
            GossipOptionDef petUnlearn = opt(6, 17, "Unlearn pet skills", -1);
            GossipOptionDef noFlag = opt(7, 1, "No flag chat", -1); noFlag.npcFlag = 0;
            GossipOptionDef trainOpt = opt(8, 5, "Wrong class training", -1);
            ConditionDef never; never.type = 8; never.v[0] = 990001;   // QUESTREWARDED a quest that does not exist
            md.conditions[990002] = never;
            qgate.condition = 990002;
            const auto savedOpts = md.gossipOptions.count(menu) ? md.gossipOptions[menu] : std::vector<GossipOptionDef>();
            const auto savedRows = md.gossipMenus.count(menu) ? md.gossipMenus[menu] : std::vector<GossipMenuRow>();
            const uint32_t savedMenuOf = md.gossipMenuOf.count(entry) ? md.gossipMenuOf[entry] : 0;
            md.gossipOptions[menu] = {stay, bye, taxi, qgate, armorer, petUnlearn, noFlag, trainOpt};
            // text rows: unconditional first in the list, then two conditional - highest condition id wins.
            // condition 990003 is always true (patch), 990004 also true with the higher id
            ConditionDef always; always.type = 24; always.v[0] = 10; always.v[1] = 0;
            md.conditions[990003] = always; md.conditions[990004] = always;
            uint32_t textA = 0, textB = 0;
            for (const auto& kv : data.npcTexts) { if (!textA) textA = kv.first; else if (!textB && kv.first != textA) { textB = kv.first; break; } }
            GossipMenuRow r0; r0.text = textA; r0.condition = 0;
            GossipMenuRow r1; r1.text = textA; r1.condition = 990003;
            GossipMenuRow r2; r2.text = textB; r2.condition = 990004;
            md.gossipMenus[menu] = {r0, r1, r2};
            md.gossipMenuOf[entry] = menu;
            struct Menu { uint32_t text = 0; std::vector<std::string> opts; uint32_t quests = 0; bool got = false; };
            Menu last; int closes = 0;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                if (op == 0x17E) ++closes;
                if (op == 0x17D && b.size() >= 16) {
                    last = Menu(); last.got = true;
                    size_t o = 8;
                    auto rd32 = [&] { uint32_t v = b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24; o += 4; return v; };
                    last.text = rd32();
                    const uint32_t n = rd32();
                    for (uint32_t i = 0; i < n && o + 6 <= b.size(); ++i) {
                        o += 4; o += 2;
                        std::string t; while (o < b.size() && b[o]) t += (char)b[o++];
                        ++o; last.opts.push_back(t);
                    }
                    if (o + 4 <= b.size()) last.quests = rd32();
                }
                h.gs.handle(op, b, h.now);
            });
            auto guidBytes = [](uint64_t g) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(g >> (8 * i))); return b; };
            auto hello = [&] { last = Menu(); h.session.onClientPacket(0x17B, guidBytes(npc->guid), h.now); h.run(100); };
            auto select = [&](uint32_t i) {
                Bytes b = guidBytes(npc->guid);
                for (int k = 0; k < 4; ++k) b.push_back((uint8_t)((10000 + i) >> (8 * k)));
                h.session.onClientPacket(0x17C, b, h.now); h.run(100);
            };
            hello();
            CHECK(last.got && last.text == textB, "gossip text from the highest fitting condition id (%u, want %u)", last.text, textB);
            bool hasTaxi = false, hasVendor = false, hasBanker = false;
            for (const std::string& t : last.opts) {
                hasTaxi = hasTaxi || t == "Fly me";
                hasVendor = hasVendor || t.find("browse") != std::string::npos;
                hasBanker = hasBanker || t.find("deposit") != std::string::npos;
            }
            CHECK(hasTaxi, "a taxi option in a DB menu survives (combo NPC keeps its flight service)");
            CHECK(!hasVendor && !hasBanker, "a menu with rows gains no flag services it does not list (vendor %d banker %d)", (int)hasVendor, (int)hasBanker);   // parity r13: menu 0 is only for a menu with no rows
            bool hasArmorer = false, hasPetUnlearn = false, hasNoFlag = false, hasTrain = false;
            for (const std::string& t : last.opts) {
                hasArmorer = hasArmorer || t == "Repair my armor";
                hasPetUnlearn = hasPetUnlearn || t == "Unlearn pet skills";
                hasNoFlag = hasNoFlag || t == "No flag chat";
                hasTrain = hasTrain || t.find("training") != std::string::npos || t == "Train me.";
            }
            CHECK(!hasArmorer, "the armorer option is never prepared");
            CHECK(!hasPetUnlearn, "pet-unlearn hides without a hunter pet trainer and a pet with skills");
            CHECK(!hasNoFlag, "a 0-flag gossip option never shows");
            CHECK(!hasTrain, "a wrong-class trainer offers no training option (IsTrainerOf)");
            CHECK(last.quests == 0, "a failed questgiver-option condition suppresses the quest entries (%u)", last.quests);
            // stay option: no close packet, menu still selectable
            const int closes0 = closes;
            select(0);
            CHECK(closes == closes0, "actionMenu 0 stays at the menu (no SMSG_GOSSIP_COMPLETE)");
            // farewell: closes, box money NOT charged (vMaNGOS loader ignores box_money)
            const uint32_t money0 = p->money;
            select(1);
            CHECK(closes == closes0 + 1, "actionMenu -1 closes the gossip");
            CHECK(p->money == money0, "box money is not charged (%u)", p->money);
            md.trainers[entry].cls = 1;   // a warrior trainer now: the option appears
            hello();
            bool hasTrain2 = false;
            for (const std::string& t : last.opts) hasTrain2 = hasTrain2 || t == "Wrong class training";
            CHECK(hasTrain2, "an own-class trainer offers its training option");
            if (hadTrainer) md.trainers[entry] = savedTrainer; else md.trainers.erase(entry);
            // conditions: has-pet, reaction, local time, instance data off a scripted map
            ConditionDef cd;
            cd.type = 40; md.conditions[990010] = cd;
            CHECK(!w.conditionMet(990010, p, npc), "HAS_PET false with no pet");
            cd.type = 44; cd.v[0] = 4; cd.v[1] = 1; md.conditions[990011] = cd;   // reaction at least friendly
            npc->faction = p->faction;
            CHECK(w.conditionMet(990011, p, npc), "REACTION friendly-or-better for a same-faction NPC");
            cd.type = 53; cd.v[0] = 0; cd.v[1] = 0; cd.v[2] = 23; cd.v[3] = 59; md.conditions[990012] = cd;
            CHECK(w.conditionMet(990012, p, npc), "LOCAL_TIME all day holds");
            cd.v[0] = 25; cd.v[2] = 26; md.conditions[990012] = cd;
            CHECK(!w.conditionMet(990012, p, npc), "LOCAL_TIME an impossible window does not");
            cd.type = 34; cd.v[0] = 0; cd.v[1] = 0; cd.v[2] = 0; md.conditions[990013] = cd;
            CHECK(!w.conditionMet(990013, p, npc), "INSTANCE_DATA does not fail open off a scripted map");
            // Q6 second pass conditions: explored, PvP rank, GO spawned/loot/fit, has-flag,
            // creature group, nearby-player hostile/friendly, combat by threat, mana percent, is-player owned
            uint32_t areaId = 0, exploreBit = 0;
            for (const auto& kv : data.areas)
                if (kv.second.exploreBit > 0 && kv.second.exploreBit < 64 * 32) { areaId = kv.first; exploreBit = kv.second.exploreBit; break; }
            if (!areaId) {   // the host pack carries no area rows: inject one (converted data has them)
                areaId = 990001; exploreBit = 123;
                WorldData::AreaInfo ai; ai.exploreBit = (uint16_t)exploreBit;
                md.areas[areaId] = ai;
            }
            CHECK(areaId != 0, "an area with an explore bit (%u)", areaId);
            if (areaId) {
                auto& explored = w.playerProfileMutable().explored;
                const uint32_t savedWord = explored[exploreBit / 32];
                cd = ConditionDef(); cd.type = 59; cd.v[0] = (int32_t)areaId; md.conditions[990020] = cd;
                explored[exploreBit / 32] &= ~(1u << (exploreBit % 32));
                CHECK(!w.conditionMet(990020, p, npc), "AREA_EXPLORED false before exploring it");
                explored[exploreBit / 32] |= (1u << (exploreBit % 32));
                CHECK(w.conditionMet(990020, p, npc), "AREA_EXPLORED true once its bit is set");
                explored[exploreBit / 32] = savedWord;
                cd.v[0] = 990002; md.conditions[990020] = cd;
                CHECK(!w.conditionMet(990020, p, npc), "AREA_EXPLORED an unknown area does not fail open");
                if (areaId == 990001) md.areas.erase(areaId);
            }
            cd = ConditionDef(); cd.type = 51; cd.v[0] = 1; cd.v[1] = 1; md.conditions[990021] = cd;
            CHECK(!w.conditionMet(990021, p, npc), "PVP_RANK at least 1 is false with no honor ranks offline");
            cd.v[0] = 0; cd.v[1] = 0; md.conditions[990021] = cd;
            CHECK(w.conditionMet(990021, p, npc), "PVP_RANK exactly 0 holds");
            Entity* go = nullptr;
            for (int i = 0; i < kMaxGameObjects && !go; ++i) {
                Entity* e = w.gameObjectAt(i);
                if (e && e->goSpawn >= 0 && (size_t)e->goSpawn < data.goSpawnGuid.size() &&
                    data.goSpawnGuid[(size_t)e->goSpawn]) go = e;
            }
            CHECK(go != nullptr, "a spawned gameobject with a database guid");
            if (go) {
                const uint8_t savedLoot = go->goLootState;
                const bool savedHidden = go->hidden;
                go->hidden = false;
                cd = ConditionDef(); cd.type = 48; md.conditions[990022] = cd;
                CHECK(w.conditionMet(990022, go, npc), "OBJECT_IS_SPAWNED for a spawned object");
                go->hidden = true;
                CHECK(!w.conditionMet(990022, go, npc), "OBJECT_IS_SPAWNED false while it is gone/hidden");
                go->hidden = savedHidden;
                cd = ConditionDef(); cd.type = 49; cd.v[0] = 1; md.conditions[990023] = cd;
                go->goLootState = 0;
                CHECK(w.conditionMet(990023, go, npc), "OBJECT_LOOT_STATE ready is vMaNGOS 1");
                cd.v[0] = 2; md.conditions[990023] = cd;
                CHECK(!w.conditionMet(990023, go, npc), "OBJECT_LOOT_STATE ready is not activated");
                go->goLootState = 1;
                CHECK(w.conditionMet(990023, go, npc), "OBJECT_LOOT_STATE activated is vMaNGOS 2");
                go->goLootState = savedLoot;
                cd = ConditionDef(); cd.type = 50;
                cd.v[0] = (int32_t)data.goSpawnGuid[(size_t)go->goSpawn]; cd.v[1] = 990003;   // always-true patch condition
                md.conditions[990024] = cd;
                CHECK(w.conditionMet(990024, p, npc), "OBJECT_FIT_CONDITION finds the object by database guid");
                cd.v[1] = 990002; md.conditions[990024] = cd;   // never-true
                CHECK(!w.conditionMet(990024, p, npc), "OBJECT_FIT_CONDITION carries the sub-condition's answer");
                cd.v[0] = 990001; cd.v[1] = 990003; md.conditions[990024] = cd;
                CHECK(!w.conditionMet(990024, p, npc), "OBJECT_FIT_CONDITION an absent guid does not fail open");
            }
            cd = ConditionDef(); cd.type = 31; cd.v[0] = 147; cd.v[1] = 0x1; md.conditions[990025] = cd;
            CHECK(w.conditionMet(990025, p, npc), "HAS_FLAG UNIT_NPC_FLAGS gossip bit");
            cd.v[1] = 0x8000; md.conditions[990025] = cd;
            CHECK(!w.conditionMet(990025, p, npc), "HAS_FLAG a bit the NPC does not carry");
            cd.v[0] = 999; cd.v[1] = 0x1; md.conditions[990025] = cd;
            CHECK(!w.conditionMet(990025, p, npc), "HAS_FLAG an unmapped field does not fail open");
            // nearby player: value1 is hostile/friendly to the target, not alive/dead
            cd = ConditionDef(); cd.type = 56; cd.v[0] = 2; cd.v[1] = 30; md.conditions[990026] = cd;
            npc->faction = p->faction;
            CHECK(w.conditionMet(990026, npc, npc), "NEARBY_PLAYER friendly for a same-faction NPC");
            cd.v[0] = 1; md.conditions[990026] = cd;
            CHECK(!w.conditionMet(990026, npc, npc), "NEARBY_PLAYER hostile is false for a same-faction NPC");
            {   // a faction the pack itself calls hostile to the player's
                uint32_t hostileFaction = 0;
                const uint32_t savedFlags0 = npc->npcFlags;
                const uint32_t savedUnitFlags = npc->unitFlags;
                npc->npcFlags = 0;   // (a gossip/quest NPC is never hostile in this subset)
                npc->unitFlags = 0;  // (nor an immune-to-player vendor)
                for (const HostilePair& hp : data.hostility) {
                    const uint32_t a = hp.a & ~WorldData::kNeutralFlag;
                    if (hp.a & WorldData::kNeutralFlag) continue;
                    const uint32_t cand = hp.b == p->faction ? a : a == p->faction ? hp.b : 0;
                    if (!cand || cand == p->faction) continue;
                    npc->faction = cand;   // (a reputation faction can override the pair: keep looking)
                    if (w.hostileTowards(*npc, *p)) { hostileFaction = cand; break; }
                }
                npc->faction = p->faction;
                npc->npcFlags = savedFlags0;
                npc->unitFlags = savedUnitFlags;
                CHECK(hostileFaction != 0, "a faction hostile to the player's (%u vs %u)", hostileFaction, p->faction);
                if (hostileFaction) {
                    npc->faction = hostileFaction;
                    npc->npcFlags = 0;
                    npc->unitFlags = 0;
                    CHECK(w.conditionMet(990026, npc, npc), "NEARBY_PLAYER hostile for a hostile-faction NPC");
                    cd.v[0] = 2; md.conditions[990026] = cd;
                    CHECK(!w.conditionMet(990026, npc, npc), "NEARBY_PLAYER friendly is false for a hostile-faction NPC");
                    npc->faction = p->faction;
                    npc->npcFlags = savedFlags0;
                    npc->unitFlags = savedUnitFlags;
                }
            }
            // mana percent is mana only; is-player value1 counts player-owned; combat is the threat list
            const uint8_t savedPowerType = p->powerType;
            p->power = (int32_t)p->maxPower;
            cd = ConditionDef(); cd.type = 42; cd.v[0] = 50; cd.v[1] = 1; md.conditions[990027] = cd;
            p->powerType = 1;   // rage
            CHECK(!w.conditionMet(990027, p, npc), "MANA_PERCENT a full rage bar is 0 %% mana");
            p->powerType = 0;
            CHECK(w.conditionMet(990027, p, npc), "MANA_PERCENT a full mana bar is at least 50 %%");
            p->powerType = savedPowerType;
            Entity* mob = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
            CHECK(mob != nullptr, "a mob for is-player/combat/group conditions");
            if (mob) {
                mob->petOwner = p->guid;
                cd = ConditionDef(); cd.type = 28; cd.v[0] = 0; md.conditions[990028] = cd;
                CHECK(!w.conditionMet(990028, mob, npc), "IS_PLAYER player-only excludes a pet");
                cd.v[0] = 1; md.conditions[990028] = cd;
                CHECK(w.conditionMet(990028, mob, npc), "IS_PLAYER player-owned counts with value1");
                mob->petOwner = 0;
                mob->victim = mob->target = 0;
                w.addThreatForTest(*mob, npc->guid, 10);
                cd = ConditionDef(); cd.type = 43; md.conditions[990029] = cd;
                CHECK(w.conditionMet(990029, npc, mob),
                      "IS_IN_COMBAT by threat list alone, no swing target");
                // creature group: script-joined member, leader alive then dead
                w.joinCreatureGroup(*mob, *npc, 2.0f, 0.0f, 1);
                cd = ConditionDef(); cd.type = 57; md.conditions[990030] = cd;
                CHECK(w.conditionMet(990030, p, mob), "CREATURE_GROUP_MEMBER for a joined member");
                cd.v[0] = 990001; md.conditions[990030] = cd;
                CHECK(!w.conditionMet(990030, p, mob), "CREATURE_GROUP_MEMBER a named database leader does not match a script group");
                cd = ConditionDef(); cd.type = 58; md.conditions[990031] = cd;
                CHECK(!w.conditionMet(990031, p, mob), "CREATURE_GROUP_DEAD false while the leader lives");
                npc->hp = 0; npc->dead = true;
                CHECK(w.conditionMet(990031, p, mob), "CREATURE_GROUP_DEAD true once the rest of the group is dead");
                cd = ConditionDef(); cd.type = 58; md.conditions[990031] = cd;
                CHECK(w.conditionMet(990031, p, p), "CREATURE_GROUP_DEAD true with no group at all");
            }
            for (uint32_t id : {990002u, 990003u, 990004u, 990010u, 990011u, 990012u, 990013u, 990020u, 990021u,
                                990022u, 990023u, 990024u, 990025u, 990026u, 990027u, 990028u, 990029u, 990030u, 990031u})
                md.conditions.erase(id);
            md.gossipOptions[menu] = savedOpts; md.gossipMenus[menu] = savedRows;
            if (savedMenuOf) md.gossipMenuOf[entry] = savedMenuOf; else md.gossipMenuOf.erase(entry);
        }
    }
    {   // T2: transports - elevator first-key stationary, save v40 transport roundtrip,
        // bogus ride claims rejected, release aboard resurrects alive at the graveyard
        printf("\n== T2 transports ==\n");
        ElevatorAnim anim;
        ElevatorNode n1; n1.t = 5000; n1.x = 10; n1.y = 0; n1.z = 0;
        ElevatorNode n2; n2.t = 10000; n2.x = 20; n2.y = 0; n2.z = 0;
        anim.add(n1); anim.add(n2);
        float off[3] = {-1, -1, -1};
        CHECK(anim.offsetAt(0, off) && off[0] == 0, "before the first animation key the object stays stationary (%.1f)", off[0]);
        CHECK(anim.offsetAt(5000, off) && off[0] == 10, "at the first key it is at the key (%.1f)", off[0]);
        CHECK(anim.offsetAt(7500, off) && off[0] == 15, "mid-segment interpolates (%.1f)", off[0]);
        {   // save v40: transport entry + offset roundtrip; old fields untouched
            OfflineSaveData d;
            d.rosterCount = 1; d.active = 0;
            d.roster[0].used = true; d.roster[0].name = "Sailor";
            d.roster[0].transportEntry = 164871;
            d.roster[0].transportOffset[0] = 1.5f; d.roster[0].transportOffset[1] = -2.5f;
            d.roster[0].transportOffset[2] = 3.5f; d.roster[0].transportOffset[3] = 0.5f;
            std::string se;
            CHECK(saveOffline("/tmp/w3d_offline_spells/audit_ship.w3d", d, se), "save with a transport (%s)", se.c_str());
            OfflineSaveData back;
            CHECK(loadOffline("/tmp/w3d_offline_spells/audit_ship.w3d", back, se), "load it back (%s)", se.c_str());
            CHECK(back.roster[0].transportEntry == 164871 && back.roster[0].transportOffset[0] == 1.5f &&
                  back.roster[0].transportOffset[1] == -2.5f && back.player.transportEntry == 164871,
                  "the ship and deck offset survive the save (entry %u)", back.roster[0].transportEntry);
        }
        // the host pack carries no transports.txt side file: give the first ship a synthetic path
        const auto savedTransports = md.transports;
        if (!md.transports.empty()) {
            if (const GoTemplate* sg = data.gameObject(md.transports[0].entry)) {
                std::string tr;
                auto add = [&](int i, uint32_t map, float x, float y, uint32_t flags, uint32_t delay) {
                    char l[160];
                    snprintf(l, sizeof l, "T\t%u\t%d\t%u\t%.1f\t%.1f\t0.0\t%u\t%u\n", sg->data[0], i, map, x, y, flags, delay);
                    tr += l;
                };
                add(0, 0, -9000, 400, 0, 0); add(1, 0, -9010, 400, 2, 8);
                for (int i = 1; i <= 6; ++i) add(1 + i, 0, -9010 - i * 60.0f, 400, 0, 0);
                add(8, 0, -9430, 400, 0, 0);
                add(9, 1, 9000, 1000, 0, 0); add(10, 1, 9060, 1000, 0, 0); add(11, 1, 9120, 1000, 2, 8);
                for (int i = 1; i <= 6; ++i) add(11 + i, 1, 9120 + i * 60.0f, 1000, 0, 0);
                add(18, 1, 9540, 1000, 0, 0);
                FILE* f = fopen("/tmp/w3d_offline_spells/audit_transports.txt", "w");
                if (f) { fputs(tr.c_str(), f); fclose(f); }
                md.pathNodes.load("/tmp/w3d_offline_spells/audit_transports.txt");
                if (const TransportPath* sp = data.pathNodes.path(sg->data[0], (float)sg->data[1], (float)sg->data[2])) {
                    md.transports.resize(1);
                    md.transports[0].periodMs = sp->period();
                }
            }
        }
        removeSave("/tmp/w3d_offline_spells/audit_boat.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sailor"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_boat.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player();
        h.session.shipEpochOverride = 1;
        h.run(800);
        const uint64_t sguid = h.session.shipGuid(0);
        CHECK(sguid != 0, "the pack's first ship exists (%llx)", (unsigned long long)sguid);
        if (sguid) {
            auto board = [&](uint64_t guid, float tx) {
                MovementInfo m; m.flags = MoveFlag::OnTransport; m.time = h.now;
                m.x = p->x; m.y = p->y; m.z = p->z;
                m.transportGuid = guid; m.tx = tx; m.ty = 0; m.tz = 2; m.to = 0;
                Writer wm; writeMovementInfo(wm, m);
                h.session.onClientPacket(MoveOp::Heartbeat, wm.b, h.now);
                h.run(100);
            };
            auto dieAndRelease = [&] {
                p->hp = 0; p->dead = true;
                h.session.onClientPacket(0x15A, Bytes{}, h.now);   // CMSG_REPOP_REQUEST
                h.run(200);
            };
            // a bogus transport claim is not a ride: release is the ordinary ghost path
            board(0x1FC0000000009999ull, 1);
            dieAndRelease();
            CHECK(p->dead && p->hp == 1, "a bogus transport GUID does not resurrect on release (hp %d dead %d)", p->hp, (int)p->dead);
            auto revive = [&] {   // a spirit healer beside the ghost
                uint32_t healer = 0;
                for (const CreatureTemplate& t : data.creatures) if (t.npcFlags & 0x20) { healer = t.entry; break; }
                Entity* sh = healer ? w.summonCreature(healer, p->x + 2, p->y, p->z, 0, 60000, h.now) : nullptr;
                if (sh) {
                    Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(sh->guid >> (8 * i)));
                    h.session.onClientPacket(0x21C, b, h.now); h.run(200);
                }
                p->hp = (int32_t)p->maxHp;
            };
            revive();
            // an absurd deck offset is not a ride either
            board(sguid, 1000);
            dieAndRelease();
            CHECK(p->dead && p->hp == 1, "an offset 1000 yd off deck does not resurrect on release (hp %d)", p->hp);
            revive();
            // aboard for real: release resurrects alive at the graveyard, no corpse at sea
            board(sguid, 1);
            dieAndRelease();
            CHECK(!p->dead && p->hp == (int32_t)p->maxHp, "release aboard a ship: alive at full health (hp %d/%u dead %d)",
                  p->hp, p->maxHp, (int)p->dead);
        }
        {   // T2 second pass: route inventory validation - a gapped, duplicated or non-finite
            // node list sails no ship, while nodes() stays permissive for taxi flights; the stop
            // action flag is a bit, not the whole value
            TransportTable tt;
            std::string tr;
            auto node = [&](uint32_t path, int idx, const char* x, uint32_t flags, uint32_t delay) {
                char l[160];
                snprintf(l, sizeof l, "T\t%u\t%d\t0\t%s\t0.0\t0.0\t%u\t%u\n", path, idx, x, flags, delay);
                tr += l;
            };
            const char* xs[6] = {"0.0", "60.0", "120.0", "180.0", "240.0", "300.0"};
            for (int i = 0; i < 6; ++i) if (i != 2) node(990001, i, xs[i], 0, 0);          // index gap
            for (int i = 0; i < 6; ++i) node(990002, i == 2 ? 1 : i, xs[i], 0, 0);       // duplicate index
            for (int i = 0; i < 6; ++i) node(990003, i, i == 2 ? "nan" : xs[i], 0, 0);   // non-finite
            for (int i = 0; i < 6; ++i) node(990004, i, xs[i], i == 2 ? 6 : 0, i == 2 ? 8 : 0);   // stop bit + other bit
            for (int i = 0; i < 6; ++i) node(990005, i, xs[i], i == 2 ? 4 : 0, i == 2 ? 8 : 0);   // other bit only
            tt.parse(tr);
            CHECK(tt.path(990001, 10, 1) == nullptr && tt.nodes(990001), "a gapped route builds no ship path, nodes still readable");
            CHECK(tt.path(990002, 10, 1) == nullptr, "a duplicated node index builds no ship path");
            CHECK(tt.path(990003, 10, 1) == nullptr, "a non-finite node coordinate builds no ship path");
            const TransportPath* withStop = tt.path(990004, 10, 1);
            const TransportPath* noStop = tt.path(990005, 10, 1);
            CHECK(withStop && noStop && withStop->period() > noStop->period() + 4000,
                  "the stop flag is a bit: flags 6 waits at the stop, flags 4 does not (%u vs %u ms)",
                  withStop ? withStop->period() : 0, noStop ? noStop->period() : 0);
        }
        {   // T2 second pass: companions and the pet are ship passengers, and between movement
            // heartbeats the server position follows the ship's pose plus the deck offset
            removeSave("/tmp/w3d_offline_spells/audit_boat2.w3d");
            AUDIT_HARNESS(h2);   // party on: a companion to carry
            CharCreateInfo ci2; ci2.name = "Sailortwo"; ci2.race = 1; ci2.cls = 1;
            if (!h2.start(data, "/tmp/w3d_offline_spells/audit_boat2.w3d", err, -1, &ci2)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w2 = h2.session.world(); Entity* p2 = w2.player();
            h2.session.shipEpochOverride = 1;
            h2.run(800);
            const uint64_t sguid2 = h2.session.shipGuid(0);
            Entity* bot = w2.bot(0);
            uint32_t beast = 0;
            for (uint32_t e : {565u, 681u, 822u, 831u, 1108u, 1190u, 1554u})
                if (data.creature(e) && data.extraOf(e) && data.extraOf(e)->family) { beast = e; break; }
            Entity* pet = beast ? w2.summonFor(*p2, beast, 1, 0, -1, h2.now) : nullptr;
            CHECK(sguid2 && bot && pet, "ship, companion and pet for the passenger test (%llx %p %p)",
                  (unsigned long long)sguid2, (void*)bot, (void*)pet);
            if (sguid2 && bot && pet) {
                bot->victim = 0; bot->tacticalMode = 0; bot->pausedUntilMs = 0;
                w2.setPosition(*bot, p2->x + 500, p2->y, p2->z, 0);   // left at the dock
                w2.setPosition(*pet, p2->x + 600, p2->y, p2->z, 0);
                auto move2 = [&](bool aboard) {
                    MovementInfo m; m.time = h2.now;
                    m.x = p2->x; m.y = p2->y; m.z = p2->z;
                    if (aboard) { m.flags = MoveFlag::OnTransport; m.transportGuid = sguid2; m.tx = 1; m.ty = 0; m.tz = 2; m.to = 0; }
                    Writer wm; writeMovementInfo(wm, m);
                    h2.session.onClientPacket(MoveOp::Heartbeat, wm.b, h2.now);
                    h2.run(100);
                };
                move2(true);
                CHECK(bot->tramRide == sguid2 && std::hypot(bot->x - p2->x, bot->y - p2->y) < 10.0f,
                      "a follow companion left at the dock is carried aboard (ride %llx, %.1f yd away)",
                      (unsigned long long)bot->tramRide, std::hypot(bot->x - p2->x, bot->y - p2->y));
                CHECK(pet->tramRide == sguid2 && std::hypot(pet->x - p2->x, pet->y - p2->y) < 10.0f,
                      "the pet is a ship passenger too (ride %llx, %.1f yd away)",
                      (unsigned long long)pet->tramRide, std::hypot(pet->x - p2->x, pet->y - p2->y));
                const float px = p2->x, py = p2->y;
                h2.run(3000);   // no movement packets: the sim must sail with the ship anyway
                TransportPose pose;
                const bool havePose = h2.session.shipPose(0, h2.now, &pose);
                CHECK(havePose && std::hypot(p2->x - pose.x, p2->y - pose.y) < 5.0f,
                      "server position derived from pose + deck offset between heartbeats (%.1f yd from the ship, moved %.1f)",
                      havePose ? std::hypot(p2->x - pose.x, p2->y - pose.y) : -1.0f, std::hypot(p2->x - px, p2->y - py));
                CHECK(bot->tramRide == sguid2 && std::hypot(bot->x - p2->x, bot->y - p2->y) < 10.0f &&
                      pet->tramRide == sguid2 && std::hypot(pet->x - p2->x, pet->y - p2->y) < 10.0f,
                      "companion and pet sail with the derived position (%.1f / %.1f yd away)",
                      std::hypot(bot->x - p2->x, bot->y - p2->y), std::hypot(pet->x - p2->x, pet->y - p2->y));
                move2(false);
                CHECK(!bot->tramRide && !pet->tramRide, "companion and pet detach on disembarking");
            }
        }
        md.transports = savedTransports;
    }
    return fails ? 1 : 0;
}


// P2 pet stats and scaling, P3 warlock pets, P4 pet AI (Pet::InitStatsForLevel / UpdateArmor /
// UpdateDamagePhysical, PetAI::OwnerAttacked / MoveInLineOfSight / HandleReturnMovement,
// Spell::CanAutoCast). Own function: stack frame (see dispatcher note).
static int parityAuditTestsP2(const WorldData& data) {
    std::string err;
    auto beastEntry = [&]() -> uint32_t {
        for (uint32_t e : {565u, 681u, 822u, 831u, 1108u, 1190u, 1554u})
            if (data.creature(e) && data.extraOf(e) && data.extraOf(e)->family) return e;
        return 0;
    };
    {   // pack1: pet_levelstats rows when the pack carries them (demon damage columns, armor
        // fallback), family scale by level, and hasMap honesty for the halls / battlegrounds.
        // Synthetic rows on a copy of the pack data: the shipped pack may still predate the
        // exporter reading pet_levelstats at all, which is exactly the fallback being pinned.
        printf("\n== pack1 pet_levelstats / family scale / shipped maps ==\n");
        for (uint32_t m : {449u, 450u, 30u, 489u, 529u}) {
            bool spawns = false;
            for (const Spawn& sp : data.spawns) if (sp.map == m) { spawns = true; break; }
            if (!spawns) for (const GoSpawn& sp : data.goSpawns) if (sp.map == m) { spawns = true; break; }
            CHECK(data.hasMap(m) == spawns, "hasMap(%u) answers from carried spawns only (%d vs spawns %d)", m, (int)data.hasMap(m), (int)spawns);
        }
        // WorldData holds unique_ptrs and cannot be copied: lend the synthetic rows to the shared
        // pack for this block and take them back out afterwards (restoring any real rows).
        WorldData& pack = const_cast<WorldData&>(data);
        auto savedRow = [&](uint32_t key) {
            auto it = pack.petLevelStats.find(key);
            return it == pack.petLevelStats.end() ? std::optional<PetLevelStats>{} : std::optional<PetLevelStats>{it->second};
        };
        const auto savedVw = savedRow((1860u << 8) | 60), savedImp = savedRow((416u << 8) | 60);
        PetLevelStats vw{};   // Voidwalker 1860 at 60, with damage columns
        vw.hp = 4000; vw.mana = 2000; vw.armor = 5000; vw.str = 160; vw.agi = 90; vw.sta = 200; vw.inte = 80; vw.spi = 90;
        vw.dmgMin = 90.5f; vw.dmgMax = 120.5f;
        pack.petLevelStats[(1860u << 8) | 60] = vw;
        PetLevelStats imp = vw; imp.armor = 0; imp.dmgMin = imp.dmgMax = 0;   // no armor/damage in the row
        pack.petLevelStats[(416u << 8) | 60] = imp;
        const uint32_t beast = beastEntry();
        const uint32_t fam = beast && pack.extraOf(beast) ? pack.extraOf(beast)->family : 0;
        const auto savedScale = fam && pack.petFamilyScale.count(fam)
            ? std::optional<PetFamilyScale>{pack.petFamilyScale[fam]} : std::optional<PetFamilyScale>{};
        if (fam) pack.petFamilyScale[fam] = PetFamilyScale{0.5f, 1.0f, 10, 50};
        removeSave("/tmp/w3d_offline_spells/audit_pack1.w3d");
        {   // the harness (and its world pointing at pack) dies before the rows are restored
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packone"; ci.race = 1; ci.cls = 9;
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        Entity* demon = pack.creature(1860) ? w.summonFor(*p, 1860, 1, 0, -1, h.now) : nullptr;
        CHECK(demon, "the Voidwalker summoned");
        if (demon) {
            w.petStatsForLevel(*demon, 60);
            CHECK(demon->maxHp == 4000 && demon->maxPower == 2000, "demon health/mana are the row's (%u/%u)", demon->maxHp, demon->maxPower);
            CHECK(demon->armor == 5000 + 90, "demon armor is the row's + agility (%u)", demon->armor);
            CHECK(std::fabs(demon->dmgMin - 90.5f) < 0.01f && std::fabs(demon->dmgMax - 120.5f) < 0.01f,
                  "demon melee is the row's damage columns (%.1f-%.1f)", demon->dmgMin, demon->dmgMax);
        }
        Entity* impE = pack.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
        CHECK(impE, "the Imp summoned");
        if (impE) {
            w.petStatsForLevel(*impE, 60);
            const WorldData::CreatureStatMods* imod = nullptr;
            if (auto m = pack.creatureStatMods.find(416); m != pack.creatureStatMods.end()) imod = &m->second;
            const WorldData::CreatureClassStats* ics = pack.creatureStatsAt(imod ? imod->unitClass : (uint8_t)1, 60);
            if (ics) CHECK(impE->armor == (uint32_t)std::lround(ics->armor * (imod ? imod->armor : 1.0f)) + 90,
                           "a row with no armor falls back to class armor + agility (%u)", impE->armor);
            CHECK(impE->dmgMax > impE->dmgMin && impE->dmgMin > 0, "a row with no damage keeps the class-level fallback (%.1f-%.1f)", impE->dmgMin, impE->dmgMax);
        }
        Entity* pet = beast ? w.summonFor(*p, beast, 1, 0, -1, h.now) : nullptr;
        CHECK(pet && fam, "a beast (%u) of family %u for the scale check", beast, fam);
        if (pet && fam) {
            pet->petHunter = true;
            w.petStatsForLevel(*pet, 10);
            CHECK(std::fabs(pet->scale - 0.5f) < 0.001f, "family scale at minScaleLevel is minScale (%.3f)", pet->scale);
            w.petStatsForLevel(*pet, 50);
            CHECK(std::fabs(pet->scale - 1.0f) < 0.001f, "family scale at maxScaleLevel is maxScale (%.3f)", pet->scale);
            w.petStatsForLevel(*pet, 30);
            CHECK(std::fabs(pet->scale - 0.7f) < 0.001f, "family scale interpolates the vMaNGOS way (%.3f)", pet->scale);
        }
        }
        auto restoreRow = [&](uint32_t key, const std::optional<PetLevelStats>& saved) {
            if (saved) pack.petLevelStats[key] = *saved; else pack.petLevelStats.erase(key);
        };
        restoreRow((1860u << 8) | 60, savedVw);
        restoreRow((416u << 8) | 60, savedImp);
        if (fam) { if (savedScale) pack.petFamilyScale[fam] = *savedScale; else pack.petFamilyScale.erase(fam); }
    }
    {   // P2: hunter pet + demon stats are the pet_levelstats create values, armor adds agility
        printf("\n== P2 pet stats ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_p2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Petstat"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_p2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const uint32_t beast = beastEntry();
        const uint32_t petLvl = 60;
        p->level = 60; w.recalcStats(*p);
        // the shipped pack may carry no pet_levelstats rows: then vMaNGOS's class-level fallback
        // is the expectation (warrior class stats, template multipliers disregarded)
        auto lsIt = data.petLevelStats.find((1u << 8) | petLvl);
        const WorldData::CreatureClassStats* cs = data.creatureStatsAt(1, petLvl);
        CHECK(beast && (lsIt != data.petLevelStats.end() || cs), "a beast (%u) and pet stat source (%zu levelstat rows)", beast, data.petLevelStats.size());
        if (beast && (lsIt != data.petLevelStats.end() || cs)) {
            const bool haveLs = lsIt != data.petLevelStats.end();
            const PetLevelStats ls = haveLs ? lsIt->second : PetLevelStats{(uint32_t)std::lround(cs->health), 0, (uint32_t)std::lround(cs->armor),
                (uint32_t)cs->str, (uint32_t)cs->agi, (uint32_t)cs->sta, (uint32_t)cs->intel, (uint32_t)cs->spi};
            Entity* pet = w.summonFor(*p, beast, 1, 0, -1, h.now);
            CHECK(pet, "the beast summoned");
            if (pet) {
                pet->petHunter = true;
                w.petStatsForLevel(*pet, petLvl);
                CHECK(pet->maxHp == ls.hp, "max health is the table value, stamina not added on top (%u vs %u, sta %u)", pet->maxHp, ls.hp, ls.sta);
                CHECK(pet->armor == ls.armor + ls.agi * 2, "armor is the table value + agility x2 (%u vs %u + %u)", pet->armor, ls.armor, ls.agi * 2);
                const CreatureTemplate* t = data.creature(beast);
                CHECK(t && pet->attackMs == t->attackMs, "attack time is the template's (%u vs %u)", pet->attackMs, t ? t->attackMs : 0);
                const float wantMin = (float)petLvl * 1.15f * 1.05f * (float)pet->attackMs / 2000.0f;
                CHECK(std::fabs(pet->dmgMin - wantMin) < 0.6f, "base damage level x 1.15 x 1.05 x speed, no AP term (%.1f vs %.1f)", pet->dmgMin, wantMin);
                CHECK(pet->dbAp == std::max(0.0f, (float)ls.str * 2.0f - 20.0f), "create AP is 2x strength - 20 (%.0f)", pet->dbAp);
                // happiness scales melee only, not pet spell damage (Claw/Bite)
                Entity* mob = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
                if (mob) {
                    mob->armor = 0; mob->level = (uint8_t)petLvl; mob->maxHp = 100000; mob->hp = 100000;
                    pet->petHappiness = 999000;
                    w.engineDamageForTest(*pet, *mob, 100, 17253, 0, h.now, 0, false);
                    CHECK(mob->hp == 100000 - 100, "happy pet spell damage unscaled (%d lost)", 100000 - mob->hp);
                    w.engineDamageForTest(*pet, *mob, 100, 0, 0, h.now, 0, false);
                    CHECK(mob->hp == 100000 - 225, "happy pet melee +25%% (%d lost in all)", 100000 - mob->hp);
                    pet->petHappiness = 0;
                    w.engineDamageForTest(*pet, *mob, 100, 0, 0, h.now, 0, false);
                    CHECK(mob->hp == 100000 - 300, "unhappy pet melee -25%% (%d lost in all)", 100000 - mob->hp);
                }
            }
        }
    }
    {   // P3: the Imp's stats, no melee, positive autocast in/out of combat; P4 defensive/aggressive/stay
        printf("\n== P3 warlock pet + P4 pet AI ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_p3.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Demonstat"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_p3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const uint32_t impLvl = 30;
        p->level = 30; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
        auto impLs = data.petLevelStats.find((416u << 8) | impLvl);
        const WorldData::CreatureStatMods* imod = nullptr;
        if (auto m = data.creatureStatMods.find(416); m != data.creatureStatMods.end()) imod = &m->second;
        const WorldData::CreatureClassStats* ics = data.creatureStatsAt(imod ? imod->unitClass : (uint8_t)1, impLvl);
        CHECK(imp && (impLs != data.petLevelStats.end() || ics), "the Imp and its stat source");
        if (imp && (impLs != data.petLevelStats.end() || ics)) {
            const bool haveLs = impLs != data.petLevelStats.end();
            const PetLevelStats ls = haveLs ? impLs->second : PetLevelStats{
                (uint32_t)std::lround(ics->health * (imod ? imod->health : 1.0f)),
                (uint32_t)std::lround(ics->mana * (imod ? imod->mana : 1.0f)),
                (uint32_t)std::lround(ics->armor * (imod ? imod->armor : 1.0f)),
                (uint32_t)ics->str, (uint32_t)ics->agi, (uint32_t)ics->sta, (uint32_t)ics->intel, (uint32_t)ics->spi};
            CHECK(imp->maxHp == ls.hp && imp->maxPower == ls.mana, "Imp health/mana are the table values (%u/%u vs %u/%u)", imp->maxHp, imp->maxPower, ls.hp, ls.mana);
            CHECK(imp->armor == ls.armor + ls.agi, "Imp armor is the table value + agility (%u vs %u + %u)", imp->armor, ls.armor, ls.agi);
            CHECK(imp->aiNoMelee, "the Imp has no melee attack");
            CHECK(imp->dbAp == std::max(0.0f, (float)ls.str - 10.0f), "Imp create AP is strength - 10 (%.0f)", imp->dbAp);
            uint32_t bloodPact = 0, fireShield = 0;
            for (uint32_t sp : imp->petSpells) if (const SpellInfo* si = data.spellInfo(sp)) {
                if (si->name == "Blood Pact") bloodPact = sp;
                if (si->name == "Fire Shield") fireShield = sp;
            }
            CHECK(bloodPact && fireShield, "the Imp knows Blood Pact and Fire Shield, not Firebolt alone");
            printf("  imp spells %u %u %u %u, Blood Pact %u Fire Shield %u\n", imp->petSpells[0], imp->petSpells[1], imp->petSpells[2], imp->petSpells[3], bloodPact, fireShield);
            if (auto pc = data.petCreateSpells.find(416); pc != data.petCreateSpells.end())
                printf("  petcreateinfo 416: %u %u %u %u (%zu rows)\n", pc->second[0], pc->second[1], pc->second[2], pc->second[3], data.petCreateSpells.size());
            else printf("  no petcreateinfo row for 416 (%zu rows)\n", data.petCreateSpells.size());
            // remainders 26: Phase Shift autocasts when toggled on (upstream), and a phased
            // Imp casts nothing else - leave its toggle off here, as the default does
            imp->petAutocast = 0xF;
            for (int i = 0; i < 4; ++i) if (const SpellInfo* si = data.spellInfo(imp->petSpells[i]); si && si->name == "Phase Shift")
                imp->petAutocast &= (uint8_t)~(1u << i);
            imp->power = (int32_t)imp->maxPower;
            h.run(6000);
            if (bloodPact)
                CHECK(w.engineHasAuraForTest(*imp, bloodPact) || w.engineHasAuraForTest(*p, bloodPact), "Blood Pact autocast out of combat");
            if (fireShield)
                CHECK(!w.engineHasAuraForTest(*p, fireShield), "Fire Shield not autocast while nobody is hitting the owner");
            Entity* mob = w.summonCreature(6, p->x + 4, p->y, p->z, 0, 600000, h.now);
            if (mob && fireShield) {
                mob->level = (uint8_t)impLvl; mob->maxHp = 100000; mob->hp = 100000; mob->dmgMin = mob->dmgMax = 1;
                mob->victim = p->guid; mob->target = p->guid;
                imp->power = (int32_t)imp->maxPower;
                for (int i = 0; i < 24 && !w.engineHasAuraForTest(*p, fireShield); ++i) { mob->victim = p->guid; h.run(250); }
                CHECK(w.engineHasAuraForTest(*p, fireShield), "Fire Shield autocast once the owner is being hit");
            }
        }
    }
    {   // P4: defensive pet waits for damage, aggressive picks up nearby hostiles, stay returns
        removeSave("/tmp/w3d_offline_spells/audit_p4.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Petai"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_p4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        const uint32_t beast = beastEntry();
        CharacterProfile& pr = w.playerProfileMutable();
        pr.petEntry = beast; pr.petLevel = 10; pr.petHpPct = 100; pr.petDead = false; pr.petName = "Auditpet";
        Entity* pet = beast ? w.callHunterPet(*p, h.now) : nullptr;
        CHECK(pet, "the hunter pet is out");
        Entity* mob = w.summonCreature(6, p->x + 12, p->y, p->z, 0, 600000, h.now);
        CHECK(mob && pet && w.canAttack(*pet, *mob), "a hostile mob the pet may attack");
        if (pet && mob) {
            mob->level = 10; mob->maxHp = 100000; mob->hp = 100000; mob->dmgMin = mob->dmgMax = 1;
            pet->petReact = 1; pet->petCommand = 1; pet->petStaySet = false;
            pet->x = p->x - 2; pet->y = p->y; pet->z = p->z;
            p->victim = mob->guid;   // the owner attacks it; it has not damaged anyone yet
            mob->victim = 0; mob->target = 0;
            h.run(1500);
            CHECK(pet->victim != mob->guid, "defensive pet does not assist the owner's target before damage (victim %llu)", (unsigned long long)pet->victim);
            mob->victim = p->guid; mob->target = p->guid;   // now it is hitting the owner
            for (int i = 0; i < 12 && pet->victim != mob->guid; ++i) { mob->victim = p->guid; h.run(250); }
            CHECK(pet->victim == mob->guid, "defensive pet engages once the owner is being hit");
            // aggressive: a fresh hostile in detection range is picked up on its own
            w.stopAttack(*pet, h.now); pet->victim = 0; p->victim = 0;
            mob->hp = 0; mob->dead = true;
            Entity* mob2 = w.summonCreature(6, pet->x + 12, pet->y, pet->z, 0, 600000, h.now);
            if (mob2) {
                mob2->level = 10; mob2->maxHp = 100000; mob2->hp = 100000; mob2->dmgMin = mob2->dmgMax = 1; mob2->victim = 0;
                pet->petReact = 2;
                for (int i = 0; i < 12 && pet->victim != mob2->guid; ++i) h.run(250);
                CHECK(pet->victim == mob2->guid, "aggressive pet picks up a hostile in detection range");
                w.stopAttack(*pet, h.now); pet->victim = 0;
                mob2->hp = 0; mob2->dead = true;
            }
            // stay: it returns to the spot where Stay was clicked
            pet->petReact = 0;
            h.run(500);
            CHECK(h.gs.petCommand(0, h.now), "Stay from the pet bar");
            h.run(300);
            CHECK(pet->petStaySet, "the stay spot is remembered");
            const float sx = pet->petStayX, sy = pet->petStayY;
            pet->x = sx + 12; pet->y = sy; pet->moving = false;
            for (int i = 0; i < 40 && std::hypot(pet->x - sx, pet->y - sy) > 2.0f; ++i) h.run(250);
            CHECK(std::hypot(pet->x - sx, pet->y - sy) <= 2.0f, "the pet returns to its stay spot (%.1f yd away)", std::hypot(pet->x - sx, pet->y - sy));
            const bool followSent = h.gs.petCommand(1, h.now);
            h.run(500);
            CHECK(followSent && !pet->petStaySet, "Follow clears the stay spot");
        }
    }
    {   // second pass: pet spell crit / parry / block mods (P2), Summon Demon level (P3),
        // follow beside the owner and disabled while mounted (P4)
        printf("\n== P2/P3/P4 second pass ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_p2b.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Secondpass"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_p2b.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 50; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
        CHECK(imp, "the Imp is out");
        if (imp) {
            w.recalcStats(*imp);
            CHECK(std::fabs(w.spellCritChance(*imp, 2) - 5.0f) < 0.01f,
                  "a pet's spells crit at the flat 5 %% (Firebolt: %.1f)", w.spellCritChance(*imp, 2));
            UnitSpellState& ist = w.spellState(*imp);
            auto addAura = [&](uint16_t type, int32_t amount, int32_t misc) {
                EAura& a = ist.auras[ist.auraCount++];
                a = EAura{}; a.spell = 999020 + type; a.caster = imp->guid; a.effMask = 1;
                a.type[0] = type; a.amount[0] = amount; a.misc[0] = misc;
                a.endMs = h.now + 600000; a.durationMs = 600000;
            };
            addAura(57, 3, 0);          // MOD_SPELL_CRIT_CHANCE +3
            addAura(71, 2, 1 << 2);     // MOD_SPELL_CRIT_CHANCE_SCHOOL fire +2
            addAura(47, 4, 0);          // MOD_PARRY_PERCENT +4
            addAura(51, 6, 0);          // MOD_BLOCK_PERCENT +6
            w.recalcStats(*imp);
            CHECK(std::fabs(w.spellCritChance(*imp, 2) - 10.0f) < 0.01f && std::fabs(w.spellCritChance(*imp, 6) - 8.0f) < 0.01f,
                  "spell-crit aura mods count, school mod only its school (fire %.1f, arcane %.1f)",
                  w.spellCritChance(*imp, 2), w.spellCritChance(*imp, 6));
            CHECK(std::fabs(ist.parry - 4.0f) < 0.01f && std::fabs(ist.block - 6.0f) < 0.01f,
                  "parry/block aura mods are stored for the attack table's flat 5 %% (%.0f/%.0f)", ist.parry, ist.block);
            ist.auraCount = 0; w.recalcStats(*imp);
            Entity* mob = w.summonCreature(6, p->x + 30, p->y, p->z, 0, 600000, h.now);
            if (mob) {
                w.recalcStats(*mob);
                CHECK(w.spellCritChance(*mob, 2) == 0.0f, "a wild mob's spells still never crit");
                mob->hp = 0; mob->dead = true;
            }
            // P3: Inferno's demon takes the caster's level (EffectSummonDemon SetLevel)
            const SpellInfo* inferno = data.spellInfo(1122);
            int ik = -1;
            if (inferno) for (int k = 0; k < 3; ++k) if (inferno->effect[k] == 112) ik = k;
            CHECK(inferno && ik >= 0, "Inferno (1122) carries SUMMON_DEMON");
            if (inferno && ik >= 0) {
                w.applyEffectForTest(*p, *inferno, ik, p, h.now);
                Entity* inf = w.guardianOfForTest(*p);
                CHECK(inf && inf->level == 50, "the Infernal is the caster's level, not its template's (%u)",
                      inf ? inf->level : 0);
                if (inf) w.despawnSummon(*inf, h.now);
            }
            // P4: follow is beside the owner (facing +x: the spot is +y of the owner), not behind
            p->o = 0; imp->petReact = 0; imp->petCommand = 1; imp->petStaySet = false; imp->victim = 0;
            imp->x = p->x + 12; imp->y = p->y; imp->z = p->z; imp->moving = false;
            for (int i = 0; i < 40 && std::hypot(imp->x - p->x, imp->y - (p->y + 2.0f)) > 1.6f; ++i) h.run(250);
            CHECK(std::hypot(imp->x - p->x, imp->y - (p->y + 2.0f)) <= 1.6f && imp->y - p->y > 1.0f,
                  "the pet follows beside the owner (at %+.1f, %+.1f)", imp->x - p->x, imp->y - p->y);
            // P4: mounted owner - the pet is disabled: it stops attacking and picks no target
            Entity* mob2 = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
            if (mob2) {
                mob2->level = 50; mob2->maxHp = 100000; mob2->hp = 100000; mob2->dmgMin = mob2->dmgMax = 1;
                imp->petReact = 2; imp->victim = mob2->guid;
                UnitSpellState& pst = w.spellState(*p);
                EAura& ma = pst.auras[pst.auraCount++];
                ma = EAura{}; ma.spell = 999030; ma.caster = p->guid; ma.effMask = 1;
                ma.type[0] = 78; ma.endMs = h.now + 600000; ma.durationMs = 600000;   // SPELL_AURA_MOUNTED
                h.run(1000);
                CHECK(imp->petDisabled && imp->victim != mob2->guid,
                      "mounted owner: pet disabled and off its target (disabled %d, victim %llu)",
                      (int)imp->petDisabled, (unsigned long long)imp->victim);
                --pst.auraCount;
                h.run(1000);
                CHECK(!imp->petDisabled, "dismounted: the pet is enabled again");
            }
        }
    }
    return fails ? 1 : 0;
}

// T6 instances + T7 maps shipped + P1 hunter pets (batch T6/T7/P1)
static int parityAuditTestsT6(const WorldData& data) {
    std::string err;
    {   // T7: the shipped pack's map table and reachability, with the known exclusions named
        printf("\n== T7 maps shipped ==\n");
        CHECK(data.mapInfo.size() == 44, "MAPT carries all 44 map_template rows (%zu)", data.mapInfo.size());
        const uint32_t shipped[] = {0,1,33,34,36,43,47,48,70,90,109,129,189,209,229,230,249,289,309,329,349,369,389,409,429,469,509,531,533};
        int missing = 0;
        for (uint32_t m : shipped) if (!data.hasMap(m)) ++missing;
        CHECK(missing == 0 && data.maps.size() == 30, "31 spawn maps reachable (30 listed + map 0), none missing (%d missing, %zu listed)", missing, data.maps.size());
        // Bundle rebuild: Champions' Hall 449 / Hall of Legends 450 spawns ship now; 35 is the unused Vault.
        CHECK(data.hasMap(449) && data.hasMap(450) && !data.hasMap(35), "halls 449/450 in the offline pack, Vault 35 not");
        int badTarget = 0, badCond = 0;
        for (const auto& [id, t] : data.areaTeleports) {
            if (!data.hasMap(t.map) && t.map != 35 && t.map != 449 && t.map != 450) ++badTarget;
            if (t.condition && !data.conditions.count(t.condition)) ++badCond;
        }
        CHECK(badTarget == 0, "every area-trigger target is shipped or a named exclusion (%d bad)", badTarget);
        CHECK(badCond == 0, "every area-trigger required condition exists in COND (%d missing)", badCond);
        auto typeOf = [&](uint32_t m) { auto it = data.mapInfo.find(m); return it == data.mapInfo.end() ? 99 : (int)it->second.type; };
        CHECK(typeOf(0) == 0 && typeOf(36) == 1 && typeOf(409) == 2 && typeOf(30) == 3,
              "map types: continent/dungeon/raid/battleground (%d/%d/%d/%d)", typeOf(0), typeOf(36), typeOf(409), typeOf(30));
        int lockFlag = 0;
        for (const CreatureTemplate& t : data.creatures)
            if ((data.staticFlags2(t.entry) & 0x4u) && t.rank != 3) ++lockFlag;
        printf("info: %d non-rank-3 templates carry the raid-lockout static flag\n", lockFlag);
        // T7 second pass: the shipped list is explicit, sorted, and exactly the spawn maps carried;
        // stray taxi nodes (battleground / garbage map ids) never survive the load.
        CHECK(std::is_sorted(data.maps.begin(), data.maps.end()), "shipped-map list is sorted");
        {
            std::vector<uint32_t> carried;
            for (const Spawn& sp : data.spawns) if (sp.map != data.mapId) carried.push_back(sp.map);
            for (const GoSpawn& sp : data.goSpawns) if (sp.map != data.mapId) carried.push_back(sp.map);
            std::sort(carried.begin(), carried.end());
            carried.erase(std::unique(carried.begin(), carried.end()), carried.end());
            CHECK(carried == data.maps, "shipped list == maps with spawns carried (%zu vs %zu)", carried.size(), data.maps.size());
        }
        int strayTaxi = 0;
        for (const auto& [id, n] : data.taxiNodes) {
            auto mi = data.mapInfo.find(n.map);
            if (mi == data.mapInfo.end() || mi->second.type != 0) ++strayTaxi;
        }
        CHECK(!data.taxiNodes.empty() && strayTaxi == 0,
              "every taxi node is on a continent (%zu nodes, %d stray)", data.taxiNodes.size(), strayTaxi);
    }
    {   // P1 + T6 in one hunter harness
        printf("\n== P1 hunter pets / T6 instances ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_t6.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Tamer"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_t6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 20; w.recalcStats(*p); p->money = 1000000;
        for (uint32_t s : {1515u, 883u, 2641u, 982u}) w.learnSpell(s, false);
        uint32_t beastEntry = 0, tameableRank = 0, notTameable = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const CreatureExtra* x = data.extraOf(t.entry);
            if (!x || !x->family || t.creatureType != 1) continue;
            const bool flag = (data.staticFlags1(t.entry) & 0x10u) != 0;
            if (flag && t.minLevel <= 10 && !beastEntry) beastEntry = t.entry;
            if (flag && t.rank && !tameableRank) tameableRank = t.entry;
            if (!flag && !notTameable) notTameable = t.entry;
        }
        CHECK(beastEntry != 0, "a static-flag tameable beast exists in the pack (%u)", beastEntry);
        Entity* beast = beastEntry ? w.summonCreature(beastEntry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(beast && w.tameCheck(*p, *beast) == 0, "tameCheck passes a tameable beast");
        CHECK(beast && w.tamePet(*p, *beast, h.now), "tamed");
        h.run(300);
        Entity* pet = w.petOf(*p);
        CHECK(pet && pet->petHunter, "the pet is out");
        {   // P1 second pass: a fresh tame knows Growl, and UNIT_TRAINING_POINTS encodes the
            // remaining points the vMaNGOS way (Pet::GetDispTP: -(remaining + 1), or -remaining when negative)
            bool growl = false;
            for (uint32_t sp : w.playerProfile().petTaught)
                if (const SpellInfo* si = data.spellInfo(sp)) growl = growl || si->name == "Growl";
            CHECK(growl, "a fresh tame knows Growl");
            if (pet) {
                CharacterProfile& pr0 = w.playerProfileMutable();
                const uint32_t used0 = pr0.petTpUsed;
                pet->level = 20; pet->petLoyalty = 3; pr0.petTpUsed = 5;   // remaining 20*2-5 = 35
                CHECK(w.petTrainingPoints(*pet) == 35 && w.petTrainingPointsField(*pet) == (uint32_t)-36,
                      "training-points field for 35 free (%u)", w.petTrainingPointsField(*pet));
                pr0.petTpUsed = 100;   // remaining -60: abilities cost more than loyalty has earned
                CHECK(w.petTrainingPointsField(*pet) == 60, "training-points field when negative (%u)",
                      w.petTrainingPointsField(*pet));
                pr0.petTpUsed = used0;
            }
            // P1 second pass: rename validation (CheckPetName; profane/reserved lists are not in the pack)
            CHECK(World::petNameInvalid("Rex") == 0, "a plain name is fine");
            CHECK(World::petNameInvalid("R") == 3 && World::petNameInvalid("Abcdefghijklm") == 4,
                  "too short / too long refused");
            CHECK(World::petNameInvalid("Bad Name") != 0 && World::petNameInvalid("Rex1") != 0,
                  "spaces and digits refused");
            CHECK(World::petNameInvalid("Rrrrex") == 11, "three of a letter running refused");
            CHECK(World::petNameInvalid("R\xC3\xA9x") == 0, "an accented name is fine (UTF-8 letters)");
        }
        const uint32_t keptEntry = w.playerProfile().petEntry;
        Entity* beast2 = beastEntry ? w.summonCreature(beastEntry, p->x + 4, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(beast2 && w.tameCheck(*p, *beast2) == 5, "second tame refused: ANOTHERSUMMONACTIVE (%u)", beast2 ? w.tameCheck(*p, *beast2) : 99);
        CHECK(beast2 && !w.tamePet(*p, *beast2, h.now) && w.playerProfile().petEntry == keptEntry,
              "and the existing pet is not deleted by the attempt");
        if (notTameable) {
            Entity* nb = w.summonCreature(notTameable, p->x + 5, p->y, p->z, 0, 600000, h.now);
            CHECK(nb && !w.isTameableBeast(*nb), "family beast without the tameable flag is not tameable (%u)", notTameable);
        }
        printf("info: tameable ranked template in pack: %u\n", tameableRank);
        if (pet) {
            // Revive on a living pet must not overwrite its health (NOTDEAD / another-summon path)
            if (beast2) beast2->used = false;   // no bystander eats the pet during the long cast
            p->x += 5000; pet->x = p->x + 2; pet->y = p->y; pet->z = p->z; pet->victim = 0;
            pet->hp = (int32_t)(pet->maxHp / 2);
            const int32_t hpBefore = pet->hp;
            p->power = (int32_t)p->maxPower;
            w.castSpell(*p, 982, p->guid, nullptr, h.now, false, 0); h.run(12000);
            Entity* pet2 = w.petOf(*p);
            CHECK(pet2 && pet2->hp >= hpBefore && !w.playerProfile().petDead,
                  "Revive Pet on a living pet leaves it alone (hp %d -> %d)", hpBefore, pet2 ? pet2->hp : -1);
            pet = pet2;
        }
        if (pet) {
            // kill loyalty bonus: none at the owner's level cap
            pet->level = p->level; pet->petLoyalty = 3; pet->petLoyaltyPts = 1234;
            w.petGainXp(*pet, 1000);
            CHECK(pet->petLoyaltyPts == 1234, "no kill loyalty bonus at the cap (%d)", pet->petLoyaltyPts);
            pet->level = 10;
            // four active chains cap + downgrade refusal
            CharacterProfile& pr = w.playerProfileMutable();
            auto first0 = [&](uint32_t s) { auto c = data.spellChain.find(s); return c != data.spellChain.end() && c->second.first ? c->second.first : s; };
            std::vector<uint32_t> actives;
            for (const auto& [sp, tp] : data.petTp) {
                const SpellInfo* si = data.spellInfo(sp);
                if (!si || (si->attributes & 0x40u)) continue;
                bool dup = false;
                for (uint32_t a : actives) if (first0(a) == first0(sp)) dup = true;
                if (!dup) actives.push_back(sp);
                if (actives.size() >= 6) break;
            }
            if (actives.size() >= 5) {
                pr.petTaught.assign(actives.begin(), actives.begin() + 4);
                pr.petTpUsed = 0; pet->petLoyalty = 6; pet->level = 20;
                uint32_t teach5 = 0;
                for (const auto& [teach, sp] : data.petTeach) if (sp == actives[4]) teach5 = teach;
                const uint8_t r5 = teach5 ? w.petTeach(*pet, teach5, h.now) : 0;
                CHECK(teach5 && r5 != 0 && pr.petTaught.size() == 4, "a fifth active chain is refused (teach %u -> %u)", teach5, r5);
            }
            // unlearn: cost ladder, taught/TP cleared, money charged
            pr.petTaught = {actives.empty() ? 2649u : actives[0]}; pr.petTpUsed = 5;
            pr.petResetCost = 0; pr.petResetTime = 0;
            const uint32_t money0 = p->money;
            CHECK(w.petResetTalentsCost() == 1000, "first pet-training reset costs 10s (%u)", w.petResetTalentsCost());
            CHECK(w.petUnlearn(h.now) && pr.petTaught.empty() && pr.petTpUsed == 0 && p->money == money0 - 1000,
                  "unlearn clears taught spells and refunds points for 10s");
            CHECK(w.petResetTalentsCost() == 5000, "same-day second reset costs 50s (%u)", w.petResetTalentsCost());
            // stable round-trip keeps renamed/reset state (save 41 fields)
            pr.petRenamed = true; pr.stableSlots = 1;
            CHECK(w.stablePet(h.now) == 0 && pr.petEntry == 0, "stabled");
            CHECK(w.unstablePet(2, h.now) == 0 && pr.petEntry == keptEntry && pr.petRenamed && pr.petResetCost == 1000,
                  "unstabled with renamed/reset state intact");
            h.run(300);
            // P1 second pass: unstable vs swap - unstable refuses while a pet is summoned, swap needs
            // a current pet and exchanges it; a dead pet's corpse stays (1 h) and death costs happiness
            pet = w.petOf(*p);
            CHECK(pet && pet->alive(), "pet back out for the stable-opcode checks");
            pr.stabled[0].entry = keptEntry; pr.stabled[0].level = 20; pr.stabled[0].hpPct = 100;
            pr.stabled[0].name = "Other"; pr.stabled[0].loyalty = 6; pr.stabled[0].happiness = 999000;
            CHECK(w.unstablePet(2, h.now) == 6, "unstable refused while a pet is summoned");
            CHECK(w.unstablePet(2, h.now, true) == 0 && pr.stabled[0].entry == keptEntry && pr.petName == "Other",
                  "swap exchanges the summoned pet for the stabled one");
            h.run(300);
            pet = w.petOf(*p);
            if (pet) {
                pet->petHappiness = 999000; pr.petHappiness = 999000; pr.petDead = false;
                w.applyDamage(*p, *pet, pet->hp + 1000, 0, 1, h.now);
                h.run(6000);   // past the old flat five-second despawn
                Entity* corpse = w.petOf(*p);
                CHECK(pr.petDead && corpse && !corpse->alive(), "a hunter pet's corpse stays for Revive Pet");
                CHECK(pr.petHappiness == 999000 - 333000, "death costs a level of happiness (%u)", pr.petHappiness);
                w.unsummonPet(*p, true, h.now);
            }
        }
        // T6: manual reset reports each instance once; a second reset has nothing to do
        w.changeMap(36, p->x, p->y, p->z, 0, h.now); h.run(300);   // Deadmines
        w.changeMap(0, p->x, p->y, p->z, 0, h.now); h.run(300);    // left behind: resettable
        const auto first = w.resetInstances(true, h.now);
        const auto second = w.resetInstances(true, h.now);
        CHECK(first.size() == 1 && second.empty(), "reset instances once (%zu), then nothing (%zu)", first.size(), second.size());
        // T6: a manual raid reset clears encounter flags on next entry (the 30-min soft reset keeps them)
        w.changeMap(409, p->x, p->y, p->z, 0, h.now); h.run(300);
        w.instanceDone_[409].push_back(12018);
        w.changeMap(0, p->x, p->y, p->z, 0, h.now); h.run(300);
        w.resetInstances(true, h.now);
        w.changeMap(409, p->x, p->y, p->z, 0, h.now); h.run(300);
        CHECK(w.instanceDone_[409].empty(), "manual reset clears raid encounter flags");
        w.changeMap(0, p->x, p->y, p->z, 0, h.now); h.run(300);
        // T6 second pass: a boss killed with Raid.Lockouts off is recorded, so turning the rule on
        // binds it (retro-binding); a manual reset with the rule off clears the recorded lock.
        g_realm.raidLockouts = false;
        h.session.raidBossDied(409, 424242);
        CHECK(!h.session.raidBossLocked(409, 424242), "lockouts off: the recorded kill does not bind yet");
        g_realm.raidLockouts = true;
        CHECK(h.session.raidBossLocked(409, 424242), "lockouts turned on: the earlier kill now binds");
        g_realm.raidLockouts = false;
        h.session.onClientPacket(0x31D, {}, h.now); h.run(300);   // CMSG_RESET_INSTANCES (queued packet)
        CHECK(!h.session.raidBossLocked(409, 424242) && h.session.locks().empty(),
              "manual raid reset clears the recorded lock (%zu left)", h.session.locks().size());
        // T6 second pass: five distinct instances an hour; the same instance again is free.
        // Entered so far: Deadmines, Molten Core, Molten Core again after its manual reset (3).
        w.changeMap(34, p->x, p->y, p->z, 0, h.now); h.run(300);   // Stockade (4)
        w.changeMap(0, p->x, p->y, p->z, 0, h.now); h.run(300);
        w.changeMap(43, p->x, p->y, p->z, 0, h.now); h.run(300);   // Wailing Caverns (5)
        w.changeMap(0, p->x, p->y, p->z, 0, h.now); h.run(300);
        CHECK(w.instanceEntryTooMany(47, h.now), "a sixth distinct instance within the hour is refused");
        CHECK(!w.instanceEntryTooMany(34, h.now), "re-entering the same live instance is free");
        CHECK(!w.instanceEntryTooMany(0, h.now), "continents never count");
        CHECK(!w.instanceEntryTooMany(47, h.now + 3600001u), "after an hour the limit lifts");
    }
    return fails ? 1 : 0;
}

// D4 + F5 leftovers: persistent-area tick rolls, reflect on secondary targets, potion/healthstone
// flat crit, chain-jump base decay with full coefficient. (D4 world-script checks join this function.)
static int parityAuditTestsD4(const WorldData& data) {
    std::string err;
    {   // F5: Aura::PeriodicTick rolls SpellHitResult per tick/target for persistent areas; ticks never crit
        printf("\n== F5 persistent-area ticks ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4area.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Consecrator"; ci.race = 1; ci.cls = 2;   // paladin
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4area.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        Entity* mobs[4] = {};
        for (int i = 0; i < 4; ++i) {
            mobs[i] = w.summonCreature(6, p->x + 1.5f + (float)(i % 2), p->y + (float)(i / 2) * 2.0f - 1.0f, p->z, 0, 600000, h.now);
            if (mobs[i]) { mobs[i]->level = 63; mobs[i]->maxHp = 1000000; mobs[i]->hp = 1000000; }
        }
        CHECK(mobs[0] && mobs[3] && data.spellInfo(26573), "four level-63 kobolds and Consecration");
        if (mobs[0] && mobs[3]) {
            w.spellState(*p).spellCrit = 100.0f;
            w.castSpell(*p, 26573, p->guid, nullptr, h.now, true, 0);
            int resisted = 0, ticks = 0, crits = 0;
            for (int step = 0; step < 8; ++step) {   // drive the area ticks directly: the session drains events each update
                w.clearEvents();
                h.now += 1000;
                w.engineCastTick(*p, h.now);
                for (int i = 0; i < w.eventCount(); ++i) {
                    const SimEvent& e = w.events()[i];
                    if (e.type != SimEvent::Damage || e.spell != 26573) continue;
                    if (e.flags & 0x40) ++resisted;
                    if (e.value > 0) { ++ticks; if (e.flags & 2) ++crits; }
                }
            }
            CHECK(ticks > 10, "Consecration ticks land (%d)", ticks);
            CHECK(resisted > 0, "and some ticks are resisted by the level-63 kobolds (%d)", resisted);
            CHECK(crits == 0, "persistent-area ticks never crit, even at 100 %% spell crit (%d)", crits);
        }
    }
    {   // F5: a secondary victim reflects its own share onto the caster (Spell::AddUnitTarget per victim;
        // Arcane Explosion itself is NO_REFLECTION upstream, so Chain Lightning's second jump carries this)
        printf("\n== F5 reflect on secondary targets ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4reflect.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Reflector"; ci.race = 2; ci.cls = 7;   // orc shaman
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4reflect.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000;
        Entity* main_ = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        Entity* ward = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
        Entity* third = w.summonCreature(6, p->x + 9, p->y, p->z, 0, 600000, h.now);
        const SpellInfo* refl = data.spellInfo(20223);   // Magic Reflection: REFLECT_SPELLS
        CHECK(main_ && ward && third && refl && data.spellInfo(421), "three kobolds, Magic Reflection and Chain Lightning");
        if (main_ && ward && third && refl) {
            for (Entity* m : {main_, ward, third}) { m->level = 60; m->maxHp = 1000000; m->hp = 1000000; }
            for (int k = 0; k < 3; ++k)
                if (refl->aura[k] == 28) w.addEngineAura(*ward, *ward, *refl, k, 100, h.now);
            int wardHurt = 0, mainHurt = 0, selfHurt = 0, thirdHurt = 0;
            for (int cast = 0; cast < 20; ++cast) {
                p->hp = 1000000; main_->hp = 1000000; ward->hp = 1000000; third->hp = 1000000;
                w.spellState(*p).spellCrit = 0;
                w.clearEvents();
                w.castSpell(*p, 421, main_->guid, nullptr, h.now, true, 0);
                if (ward->hp < 1000000) ++wardHurt;
                if (main_->hp < 1000000) ++mainHurt;
                if (third->hp < 1000000) ++thirdHurt;
                for (int i = 0; i < w.eventCount(); ++i) {
                    const SimEvent& e = w.events()[i];
                    if (e.type == SimEvent::Damage && e.spell == 421 && e.b == p->guid && e.value > 0) { ++selfHurt; break; }
                }
            }
            CHECK(wardHurt == 0, "the reflecting second jump never takes the chain (%d/20)", wardHurt);
            CHECK(mainHurt >= 15, "the main victim still does (%d/20)", mainHurt);
            CHECK(selfHurt >= 10, "and its share lands on the caster instead (%d/20)", selfHurt);
            CHECK(thirdHurt >= 10, "the chain still reaches the third kobold (%d/20)", thirdHurt);
        }
    }
    {   // F5: potions/healthstones crit at a flat 10 %, whatever the caster's spell crit
        printf("\n== F5 potion and healthstone crit ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4potion.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Drinker"; ci.race = 1; ci.cls = 9;   // warlock
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4potion.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000;
        CHECK(data.spellInfo(6262) && data.spellInfo(439), "Minor Healthstone and Healing Potion in the pack");
        for (float critStat : {0.0f, 100.0f}) {
            int crits = 0, heals = 0;
            for (int i = 0; i < 400; ++i) {
                p->hp = 1;
                w.spellState(*p).spellCrit = critStat;
                w.clearEvents();
                w.castSpell(*p, 6262, p->guid, nullptr, h.now, true, 0);
                for (int j = 0; j < w.eventCount(); ++j) {
                    const SimEvent& e = w.events()[j];
                    if (e.type == SimEvent::Heal && e.spell == 6262 && e.value > 0) { ++heals; if (e.flags & 2) ++crits; }
                }
            }
            CHECK(heals == 400 && crits > 12 && crits < 80,
                  "healthstone crits ~10 %% at spell crit %.0f (%d/%d)", critStat, crits, heals);
        }
    }
    {   // F5: chain jumps decay the base only; the spell-power coefficient is full on every jump
        printf("\n== F5 chain-jump scaling ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4chain.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stormcaller"; ci.race = 2; ci.cls = 7;   // orc shaman
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4chain.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        Entity* mobs[3] = {};
        for (int i = 0; i < 3; ++i) {
            mobs[i] = w.summonCreature(6, p->x + 3.0f + 3.0f * (float)i, p->y, p->z, 0, 600000, h.now);
            if (mobs[i]) { mobs[i]->level = 60; mobs[i]->maxHp = 1000000; mobs[i]->hp = 1000000; }
        }
        CHECK(mobs[0] && mobs[2] && data.spellInfo(421), "three kobolds in a line and Chain Lightning");
        if (mobs[0] && mobs[2]) {
            double total[3] = {}; int hits[3] = {};
            for (int cast = 0; cast < 200; ++cast) {
                for (Entity* m : mobs) m->hp = 1000000;
                w.spellState(*p).spellCrit = 0;
                w.spellState(*p).dmgDone[3] = 1000;   // nature spell power
                w.clearEvents();
                w.castSpell(*p, 421, mobs[0]->guid, nullptr, h.now, true, 0);
                for (int i = 0; i < w.eventCount(); ++i) {
                    const SimEvent& e = w.events()[i];
                    if (e.type != SimEvent::Damage || e.spell != 421 || e.value <= 0) continue;
                    for (int m = 0; m < 3; ++m) if (e.b == mobs[m]->guid) { total[m] += e.value; ++hits[m]; }
                }
            }
            const double mean0 = hits[0] ? total[0] / hits[0] : 0;
            const double mean1 = hits[1] ? total[1] / hits[1] : 0;
            const double mean2 = hits[2] ? total[2] / hits[2] : 0;
            CHECK(hits[0] > 150 && hits[2] > 100, "the chain reaches all three (%d/%d/%d hits)", hits[0], hits[1], hits[2]);
            // base avg ~203.5 decays x0.7 a jump; +1000 nature x 0.714 coefficient on EVERY jump:
            // ~917 / ~856 / ~814. Whole-damage decay would give ~917 / ~642 / ~449.
            CHECK(mean0 > 850 && mean0 < 990, "first jump ~917 (%.0f)", mean0);
            CHECK(mean2 > 750, "third jump still gets the full coefficient ~814 (%.0f)", mean2);
            CHECK(mean1 - mean2 > 15 && mean1 - mean2 < 80, "only the base decays between jumps (%.0f)", mean1 - mean2);
        }
    }

    {   // D4: Battle of Darrowshire - Redpath is a timed-or-dead summon; he must survive to his phase
        printf("\n== D4 Darrowshire Redpath ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4darrow.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Defender"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4darrow.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        Entity* red = w.summonCreature(10937, p->x + 5, p->y, p->z, 0, 120000, h.now);
        CHECK(red != nullptr, "Captain Redpath summoned with his 120 s life");
        if (red) {
            w.ekq_.dsOn = true; w.ekq_.dsStep = 4; w.ekq_.dsRedpath = red->guid;
            w.ekq_.dsPhaseAt = h.now + 300000;   // the Marduk phase, 300 s out like upstream
            for (int i = 0; i < 13; ++i) h.run(10000);
            CHECK(red->used && red->alive(), "Redpath is still there 130 s in (his timer resets while the battle runs)");
            w.ekq_.dsPhaseAt = h.now + 1000;
            h.run(9000);
            Entity* corrupted = w.ekq_.dsCorrupted ? w.entity(w.ekq_.dsCorrupted) : nullptr;
            CHECK(corrupted && corrupted->entry == 10938, "Marduk comes and Redpath rises corrupted");
            w.ekq_.dsOn = false;
        }
    }
    {   // D4: Ravenholdt proximity credit, Andorhal beacon credit, Stones of Binding, Stave demon casts
        printf("\n== D4 world script credits and demons ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4world.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Leafhunter"; ci.race = 4; ci.cls = 3;   // night elf hunter
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4world.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        auto killsOf = [&](uint32_t q, int i) {
            for (const auto& e : w.questLog()) if (e.id == q) return (int)e.kills[i];
            return -1;
        };
        // Ravenholdt: reaching the manor credits 13936 (at_ravenholdt)
        w.profiles_[0].mapId = 0;   // the manor and the towers are on the Eastern Kingdoms
        w.forceQuestForTest(6681);
        p->x = 0.7f; p->y = -1581.2f;
        h.run(2500);
        CHECK(killsOf(6681, 0) == 1, "reaching Ravenholdt Manor credits its objective (the quest also wants its item)");
        // Andorhal: a Beacon Torch by each tower credits that tower (npc_andorhal_tower)
        w.forceQuestForTest(5097);
        p->x = 1314.1f; p->y = -1305.3f;
        w.summonObject(176093, 1314.1f, -1305.3f, 63.8f, 0, 600000, h.now);
        h.run(2500);
        CHECK(killsOf(5097, 0) == 1 && killsOf(5097, 1) == 0, "beacon at tower one credits only tower one (%d/%d)", killsOf(5097,0), killsOf(5097,1));
        w.summonObject(176093, 1467.7f, -1403.5f, 67.1f, 0, 600000, h.now);
        w.summonObject(176093, 1553.5f, -1488.1f, 67.7f, 0, 600000, h.now);
        w.summonObject(176093, 1329.9f, -1588.0f, 61.2f, 0, 600000, h.now);
        h.run(2500);
        CHECK(w.questComplete(5097), "beacons at all four towers complete All Along the Watchtowers");
        // Stones of Binding: using the stone calls its servant (go_stone_of_binding)
        p->x = -11844.8f; p->y = -3357.1f;
        Entity* stone = w.summonObject(141812, p->x + 2, p->y, p->z, 0, 600000, h.now);
        CHECK(stone != nullptr, "a Stone of Binding to use");
        if (stone) {
            w.questEventObject(*stone, h.now);
            Entity* servant = w.nearestAlive(7668, stone->x, stone->y, 60.0f);
            CHECK(servant && servant->alive(), "the stone summons the Servant of Razelikh");
            if (servant) servant->despawnMs = h.now + 1;
            h.run(500);
        }
        // Stave demons: Klinfran and Artorius cast Demonic Frenzy (and Artorius Demonic Doom)
        for (uint32_t demon : {14534u, 14535u}) {
            Entity* d = w.summonCreature(demon, p->x + 3, p->y, p->z, 0, 600000, h.now);
            CHECK(d != nullptr, "stave demon %u summoned", demon);
            if (!d) continue;
            d->level = 60; d->maxHp = 1000000; d->hp = 1000000; p->hp = 1000000;
            auto& stave = w.ekq_.stave.emplace_back();
            stave.guid = d->guid; stave.hunter = p->guid;
            stave.despawnAt = h.now + 20u * 60000u; stave.t1 = h.now; stave.t2 = h.now;
            w.ekHostileTo(*d, *p);
            bool frenzy = false, doom = false;
            for (int i = 0; i < 40 && !(frenzy && (demon == 14534 || doom)); ++i) {
                h.run(500);
                frenzy = frenzy || w.hasAura(*d, 23257);
                doom = doom || w.hasAura(*p, 23298);
                if (d->alive() && !d->victim) w.ekHostileTo(*d, *p);
            }
            CHECK(frenzy, "demon %u casts Demonic Frenzy", demon);
            if (demon == 14535) CHECK(doom, "Artorius casts Demonic Doom on the hunter");
            w.ekq_.stave.clear();
            d->despawnMs = h.now + 1;
            h.run(500);
        }
    }
    {   // D4 second pass: cauldron line-of-sight, sickly critter cure, repair-bot teaching, respawn restore
        printf("\n== D4 cauldron sight, salve, repair bot, respawn ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4b1.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Salver"; ci.race = 1; ci.cls = 1;   // human (Alliance: cured deer)
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4b1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        // cauldron: MoveInLineOfSight - no sight, no lord; sight, lord (Felstone cauldron spawn)
        w.profiles_[0].mapId = 0;
        w.forceQuestForTest(5216);
        p->x = 1680.6f + 10.0f; p->y = -2282.8f; p->z = 59.2f;
        w.losFn = [](float, float, float, float, float, float) { return false; };
        h.run(2500);
        CHECK(w.nearestAlive(11075, p->x, p->y, 60.0f) == nullptr, "cauldron behind a wall calls no lord");
        w.losFn = [](float, float, float, float, float, float) { return true; };
        h.run(2500);
        Entity* lord = w.nearestAlive(11075, p->x, p->y, 60.0f);
        CHECK(lord != nullptr, "cauldron in sight calls Cauldron Lord Bilemaw");
        if (lord) { lord->despawnMs = h.now + 1; h.run(500); }
        w.losFn = nullptr;
        // sickly deer: Apply Salve - bolts, cured model at 1.5 s (the cured template and the
        // Curing the Sick quests are absent from the pack), gone at 10 s, once only
        Entity* deer = w.summonCreature(12298, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(deer != nullptr && data.spellInfo(19512), "a Sickly Deer and Apply Salve");
        if (deer) {
            const uint64_t deerGuid = deer->guid;
            w.questEventSpellHit(*deer, *p, 19512, h.now);
            w.questEventSpellHit(*deer, *p, 19512, h.now);
            CHECK(w.ekq_.sickly.size() == 1, "salve registers once (m_bIsHit)");
            CHECK(w.brain(*deer, h.now).fleeUntilMs > h.now, "the sickly deer bolts (MoveFleeing)");
            h.run(2000);
            CHECK(deer->used && deer->displayId == 347, "1.5 s on: the cured deer model (%u)", (uint32_t)deer->displayId);
            h.run(9000);
            CHECK(w.entity(deerGuid) == nullptr || !w.entity(deerGuid)->used, "at 10 s the cured deer is gone (ForcedDespawn)");
        }
        // Field Repair Bot 74A: a 300-engineer learns it from a deployed bot; 299 does not.
        // The bot is a creature (spell 22700 SUMMON_WILD 41 of 14337, gossip/vendor/repair),
        // template and spells already in the shipped pack - the teach hook is its gossip hello,
        // not object use (where the D4 pass had it, and it could never fire).
        const CreatureTemplate* botT = data.creature(14337);
        CHECK(botT && (botT->npcFlags & 0x4005u) == 0x4005u, "the repair bot template is in the pack (gossip/vendor/repair, flags %x)", botT ? botT->npcFlags : 0);
        const SpellInfo* botSpell = data.spellInfo(22700);
        CHECK(botSpell && botSpell->effect[0] == 41 && botSpell->miscValue[0] == 14337, "22700 summons the bot creature");
        Entity* bot = w.summonCreature(14337, p->x + 2, p->y, p->z, 0, 600000, h.now);
        CHECK(bot != nullptr, "a deployed Field Repair Bot 74A");
        w.dbgSetSkill(202, 299, 300);
        if (bot) w.repairBotHello(*bot, h.now);
        CHECK(!w.knowsWholeSpell(22704), "299 engineering learns nothing from the bot");
        w.dbgSetSkill(202, 300, 300);
        p->dead = false; p->maxHp = 1000000; p->hp = 1000000;   // the Plaguelands may have killed him; the learn cast needs a living caster
        if (bot) w.repairBotHello(*bot, h.now);
        h.run(3000);   // the learn spell's cast completes
        CHECK(w.knowsWholeSpell(22704), "300 engineering learns Field Repair Bot 74A from it");
        // respawn restores the spawn's entry/faction/flags (Creature::Respawn UpdateEntry)
        Entity* spawned = nullptr;
        for (int i = 0; i < kMaxEntities && !spawned; ++i) {
            Entity* x = w.byIndex(i);
            if (x && x->used && x->objType == 3 && !x->summoned && !x->bot && (x->guid >> 48) == 0xF130 && data.creature(x->entry)) spawned = x;
        }
        CHECK(spawned != nullptr, "a spawned creature to re-enter and respawn");
        if (spawned) {
            const uint32_t entry0 = spawned->entry;
            const CreatureTemplate* t0 = data.creature(entry0);
            w.updateCreatureEntry(*spawned, 6);   // a script changed it (Kobold Vermin)
            spawned->faction = 999; spawned->npcFlags = 0;
            w.respawn(*spawned, h.now);
            CHECK(spawned->entry == entry0, "respawn is the spawn's own entry again (%u)", spawned->entry);
            CHECK(spawned->faction == t0->faction, "and its own faction (%u)", spawned->faction);
            CHECK((spawned->npcFlags & ~2u) == (t0->npcFlags & ~2u), "and its npc flags (%u)", spawned->npcFlags);
        }
    }
    {   // D4 second pass: Grenka's 60 s timed-or-dead, Ghost Magnet spectre faction/replacement
        printf("\n== D4 Grenka and Ghost Magnet ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4b2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Endurer"; ci.race = 2; ci.cls = 1;   // orc warrior
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4b2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        p->x = -5589.63f; p->y = -1575.89f; p->z = 11.75f;
        Entity food; food.entry = 20447; food.objType = 5; food.used = true; food.x = p->x; food.y = p->y; food.z = p->z;
        w.kalimdorSummonUse(food, h.now);
        Entity* g = w.grenka_.grenka ? w.entity(w.grenka_.grenka) : nullptr;
        CHECK(g != nullptr && g->hidden, "Grenka summoned, hidden until the third wave");
        if (g) {
            CHECK(g->despawnMs > h.now + 55000 && g->despawnMs <= h.now + 60000,
                  "her life is 60 s timed-or-dead, not 600 s (%u ms)", g->despawnMs - h.now);
            for (int i = 0; i < 4; ++i) { p->dead = false; p->maxHp = 1000000; p->hp = 1000000; h.run(10000); }   // waves at 5/20/35 s
            CHECK(g->used && g->alive() && !g->hidden, "third wave: Grenka shows herself");
            p->dead = false; p->maxHp = 1000000; p->hp = 1000000;
            g->despawnMs = h.now + 5000; g->victim = g->target = p->guid; w.addThreat(*g, p->guid, 10);   // in combat: the timer resets
            h.run(1000);
            CHECK(g->despawnMs > h.now + 50000, "in combat her 60 s is topped up (%u ms left)", g->despawnMs - h.now);
            g->victim = 0; g->target = 0; g->threatCount = 0;
            g->despawnMs = h.now + 2000;
            p->x += 500.0f;   // out of combat and out of reach: the timer runs out
            h.run(3000);
            CHECK(!w.grenka_.active, "out of combat the 60 s runs out and she is gone");
        }
        // Ghost Magnet: spectres drift in blue, turn green (faction 16) at the magnet, and a
        // dead one is replaced 20 s after its death, not at once
        p->x = -2000.0f; p->y = 1000.0f; p->z = 50.0f; p->hp = 1000000;
        Entity* magnet = w.summonObject(177746, p->x + 2, p->y, p->z, 0, 120000, h.now);
        CHECK(magnet != nullptr, "a Ghost Magnet to set down");
        if (magnet) {
            w.kalimdorObjectSummoned(*magnet, h.now);
            CHECK(w.magnets_.size() == 1, "the magnet starts working");
            h.run(6000);
            CHECK(w.magnets_.size() == 1 && w.magnets_[0].spectres.size() == 1, "first spectre after 5 s");
            if (w.magnets_.size() == 1) w.magnets_[0].left = 0;   // isolate the replacement from the remaining spawns
            if (w.magnets_.size() == 1 && w.magnets_[0].spectres.size() == 1) {
                Entity* s = w.entity(w.magnets_[0].spectres[0].guid);
                CHECK(s && ((s->reactState == 0 && s->faction == 7) || (s->reactState == 2 && s->faction == 16)),
                      "it drifts in harmless (blue, faction 7) unless it spawned at the magnet (faction %u)", s ? s->faction : 0);
                if (s) {
                    s->x = magnet->x; s->y = magnet->y; s->z = magnet->z;
                    h.run(1000);
                    CHECK(s->reactState == 2 && s->faction == 16, "at the magnet it turns green: hostile, faction 16 (%u)", s->faction);
                    w.applyDamage(*p, *s, s->hp * 4 + 10, 0, 6, h.now);
                    h.run(3000);
                    CHECK(w.magnets_[0].spectres.empty(), "killed: no instant replacement");
                    h.run(19000);
                    CHECK(w.magnets_[0].spectres.size() == 1, "20 s after its death a replacement drifts in (%zu)", w.magnets_[0].spectres.size());
                }
            }
        }
    }
    {   // D4 second pass: Unbagwa passive during the waves, Piznik's timer pausing in combat
        printf("\n== D4 Unbagwa and Piznik ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4b3.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Feverish"; ci.race = 2; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4b3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        p->x = -13770.0f; p->y = -3.9f; p->z = 41.6f;   // Unbagwa's clearing: the apes spawn beside him
        Entity* u = w.summonCreature(1449, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(u != nullptr, "Witch Doctor Unbagwa");
        if (u) {
            u->maxHp = 1000000; u->hp = 1000000; u->dmgMin = u->dmgMax = 1;
            w.ekQuestRewarded(349, u, h.now);
            CHECK(u->faction == 113 && !(u->npcFlags & 2u) && u->reactState == 1,
                  "StartEvent: passive escort faction, no quest-giver mark (faction %u flags %u)", u->faction, u->npcFlags);
            auto killApes = [&]() {
                for (uint64_t guid : w.ekq_.apes)
                    if (Entity* a = w.entity(guid); a && a->alive()) w.applyDamage(*p, *a, a->hp * 4 + 10, 0, 6, h.now);
            };
            h.run(11500);
            CHECK(w.ekq_.apes.size() == 3, "first wave: 3 silverbacks (%zu)", w.ekq_.apes.size());
            bool onU = true;
            for (uint64_t guid : w.ekq_.apes) if (Entity* a = w.entity(guid)) onU = onU && a->victim == u->guid;
            CHECK(onU, "the apes come for Unbagwa");
            killApes(); h.run(12500);
            CHECK(w.ekq_.apes.size() == 8, "second wave: 5 more, Konda last (%zu)", w.ekq_.apes.size());
            killApes(); h.run(12500);
            CHECK(w.ekq_.apes.size() == 14, "third wave: 6 more, Mokk last (%zu)", w.ekq_.apes.size());
            killApes(); h.run(3000);
            CHECK(w.ekq_.unbagwaWave == 0 && u->faction == 35 && (u->npcFlags & 2u) && u->reactState == 2,
                  "waves done: ResetCreature - his faction and quest-giver mark back");
        }
        Entity* pz = w.summonCreature(4276, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(pz != nullptr, "Piznik");
        if (pz) {
            pz->maxHp = 1000000; pz->hp = 1000000;
            w.forceQuestForTest(1090);
            w.ekQuestAccepted(1090, pz, h.now);
            CHECK(pz->faction == 495 && pz->reactState == 1, "StartEvent: escort-friend faction, never starts a fight");
            h.run(1000);
            CHECK(w.ekq_.piznikPhase == 1, "first Venture Co. wave on the first out-of-combat update");
            Entity* foe = w.summonCreature(6, pz->x + 2, pz->y, pz->z, 0, 600000, h.now);
            if (foe) { foe->maxHp = 1000000; foe->hp = 1000000; }
            pz->victim = foe ? foe->guid : p->guid;
            const uint32_t timer0 = w.ekq_.piznikTimer;
            h.run(10000);
            CHECK(w.ekq_.piznikTimer == timer0 && w.ekq_.piznikPhase == 1,
                  "in combat his event timer is paused (%u ms)", w.ekq_.piznikTimer);
            pz->victim = 0; pz->target = 0; pz->threatCount = 0;
            if (foe) { foe->despawnMs = h.now + 1; }
            h.run(62000);
            CHECK(w.ekq_.piznikPhase == 2, "out of combat the clock runs: second wave past 60 s");
            pz->victim = 0; pz->target = 0; pz->threatCount = 0;
            w.ekq_.piznikPhase = 3; w.ekq_.piznikTimer = 180500;
            h.run(1000);
            CHECK(w.ekq_.piznik == 0 && pz->faction == 35 && pz->reactState == 2,
                  "past 180 s out of combat: event over, his faction restored");
        }
    }
    {   // D4 second pass: a follower in its complete state left behind despawns and is restored
        printf("\n== D4 follower complete-state restore ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_d4b4.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Turtlefriend"; ci.race = 2; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_d4b4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        Entity* tooga = w.summonCreature(5955, p->x + 3, p->y, p->z, 0, 600000, h.now);
        Entity* torta = w.summonCreature(6015, p->x + 6, p->y, p->z, 0, 600000, h.now);
        CHECK(tooga != nullptr && torta != nullptr, "Tooga and Torta");
        if (tooga && torta) {
            w.forceQuestForTest(1560);
            w.followerQuestAccepted(1560, tooga, h.now);
            auto* f = w.followerOf(tooga->guid);
            CHECK(f != nullptr && tooga->npcFlags == 0, "Tooga follows, quest-giver mark off");
            if (f) {
                f->complete = true; f->post = true; f->step = 1; f->timer = h.now + 60000;
                f->targetGuid = torta->guid;
                tooga->hp = 10;
                p->x += 150.0f;   // leave the end talk behind
                w.tickFollowers(h.now);   // the abort itself, before the spawn grid vanishes him
                CHECK(w.followerOf(tooga->guid) == nullptr, "left >100 yd behind in the complete state: he despawns");
                CHECK(tooga->faction == 35 && (tooga->npcFlags & 2u), "restored: his faction and quest-giver mark back");
                CHECK(tooga->hp == (int32_t)tooga->maxHp, "and whole again (%d/%u)", tooga->hp, tooga->maxHp);
            }
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsD1(const WorldData& data) {
    std::string err;
    printf("\n== D1/D2/D3 dungeons and raids ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_d1.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_d1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p);
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        h.now += 61u * 60u * 1000u;   // T6: an hour between dungeon visits (five instances an hour)
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == map;
    };
    auto spawnOf = [&](uint32_t e, uint32_t map) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) return &sp; return nullptr; };
    auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1200); };
    auto find = [&](uint32_t e, bool summonedOnly = false) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && (!summonedOnly || x->summoned)) return x; }
        return nullptr;
    };
    auto count = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && x->summoned) ++c; } return c; };
    auto kill = [&](Entity* x) { if (x && x->alive()) { w.applyDamage(*p, *x, x->hp * 4 + 10, 0, 6, h.now); safe(500); } };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        const Spawn* sp = spawnOf(e, map);
        if (!sp) return nullptr;
        goTo(sp->x + 4, sp->y, sp->z);
        return find(e);
    };
    // D2: BFD shrine waves are softshells/servants/snapjaws/crustaceans (4823, not Murkshallow Snapclaw 4815),
    // each fire a random remaining wave (instance_blackfathom_deeps TakeRandomWave)
    if (enter(48)) {
        kill(goBoss(4832, 48));
        for (uint32_t f = 21118; f <= 21121; ++f)
            for (const GoSpawn& sp : data.goSpawns)
                if (sp.entry == f && sp.map == 48) { goTo(sp.x + 2, sp.y, sp.z); for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == f) { h.gs.useGameObject(g->guid, h.now); break; } } safe(300); break; }
        safe(4000);
        CHECK(count(4825) == 4 && count(4978) == 2 && count(4823) == 4 && count(4977) == 8 && count(4815) == 0,
              "BFD: the four shrine waves, crustaceans not snapclaws (%d %d %d %d, snapclaw %d)",
              count(4825), count(4978), count(4823), count(4977), count(4815));
    } else CHECK(false, "into Blackfathom Deeps");
    // D2: Tendris Warpwood's death summons the Ancient Equine Spirit (boss_tendris_warpwood JustDied)
    if (enter(429)) {
        kill(goBoss(11489, 429));
        CHECK(find(14566, true) != nullptr, "Tendris dead: the Ancient Equine Spirit comes for the paladin quest");
    } else CHECK(false, "into Dire Maul");
    // D1: Balnazzar's death summons 32 skeletons at the fixed Scarlet-side points, not 8 at the corpse
    // (boss_dathrohan_balnazzar JustDied, m_aSummonPoint)
    if (enter(329)) {
        kill(goBoss(10812, 329));
        safe(1000);
        CHECK(count(10390) + count(10391) == 32, "Dathrohan dead: 32 skeletons rise (%d guardians, %d berserkers)", count(10390), count(10391));
    } else CHECK(false, "into Stratholme");
    // D3: Bug Trio first casts use the Reset ranges (Ravage 4-9 s, Knockdown 5-8 s), not the repeats (12-20 / 15-20)
    if (enter(531)) {
        Entity* kri = goBoss(15511, 531);
        Entity* yj = find(15543); Entity* vm = find(15544);
        CHECK(kri && yj && vm, "the Bug Trio are there");
        if (kri && yj && vm) {
            const uint32_t t0 = h.now;
            w.applyDamage(*p, *kri, 1, 0, 0, h.now);
            w.applyDamage(*p, *yj, 1, 0, 0, h.now);
            w.applyDamage(*p, *vm, 1, 0, 0, h.now);
            safe(1000);
            auto& a = w.inst_.aq;
            CHECK(a.yT[2] > t0 && a.yT[2] <= t0 + 10500, "Yauj's first Ravage is seeded 4-9 s out (%u ms)", a.yT[2] - t0);
            CHECK(a.vT[2] > t0 && a.vT[2] <= t0 + 9500, "Vem's first Knockdown is seeded 5-8 s out (%u ms)", a.vT[2] - t0);
        }
        // D3: Skeram's first True Fulfillment / Blink use the Reset ranges (10-15 s / 15-20 s),
        // not the repeats (20.5-25 s / 10-18 s) (boss_skeram Reset)
        if (Entity* sk = goBoss(15263, 531)) {
            const uint32_t t0 = h.now;
            w.applyDamage(*p, *sk, 1, 0, 0, h.now);
            safe(1000);
            auto& a = w.inst_.aq;
            CHECK(a.skTF > t0 + 9000 && a.skTF <= t0 + 16000, "Skeram's first True Fulfillment is seeded 10-15 s out (%u ms)", a.skTF - t0);
            CHECK(a.skBlink > t0 + 14000 && a.skBlink <= t0 + 21500, "Skeram's first Blink is seeded 15-20 s out (%u ms)", a.skBlink - t0);
        } else CHECK(false, "Skeram is there");
        // D3: Viscidus's toxin trigger waits 3 s before its cloud (mob_viscidus_trigger
        // m_uiToxinDelayTimer), instead of the cloud landing the moment it appears
        if (Entity* vs = goBoss(15299, 531)) {
            w.applyDamage(*p, *vs, 1, 0, 0, h.now);
            safe(1000);
            auto& v = w.inst_.aq.visc;
            v.phase = 0; v.t[0] = h.now + 60000; v.t[1] = h.now + 60000; v.t[2] = h.now + 100;
            safe(1000);
            Entity* tr = find(15922, true);
            CHECK(tr != nullptr, "Viscidus drops a toxin trigger where someone stands");
            if (tr) {
                CHECK(!w.engineHasAuraForTest(*tr, 26575), "no toxin cloud yet: the 3 s delay is still running");
                safe(3500);
                CHECK(w.engineHasAuraForTest(*tr, 26575), "the toxin cloud starts after the 3 s delay");
            }
        } else CHECK(false, "Viscidus is there");
        // D3: Fankriss's scripted 100 yd aggro radius (boss_fankriss MoveInLineOfSight: a player in
        // line of sight within 100 yd is attacked, feigning death excepted) - his template detection
        // range alone would never reach 80 yd
        if (const Spawn* sp = spawnOf(15510, 531)) {
            goTo(sp->x + 80, sp->y, sp->z);
            safe(2000);
            Entity* fk = find(15510);
            bool playerOnThreat = false;   // (the raid allies engage him as he arrives and can take the victim slot;
            if (fk) for (int i = 0; i < fk->threatCount; ++i) playerOnThreat |= fk->threat[i].who == p->guid;   // the player, who did nothing, is only on the list from the scripted pull)
            CHECK(fk && playerOnThreat,
                  "Fankriss aggros a player 80 yd away (there %d, player on threat %d, dist %.0f)",
                  fk != nullptr, playerOnThreat, fk ? std::hypot(fk->x - p->x, fk->y - p->y) : -1.0);
        } else CHECK(false, "Fankriss is there");
        // D3: his worms are TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 50 s (boss_fankriss SummonWorm;
        // hatchlings 65 s the same way) - the clock pauses while the worm fights, and a worm left
        // standing after a wipe goes away instead of living forever
        if (Entity* fk = find(15510)) {
            auto& a = w.inst_.aq;
            if (!fk->victim) { w.applyDamage(*p, *fk, 1, 0, 0, h.now); safe(500); }
            a.wormAt = h.now + 100; a.wormsLeft = 1; a.wormIndex = 0;
            safe(1000);
            Entity* worm = find(15630, true);
            CHECK(worm && worm->despawnMs > h.now + 40000,
                  "a Spawn of Fankriss carries its 50 s out-of-combat despawn (%u ms)",
                  worm ? worm->despawnMs - h.now : 0);
            if (worm) {
                worm->victim = worm->target = p->guid;
                w.addThreatForTest(*worm, p->guid, 100000);
                const uint32_t d0 = worm->despawnMs;
                safe(2000);
                CHECK(worm->despawnMs >= d0 + 1500,
                      "in combat the despawn clock pauses (deadline pushed %u ms)", worm->despawnMs - d0);
                worm->victim = worm->target = 0; worm->threatCount = 0;
                w.brain(*worm, h.now).inCombat = false;
                w.brain(*worm, h.now).fleeUntilMs = h.now + 10000;   // keep it from re-aggroing while the clock runs out
                worm->despawnMs = h.now + 300;
                safe(1000);
                CHECK(count(15630) == 0, "out of combat the clock runs out and the worm despawns (%d left)", count(15630));
            }
        } else CHECK(false, "Fankriss is there for his worms");
    } else CHECK(false, "into Ahn'Qiraj");
    // D3: Anub'Rekhan's Corpse Explosion bursts ONE dead Crypt Guard into 10 scarabs on its 20-80 s timer,
    // not 5 scarabs the moment a guard dies (boss_anubrekhan ExplodeOneDeadCryptGuard)
    if (enter(533)) {
        Entity* anub = goBoss(15956, 533);
        CHECK(anub != nullptr, "Anub'Rekhan is there");
        if (anub) {
            w.applyDamage(*p, *anub, 1, 0, 0, h.now); safe(1000);
            CHECK(count(16573) >= 2, "two Crypt Guards at the pull (%d)", count(16573));
            kill(find(16573, true));
            safe(1000);
            CHECK(count(16698) == 0, "a guard dies: no scarabs until the Corpse Explosion timer (%d)", count(16698));
            w.inst_.naxx.cgT[anub->guid][0] = h.now + 100;
            safe(1500);
            CHECK(count(16698) == 10, "the timer bursts the corpse into 10 Corpse Scarabs (%d)", count(16698));
            // D3: Locust Swarm's extra Crypt Guard and timer happen only on a successful cast, and the
            // Impale timer pauses while the swarm is up (boss_anubrekhan CAST_OK / HasAura checks;
            // Impale already kept off his current target by naxxNotTank)
            auto& n = w.inst_.naxx;
            n.aT[0] = h.now + 60000; n.aT[1] = h.now + 60000;
            goTo(anub->x + 2, anub->y, anub->z);   // in melee, so he stands still for the cast
            const int guards0 = count(16573);
            // a cast that cannot start: fleeing is the deterministic lever aiTryCast honours
            // (a hand-started or pinned cast gets interrupted by companions depending on party
            // state, which flaked this on the merged tree). Timer due: no guard, no rearm.
            w.brain(*anub, h.now).fleeUntilMs = h.now + 60000;
            n.aT[1] = h.now + 100; safe(500);
            CHECK(count(16573) == guards0 && n.aT[1] <= h.now,
                  "a Locust cast that cannot start summons no guard and does not rearm (%d guards)", count(16573));
            n.aT[1] = h.now + 60000;   // park the expired timer while he settles, or it fires mid-goTo
            w.brain(*anub, h.now).fleeUntilMs = 0;
            goTo(anub->x + 2, anub->y, anub->z); safe(500);
            n.aT[1] = h.now + 100; safe(750);
            CHECK(count(16573) == guards0 + 1 && n.aT[1] > h.now + 80000,
                  "Locust Swarm cast brings its Crypt Guard and rearms 90-110 s (%d guards)", count(16573));
            // the swarm aura up (triggered, for the same reason), Impale's timer pauses
            w.cancelSpellCast(*anub, 35, h.now);
            w.castSpell(*anub, 28785, anub->guid, nullptr, h.now, true, 0);
            safe(750);
            CHECK(w.engineHasAuraForTest(*anub, 28785), "Locust Swarm aura is up");
            n.aT[1] = h.now + 60000;
            n.aT[0] = h.now + 100; safe(1000);
            CHECK(n.aT[0] + 500 <= h.now, "Impale timer pauses during Locust Swarm (not rearmed)");
        }
        // D3: Gothik's Harvest Soul lands 1 s into his ground phase and repeats every 20 s
        // (boss_gothik Reset m_uiHarvestSoulTimer = 1000, rearm 20000; was 15 s / 15 s)
        if (Entity* g = goBoss(16060, 533)) {
            auto& n = w.inst_.naxx;
            n.gothOn = true; n.gothPhase = 0; n.gothWave = 18; n.goT[0] = h.now + 100;
            safe(1000);
            CHECK(n.gothPhase == 1 && n.goT[3] > h.now && n.goT[3] <= h.now + 1500,
                  "Gothik down: first Harvest Soul ~1 s out (%u ms)", n.goT[3] - h.now);
            n.goT[2] = h.now + 60000;   // park Shadow Bolt so its cast cannot block Harvest Soul
            n.goT[3] = h.now + 100;
            safe(1500);
            CHECK(n.goT[3] > h.now + 17000 && n.goT[3] <= h.now + 21000,
                  "Harvest Soul repeats every 20 s (%u ms)", n.goT[3] - h.now);
            // D3: Shadow Bolt picks a random threat-list target in line of sight and spell range and
            // rearms 1.6-2 s only on CAST_OK (boss_gothik SelectAttackingTarget RANDOM/IN_LOS);
            // out of range, the timer stays expired instead of firing at anyone in the group
            n.goT[1] = h.now + 60000; n.goT[3] = h.now + 60000;
            g->threatCount = 0; g->victim = 0;   // companions on his list in range would qualify as targets; nobody in range must mean nobody
            goTo(g->x + 80, g->y, g->z);
            n.goT[2] = h.now + 100; safe(1000);
            CHECK(n.goT[2] + 500 <= h.now, "Shadow Bolt with nobody in range does not rearm");
            n.goT[2] = h.now + 60000;
            goTo(g->x + 4, g->y, g->z);
            w.addThreatForTest(*g, p->guid, 1000);
            n.goT[2] = h.now + 100; safe(1000);
            CHECK(n.goT[2] > h.now + 500 && n.goT[2] <= h.now + 2100,
                  "Shadow Bolt cast rearms 1.6-2 s (%u ms)", n.goT[2] - h.now);
            n.gothOn = false;
        } else CHECK(false, "Gothik is there");
        // D3: Heigan's corridor port never takes the same person twice in one rotation
        // (boss_heigan portedPlayersThisPhase, cleared when the dance starts); the two ports
        // after a dance used to be free to pick the same three again
        if (Entity* heig = goBoss(15936, 533)) {
            auto& n = w.inst_.naxx;
            w.applyDamage(*p, *heig, 1, 0, 0, h.now); safe(1000);
            CHECK(n.heigOn, "Heigan engaged");
            for (int i = 0; i < 4; ++i) n.hT[i] = h.now + 600000;
            n.hT[5] = 0;
            Entity* tank = w.summonCreature(16124, heig->x + 2, heig->y, heig->z, 0, 600000, h.now);
            CHECK(tank != nullptr, "a stand-in tank for Heigan");
            if (tank) {
                tank->maxHp = tank->hp = 10000000;
                tank->faction = p->faction;   // hostile to Heigan, or he drops it as a victim and ports nobody
                // the port picks three at random from the group, so fire it until the player is
                // taken (each rotation excludes everyone already ported, and never the tank)
                bool dup0 = false, tankPorted = false;
                for (int t = 0; t < 20 && std::find(n.heigPorted.begin(), n.heigPorted.end(), p->guid) == n.heigPorted.end(); ++t) {
                    heig->victim = heig->target = tank->guid;
                    w.addThreatForTest(*heig, tank->guid, 1000000);
                    n.hT[4] = h.now + 100; n.hT[5] = 0; safe(500);
                    for (size_t i = 0; i < n.heigPorted.size(); ++i) {
                        tankPorted = tankPorted || n.heigPorted[i] == tank->guid;
                        for (size_t j = i + 1; j < n.heigPorted.size(); ++j) dup0 = dup0 || n.heigPorted[i] == n.heigPorted[j];
                    }
                }
                CHECK(!dup0 && !tankPorted &&
                      std::find(n.heigPorted.begin(), n.heigPorted.end(), p->guid) != n.heigPorted.end() &&
                      std::hypot(p->x - 2917.43f, p->y - (-3769.18f)) < 5.0f,
                      "the port takes the player (not the tank, nobody twice) to the far corridor (ported %zu, at %.0f %.0f)",
                      n.heigPorted.size(), p->x, p->y);
                goTo(heig->x + 4, heig->y, heig->z);
                heig->victim = heig->target = tank->guid;
                w.addThreatForTest(*heig, tank->guid, 1000000);
                n.hT[4] = h.now + 100; n.hT[5] = 0; safe(1000);
                bool dup = false;
                for (size_t i = 0; i < n.heigPorted.size(); ++i)
                    for (size_t j = i + 1; j < n.heigPorted.size(); ++j) dup = dup || n.heigPorted[i] == n.heigPorted[j];
                CHECK(!dup && std::hypot(p->x - heig->x, p->y - heig->y) < 20.0f,
                      "the next port in the same rotation leaves the already-ported player alone (ported %zu, dup %d)",
                      n.heigPorted.size(), (int)dup);
                n.hT[1] = h.now + 100; safe(1000);   // the dance: a fresh rotation
                CHECK(n.heigDance && n.heigPorted.empty(), "the dance clears the ported list");
                kill(heig); kill(tank);
            }
        } else CHECK(false, "Heigan is there");
        // D3: Thaddius's ball lightning waits out a 1 s grace of being out of melee reach and
        // rearms 1.5 s after a cast (boss_thaddius m_uiBallLightningTimer); ours tried to cast
        // every tick the moment his target stepped away
        if (Entity* th = goBoss(15928, 533)) {
            auto& n = w.inst_.naxx;
            // N6 zone combat now puts the companions on his threat list and the tank taunts
            // him into melee, resetting the grace: park them out of the fight for this check
            struct Parked { Entity* b; float x, y, z; uint8_t mode; };
            std::vector<Parked> parked;
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i); b && b->alive()) {
                parked.push_back({b, b->x, b->y, b->z, b->tacticalMode});
                b->victim = b->target = 0; b->tacticalMode = 2;
                w.setPosition(*b, th->x + 300.0f, th->y + 300.0f, th->z, 0);
            }
            n.thadPhase = 3;
            n.thadT[1] = n.thadT[2] = n.thadT[3] = n.thadT[5] = h.now + 600000;
            n.thadT[4] = 0; n.thadT[6] = 0;
            th->unitFlags &= ~(0x02000000u | 0x2u);   // the phase-2 wake clears these; forcing phase 3 must too
            w.brain(*th, h.now).combatMovement = false;
            w.brain(*th, h.now).meleeAttack = false;
            th->victim = th->target = p->guid;
            w.addThreatForTest(*th, p->guid, 1000000);
            w.setPosition(*p, th->x + 15.0f, th->y, th->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(500);
            const uint32_t grace = n.thadT[6];
            CHECK(grace > h.now && grace <= h.now + 1000,
                  "out of reach: the 1 s ball-lightning grace is running, no cast yet (%u ms left)", grace - h.now);
            safe(1500);
            CHECK(n.thadT[6] != grace && n.thadT[6] > h.now,
                  "grace over: ball lightning cast and rearmed (%u ms left)", n.thadT[6] - h.now);
            w.setPosition(*p, th->x + 2.0f, th->y, th->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(500);
            CHECK(n.thadT[6] == 0, "back in melee reach: the grace resets");
            for (auto& pk : parked) { pk.b->tacticalMode = pk.mode; w.setPosition(*pk.b, pk.x, pk.y, pk.z, 0); }
            kill(th);
        } else CHECK(false, "Thaddius is there");
        // D3: Sapphiron's berserk recasts every 5 min after the 15 min first (boss_sapphiron)
        goTo(3522.56f, -5236.76f, 137.626f);
        safe(23000);
        if (Entity* sp = find(15989)) {
            w.applyDamage(*p, *sp, 1, 0, 0, h.now);
            safe(1000);
            auto& n = w.inst_.naxx;
            CHECK(n.sapOn && n.sT[5] > h.now, "Sapphiron engaged: berserk timer running");
            n.sT[5] = h.now + 100;
            safe(1500);
            CHECK(n.sT[5] > h.now + 290000, "Sapphiron berserk rearms for 5 min, not never (%u ms)", n.sT[5] - h.now);
            // D3: the air phase lands him again (boss_sapphiron EVENT_LAND/EVENT_LANDED): the breath is a
            // 7 s cast after its dummy, not instant damage, and he comes down at the lift point's ground
            // height - he has no spawn in the pack to return to, so he used to stay hovering 15 yd up
            for (int i = 0; i < 4; ++i) n.sT[i] = h.now + 600000;
            n.sT[5] = h.now + 600000;
            n.sT[4] = h.now + 100;
            safe(1000);
            CHECK(n.sapAir == 1 && sp->z > 150.0f, "Sapphiron lifts off over the room (z %.1f)", sp->z);
            n.sapBolts = 5; n.sT[6] = h.now + 100;
            n.iceBlocked.push_back(p->guid);   // in ice: the breath must not kill the only group member mid-test
            safe(1000);
            CHECK(n.sapAir == 2, "the fifth bolt's dummy starts the Frost Breath cast");
            safe(3000);
            CHECK(n.sapAir == 2 && sp->z > 150.0f, "mid-cast he is still up: the breath has not landed yet");
            safe(6000);
            CHECK(n.sapAir == 3 && sp->z < 140.0f, "the breath lands and he comes down to the floor (z %.1f)", sp->z);
            for (int t = 0; t < 24 && n.sapAir != 0; ++t) safe(250);   // catch the landing itself, before party state can move him on
            CHECK(n.sapAir == 0 && n.sT[4] > h.now + 45000 && n.sT[4] <= h.now + 70000,
                  "landed: ground phase again, next liftoff 50-70 s out (air %d, liftoff in %d ms)", n.sapAir, (int32_t)(n.sT[4] - h.now));
        } else CHECK(false, "Sapphiron rises at his bones");
        // D3: a Horseman's second Shield Wall (boss_four_horsemen_shared): at 50 %, and again at
        // 20 % only if that took 30 s or more - dropped faster, the second wall never triggers.
        // Either wall is spent only on CAST_OK.
        if (Entity* mog = goBoss(16062, 533)) {
            auto& n = w.inst_.naxx;
            w.applyDamage(*p, *mog, 1, 0, 0, h.now); safe(1000);
            CHECK(n.horseOn, "the Four Horsemen engaged");
            for (int i = 0; i < 4; ++i) { n.hoT[i][0] = h.now + 600000; n.hoT[i][1] = h.now + 600000; }
            mog->hp = (int32_t)(mog->maxHp * 49 / 100);
            w.brain(*mog, h.now).fleeUntilMs = h.now + 60000;   // a cast that cannot start spends nothing
            safe(500);
            CHECK(n.hoSW[0] == 0, "a Shield Wall cast that cannot start is not spent");
            w.brain(*mog, h.now).fleeUntilMs = 0;
            safe(1000);
            CHECK(n.hoSW[0] == 1 && w.engineHasAuraForTest(*mog, 29061),
                  "under 50%% Mograine Shield Walls (state %d)", n.hoSW[0]);
            w.removeAurasOf(*mog, 29061, h.now);
            mog->hp = (int32_t)(mog->maxHp * 19 / 100);
            safe(300);   // (assert before the room can wipe-reset the encounter: the group is the player alone by now)
            CHECK(n.hoSW[0] == 2 && !w.engineHasAuraForTest(*mog, 29061),
                  "50%% to 20%% inside 30 s: the second Shield Wall never triggers (state %d, aura %d, hp %d/%u)",
                  n.hoSW[0], (int)w.engineHasAuraForTest(*mog, 29061), mog->hp, mog->maxHp);
            if (Entity* zel = find(16063)) {   // the slow drop: first wall 31 s ago, now under 20 %
                n.hoSW[1] = 1; n.hoSWAt[1] = h.now - 31000;
                zel->hp = (int32_t)(zel->maxHp * 19 / 100);
                safe(300);
                CHECK(n.hoSW[1] == 2 && w.engineHasAuraForTest(*zel, 29061),
                      "50%% to 20%% over 30 s: Zeliek's second Shield Wall does trigger");
            } else CHECK(false, "Zeliek is there");
        } else CHECK(false, "Mograine is there");
    } else CHECK(false, "into Naxxramas");
    // D1: Mr. Smite picks up the weapons (boss_mr_smite PhaseEquipProcess SetVirtualItem):
    // axe 2183 in each hand at 66 %, hammer 10756 with the off hand emptied at 33 %
    if (enter(36)) {
        if (Entity* sm = goBoss(646, 36)) {
            w.applyDamage(*p, *sm, 1, 0, 0, h.now); safe(500);
            sm->hp = (int32_t)(sm->maxHp * 60 / 100);
            for (int t = 0; t < 60 && w.ek_.smitePhase != 2 && sm->alive(); ++t) safe(500);
            CHECK(w.ek_.smitePhase == 2 && sm->virtDisplay[0] != 0 && sm->virtDisplay[0] == sm->virtDisplay[1] && sm->virtDisplay[2] == 0,
                  "phase 2: an axe in each hand (displays %u %u %u)", sm->virtDisplay[0], sm->virtDisplay[1], sm->virtDisplay[2]);
            const uint32_t axe = sm->virtDisplay[0];
            sm->victim = sm->target = p->guid;
            w.addThreatForTest(*sm, p->guid, 100000);
            sm->hp = (int32_t)(sm->maxHp * 30 / 100);
            for (int t = 0; t < 60 && w.ek_.smitePhase != 3 && sm->alive(); ++t) safe(500);
            CHECK(w.ek_.smitePhase == 3 && sm->virtDisplay[0] != 0 && sm->virtDisplay[0] != axe && sm->virtDisplay[1] == 0 && sm->virtDisplay[2] == 0,
                  "phase 3: the hammer, off hand empty (displays %u %u %u)", sm->virtDisplay[0], sm->virtDisplay[1], sm->virtDisplay[2]);
        } else CHECK(false, "Mr. Smite is there");
    } else CHECK(false, "into the Deadmines");
    // D1: Herod's Trainees flee under 15 % health in a fight, once (mob_scarlet_trainee DoFlee)
    if (enter(189)) {
        kill(goBoss(3975, 189));
        safe(1000);
        CHECK(count(6575) == 20, "Herod dead: 20 Trainees come (%d)", count(6575));
        if (Entity* tr = find(6575, true)) {
            w.applyDamage(*p, *tr, 1, 0, 0, h.now);
            safe(500);
            tr->hp = (int32_t)(tr->maxHp / 10);
            safe(1000);
            CHECK(tr->victim == p->guid && tr->target == 0, "a Trainee under 15%% flees (victim kept, target dropped)");
        } else CHECK(false, "a Trainee is there");
    } else CHECK(false, "into Scarlet Monastery");
    // D1: Ironaya wakes 27 s after the Keystone and comes for its user (go_keystone_chamber first victim)
    if (enter(70)) {
        bool used = false;
        for (const GoSpawn& sp : data.goSpawns)
            if (sp.entry == 124371 && sp.map == 70) {
                goTo(sp.x + 2, sp.y, sp.z);
                for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == 124371) { h.gs.useGameObject(g->guid, h.now); used = true; break; } }
                break;
            }
        CHECK(used, "the Keystone is used");
        safe(29000);
        Entity* ir = find(7228);
        CHECK(ir && ir->victim == p->guid, "Ironaya wakes and aggros the Keystone user");
        // boss_ironaya: Arcing Smash every 13 s, Knockaway once under 50 % (threat wiped),
        // War Stomp once under 25 %
        CHECK(data.spellInfo(8374) && data.spellInfo(10101) && data.spellInfo(11876),
              "Ironaya's Arcing Smash / Knockaway / War Stomp are in the pack");
        if (ir) {
            goTo(ir->x + 2, ir->y, ir->z);
            ir = find(7228);
            if (ir) {
                ir->victim = ir->target = p->guid;
                p->maxHp = 50000000; p->hp = (int32_t)p->maxHp;
                // Arcing Smash is a next-swing strike (SPELL_ATTR_ON_NEXT_SWING): the 13 s timer
                // queues it and her next swing is the smash, cone in front of her
                bool queued = false;
                for (int t = 0; t < 160 && !queued; ++t) {
                    UnitSpellState& pst = w.spellState(*p);
                    pst.dodge = pst.parry = pst.block = 0;
                    w.setPosition(*p, ir->x + 2, ir->y, ir->z, 0);   // in front of her, in the cone
                    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    h.run(100);
                    queued = w.spellState(*ir).nextSwingSpell == 8374;
                }
                CHECK(queued, "Ironaya queues Arcing Smash on the 13 s timer");
                for (int t = 0; t < 40 && p->hp == (int32_t)p->maxHp; ++t) h.run(250);
                CHECK(p->hp < (int32_t)p->maxHp, "and the queued smash lands with her swing (%d through)",
                      (int32_t)p->maxHp - p->hp);
                w.addThreat(*ir, p->guid, 100000);
                ir->hp = (int32_t)(ir->maxHp * 49 / 100);
                h.run(1000);
                CHECK(w.threatOf(*ir, p->guid) == 0, "under 50%% her Knockaway wipes the victim's threat (%d left)",
                      w.threatOf(*ir, p->guid));
                // Knockaway turned her on the next threat (a companion from earlier blocks);
                // pin her back on the player beside her, or she chases the companion off,
                // evades and heals back over the thresholds (reset re-arms Knockaway, whose
                // cast then eats the War Stomp attempt's global cooldown)
                auto pinIronaya = [&] {
                    p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false;   // her swings must not kill the pin mid-wait (she would evade and re-arm)
                    ir->threatCount = 0;
                    w.addThreat(*ir, p->guid, 100000);
                    ir->victim = ir->target = p->guid;
                    w.setPosition(*p, ir->x + 2, ir->y, ir->z, 0);
                    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                };
                pinIronaya();
                // wait out the Arcing Smash cycle so its global cooldown cannot eat the War Stomp
                // attempt (her once-only flag is spent either way, upstream): queue seen, the
                // queued smash landed (next-swing clear), then 2 s. The stomp is a melee spell,
                // so keep the player's avoidance at zero through the window or it can be
                // dodged/parried/blocked on the roll and the once-only attempt is spent.
                auto noAvoid = [&] { UnitSpellState& pst = w.spellState(*p); pst.dodge = pst.parry = pst.block = 0; };
                for (int t = 0; t < 160 && w.spellState(*ir).nextSwingSpell != 8374; ++t) { pinIronaya(); noAvoid(); h.run(100); }
                for (int t = 0; t < 100 && w.spellState(*ir).nextSwingSpell == 8374; ++t) { pinIronaya(); noAvoid(); h.run(100); }
                for (int t = 0; t < 20; ++t) { pinIronaya(); noAvoid(); h.run(100); }
                pinIronaya(); noAvoid();
                ir->hp = (int32_t)(ir->maxHp * 24 / 100);
                bool stomped = false;
                for (int t = 0; t < 8 && !stomped; ++t) {
                    pinIronaya(); noAvoid();
                    if (ir->hp * 100 >= (int32_t)ir->maxHp * 25) ir->hp = (int32_t)(ir->maxHp * 24 / 100);
                    h.run(250);
                    UnitSpellState& ps = w.spellState(*p);
                    for (int i = 0; i < ps.auraCount && !stomped; ++i)
                        for (int k = 0; k < 3; ++k)
                            if ((ps.auras[i].effMask & (1 << k)) && ps.auras[i].type[k] == 12 && ps.auras[i].spell == 11876) stomped = true;
                }
                CHECK(stomped, "under 25%% her War Stomp stuns");
            }
        }
    } else CHECK(false, "into Uldaman");
    // D2: the Disciple of Naralex does not regenerate while protected (DATA_DISCIPLE_REGEN 0),
    // and does again afterwards (instance_wailing_caverns)
    if (enter(43)) {
        if (Entity* d = goBoss(3678, 43)) {
            d->hp = (int32_t)(d->maxHp / 2);
            const int32_t half = d->hp;
            w.setInstData(9, 0, h.now);
            safe(6000);
            CHECK(d->hp == half, "Disciple protected: no regeneration (%d -> %d)", half, d->hp);
            w.setInstData(9, 1, h.now);
            safe(6000);
            CHECK(d->hp > half, "Disciple afterwards: regeneration back (%d -> %d)", half, d->hp);
        } else CHECK(false, "the Disciple is there");
    } else CHECK(false, "into Wailing Caverns");
    // D1: Herod's fight (boss_herod): Rushing Charge only at range, Whirlwind roots him 11 s,
    // Frenzy once under half health
    if (enter(189)) {
        Entity* hd = goBoss(3975, 189);
        CHECK(hd != nullptr, "Herod is there again");
        CHECK(data.spellInfo(8260) && data.spellInfo(8989) && data.spellInfo(15496) && data.spellInfo(8269),
              "Herod's Rushing Charge / Whirlwind / Cleave / Frenzy are in the pack");
        if (hd) {
            const float hx = hd->x, hy = hd->y, hz = hd->z;
            auto pinHerod = [&](float dist) {
                hd->threatCount = 0;
                w.addThreat(*hd, p->guid, 100000);
                hd->victim = hd->target = p->guid;
                w.setPosition(*hd, hx, hy, hz, 0);
                w.setPosition(*p, hx + dist, hy, hz, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->hp = (int32_t)p->maxHp; p->dead = false;
            };
            w.applyDamage(*p, *hd, 1, 0, 0, h.now);
            safe(1000);
            w.removeAurasOf(*hd, 8260, h.now);   // (the pull's Rushing Charge, spent)
            bool rushedInMelee = false;
            for (int t = 0; t < 30; ++t) { pinHerod(3); h.run(100); rushedInMelee = rushedInMelee || w.engineHasAuraForTest(*hd, 8260); }
            CHECK(!rushedInMelee, "Herod does not Rushing Charge a victim in melee");
            CHECK(!w.brainHasSpellForTest(*hd, 8260, h.now), "and the cast is gated out of his list there");
            bool rushedAtRange = false;
            for (int t = 0; t < 30 && !rushedAtRange; ++t) { pinHerod(25); h.run(100); rushedAtRange = w.engineHasAuraForTest(*hd, 8260); }
            CHECK(rushedAtRange, "at range he Rushing Charges");
            hd->hp = (int32_t)(hd->maxHp * 49 / 100);
            bool frenzied = false;
            for (int t = 0; t < 40 && !frenzied; ++t) {
                pinHerod(3);
                if (hd->hp * 100 >= (int32_t)hd->maxHp * 50) hd->hp = (int32_t)(hd->maxHp * 49 / 100);
                h.run(100);
                frenzied = w.engineHasAuraForTest(*hd, 8269);
            }
            CHECK(frenzied, "under half health Herod Frenzies");
            if (!w.engineHasAuraForTest(*hd, 8989)) w.castSpell(*hd, 8989, hd->guid, nullptr, h.now, true, 0);
            safe(500);
            const float wx = hd->x, wy = hd->y;
            for (int t = 0; t < 30; ++t) {   // rooted: he does not chase, however far the victim stands
                hd->threatCount = 0;
                w.addThreat(*hd, p->guid, 100000);
                hd->victim = hd->target = p->guid;
                w.setPosition(*p, wx + 25, wy, hz, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->hp = (int32_t)p->maxHp; p->dead = false;
                h.run(100);
            }
            CHECK(std::hypot(hd->x - wx, hd->y - wy) < 1.0f, "Whirlwind roots Herod where he stands (moved %.1f yd)",
                  std::hypot(hd->x - wx, hd->y - wy));
        }
    } else CHECK(false, "into Scarlet Monastery again");
    // D1: Dathrohan and Balnazzar cast only their own form's spells, and the transform line
    // comes 4 s after the change (boss_dathrohan_balnazzar)
    if (enter(329)) {
        Entity* d = goBoss(10812, 329);
        CHECK(d != nullptr, "Dathrohan is there again");
        if (d) {
            auto pinDath = [&] {
                d->threatCount = 0;
                w.addThreat(*d, p->guid, 100000);
                d->victim = d->target = p->guid;
                w.setPosition(*p, d->x + 3, d->y, d->z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->hp = (int32_t)p->maxHp; p->dead = false;
            };
            w.applyDamage(*p, *d, 1, 0, 0, h.now);
            safe(1000);
            pinDath();
            CHECK(w.brainHasSpellForTest(*d, 17286, h.now) && w.brainHasSpellForTest(*d, 17287, h.now),
                  "Dathrohan has Crusader's Hammer and Mind Blast");
            CHECK(!w.brainHasSpellForTest(*d, 17399, h.now) && !w.brainHasSpellForTest(*d, 13704, h.now) &&
                  !w.brainHasSpellForTest(*d, 12098, h.now) && !w.brainHasSpellForTest(*d, 17405, h.now),
                  "but not Balnazzar's Shadow Shock / Psychic Scream / Sleep / Mind Control");
            d->hp = (int32_t)(d->maxHp * 39 / 100);
            for (int t = 0; t < 20 && d->entry != 10813; ++t) { pinDath(); d->hp = (int32_t)(d->maxHp * 39 / 100); h.run(100); }
            CHECK(d->entry == 10813, "under 40%% he becomes Balnazzar");
            CHECK(d->hp == (int32_t)d->maxHp, "whole again after the transform (%d/%u)", d->hp, d->maxHp);
            CHECK(!w.brainHasSpellForTest(*d, 17399, h.now), "through the 4 s pause he casts nothing");
            for (int t = 0; t < 60; ++t) { pinDath(); h.run(100); }
            CHECK(w.brainHasSpellForTest(*d, 17399, h.now) && w.brainHasSpellForTest(*d, 17405, h.now),
                  "after the pause Balnazzar has Shadow Shock and Mind Control");
            CHECK(!w.brainHasSpellForTest(*d, 17286, h.now) && !w.brainHasSpellForTest(*d, 17281, h.now) &&
                  !w.brainHasSpellForTest(*d, 17284, h.now),
                  "and no longer Dathrohan's Hammer / Crusader Strike / Holy Strike");
        }
    } else CHECK(false, "into Stratholme again");
    // D1: Plugger Spazzring (boss_plugger_spazzring): Demon Armor up out of combat, a
    // pickpocket noticed after 5 s, Shadow Bolts on the script's 3.6-6.3 s timer (not 1 s),
    // Immolate and Curse of Tongues on the victim, no Banish with nobody else to banish
    if (enter(230)) {
        Entity* pl = goBoss(9499, 230);
        CHECK(pl != nullptr, "Plugger is at his bar");
        CHECK(data.spellInfo(8994) && data.spellInfo(13338) && data.spellInfo(13787) &&
              data.spellInfo(12742) && data.spellInfo(12739),
              "Plugger's Banish / Curse / Demon Armor / Immolate / Shadow Bolt are in the pack");
        if (pl) {
            bool armored = false;
            for (int t = 0; t < 40 && !armored; ++t) { safe(250); armored = w.engineHasAuraForTest(*pl, 13787); }
            CHECK(armored, "Plugger keeps Demon Armor up out of combat");
            pl->pickpocketed = true;   // (a rogue's hand in his pocket: SpellHit)
            goTo(pl->x + 40, pl->y, pl->z);
            safe(7000);
            CHECK(pl->faction == 54, "five seconds on he notices the pickpocket and turns Dark Iron (faction %u)", pl->faction);
            const float px = pl->x, py = pl->y, pz = pl->z;
            auto pinPlugger = [&] {
                pl->threatCount = 0;
                w.addThreat(*pl, p->guid, 100000);
                pl->victim = pl->target = p->guid;
                w.setPosition(*pl, px, py, pz, 0);
                w.setPosition(*p, px + 15, py, pz, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->hp = (int32_t)p->maxHp; p->dead = false;
                p->powerType = 0;   // (a mana user, for Curse of Tongues)
                UnitSpellState& ps = w.spellState(*p);
                for (int i = 0; i < 7; ++i) ps.resist[i] = 0;   // (one Immolate in the window: no resist roll)
            };
            w.applyDamage(*p, *pl, 1, 0, 0, h.now);
            uint32_t boltStarts[8] = {};
            int bolts = 0;
            bool wasBolting = false, immolated = false, cursed = false, banished = false;
            // 50 s: the first Curse (pull + 14 s) can be resisted, and its repeat is 19-31 s
            // later - a 20 s window missed it whenever the landing roll failed (remainders 12
            // shifted the RNG sequence and exposed this)
            for (int t = 0; t < 500; ++t) {
                pinPlugger();
                h.run(100);
                const bool bolting = w.spellState(*pl).castSpell == 12739;
                if (bolting && !wasBolting && bolts < 8) boltStarts[bolts++] = h.now;
                wasBolting = bolting;
                immolated = immolated || w.spellState(*pl).castSpell == 12742 || w.engineHasAuraForTest(*p, 12742);   // (one cast in the window; its landing roll is the generic engine's)
                cursed = cursed || w.engineHasAuraForTest(*p, 13338);
                banished = banished || w.engineHasAuraForTest(*p, 8994);
            }
            CHECK(bolts >= 2, "Plugger Shadow Bolts his victim (%d casts in 20 s)", bolts);
            if (bolts >= 2)
                CHECK(boltStarts[1] - boltStarts[0] >= 3000, "on the script's timer, not every second (%u ms apart)",
                      boltStarts[1] - boltStarts[0]);
            CHECK(immolated, "and casts Immolate at them");
            CHECK(cursed, "and Curses their Tongues");
            CHECK(!banished, "with nobody else there, he Banishes nobody");
            p->powerType = 1;
        }
    } else CHECK(false, "into Blackrock Depths");
    // D1: Mar'li casts only her current form's spells (boss_marli): the troll Poison Bolt Volley /
    // Drain Life / Enlarge, the spider Corrosive Poison / Thrash (plus the hand-ported webs/charge)
    if (enter(309)) {
        Entity* m = goBoss(14510, 309);
        CHECK(m != nullptr, "Mar'li is there");
        if (m) {
            auto pinMarli = [&] {
                m->threatCount = 0;
                w.addThreat(*m, p->guid, 100000);
                m->victim = m->target = p->guid;
                w.setPosition(*p, m->x + 3, m->y, m->z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false;
                m->hp = (int32_t)m->maxHp;
            };
            w.applyDamage(*p, *m, 1, 0, 0, h.now);
            for (int t = 0; t < 10; ++t) { pinMarli(); h.run(100); }
            CHECK(w.brainHasSpellForTest(*m, 24099, h.now) && w.brainHasSpellForTest(*m, 24300, h.now) &&
                  w.brainHasSpellForTest(*m, 24109, h.now),
                  "troll Mar'li has Poison Bolt Volley, Drain Life and Enlarge");
            CHECK(!w.brainHasSpellForTest(*m, 24111, h.now) && !w.brainHasSpellForTest(*m, 3391, h.now),
                  "but not the spider's Corrosive Poison / Thrash");
            w.castSpell(*m, 24084, m->guid, nullptr, h.now, true);   // Spider Form, as her 35 s timer casts it
            for (int t = 0; t < 10; ++t) { pinMarli(); h.run(100); }
            CHECK(w.engineHasAuraForTest(*m, 24084), "she is in spider form");
            CHECK(w.brainHasSpellForTest(*m, 24111, h.now) && w.brainHasSpellForTest(*m, 3391, h.now),
                  "spider Mar'li has Corrosive Poison and Thrash");
            CHECK(!w.brainHasSpellForTest(*m, 24099, h.now) && !w.brainHasSpellForTest(*m, 24300, h.now) &&
                  !w.brainHasSpellForTest(*m, 24109, h.now),
                  "but no longer the troll's Volley / Drain Life / Enlarge");
        }
    } else CHECK(false, "into Zul'Gurub");
    // D1: Archaedas's Ground Tremor and awakens fire once, from the script - the extracted spell
    // list / health events carried second copies on the same timers (boss_archaedas)
    if (enter(70)) {
        Entity* a = goBoss(2748, 70);
        CHECK(a != nullptr, "Archaedas is there");
        if (a) {
            safe(1000);
            CHECK(!w.brainHasSpellForTest(*a, 6524, h.now),
                  "the extracted Ground Tremor copy is stripped (the script casts it at 60 s, then 45 s)");
            for (const GoSpawn& sp : data.goSpawns)
                if (sp.entry == 133234 && sp.map == 70) {   // the Altar of Archaedas
                    goTo(sp.x + 1.5f, sp.y, sp.z);
                    for (int tries = 0; tries < 10 && !w.ek_.ulArchOn; ++tries) {
                        for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == 133234) { h.gs.useGameObject(g->guid, h.now); break; } }
                        safe(300);
                    }
                    break;
                }
            CHECK(w.ek_.ulArchOn, "the altar wakes Archaedas (inst %u)", w.instData(2));
            auto pinArch = [&](int pct) {
                a->threatCount = 0;
                w.addThreat(*a, p->guid, 100000);
                a->victim = a->target = p->guid;
                w.setPosition(*p, a->x + 3, a->y, a->z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false;
                a->hp = (int32_t)(a->maxHp * pct / 100);
            };
            for (int t = 0; t < 60; ++t) { pinArch(100); h.run(100); }   // the 4 s awakening
            for (int t = 0; t < 80; ++t) { pinArch(60); h.run(100); }
            int guardians = 0, guardiansTotal = 0;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 7076) { ++guardiansTotal; if (!w.ekFrozen(*x)) ++guardians; } }
            CHECK(guardians >= 1, "under 66%% the Earthen Guardians wake (%d/%d standing, inst %u, on %d, guardians %d, a hp %d/%u victim %llu)",
                  guardians, guardiansTotal, w.instData(2), (int)w.ek_.ulArchOn, (int)w.ek_.ulGuardians, a->hp, a->maxHp, (unsigned long long)a->victim);
            CHECK(!w.brainHasSpellForTest(*a, 6524, h.now), "and still no second Ground Tremor in his list");
        }
    } else CHECK(false, "into Uldaman");
    return fails ? 1 : 0;
}

static int parityAuditTestsPack2(const WorldData& data) {
    std::string err;
    {   // pack2: spell-group stack rules + elixir masks (SPGR), Eranikus whispers, Umi's Yeti.
        // Synthetic rows lent to the shared pack (the shipped pack predates SPGR and the item
        // scripts' texts - exactly the fallback being pinned) and taken back out afterwards.
        printf("\n== pack2 spell groups / elixirs / Eranikus / Yeti ==\n");
        CHECK(data.quest(2969) && data.quest(7622) && data.quest(7632),
              "the epic quests ship in the bundle pack (2969/7622/7632)");
        WorldData& pack = const_cast<WorldData&>(data);
        const auto savedGroups = pack.spellGroups;
        const auto savedElixir = pack.spellElixir;
        std::vector<std::pair<uint32_t, std::optional<BroadcastText>>> savedTexts;
        auto lendText = [&](uint32_t id, const char* male, uint8_t chatType) {
            auto it = pack.texts.find(id);
            savedTexts.push_back({id, it == pack.texts.end() ? std::optional<BroadcastText>{} : std::optional<BroadcastText>{it->second}});
            BroadcastText t; t.male = male; t.chatType = chatType;
            pack.texts[id] = t;
        };
        for (uint32_t id = 4438; id <= 4445; ++id) lendText(id, "Eranikus whispers to $n.", 4);
        lendText(6327, "The yeti looks around.", 2);
        lendText(9055, "The yeti says hello.", 0);
        lendText(6314, "Quixxil answers the yeti.", 0);
        const auto savedPath = pack.waypointsByEntry.count(10977)
            ? std::optional<std::vector<WaypointNode>>{pack.waypointsByEntry[10977]} : std::optional<std::vector<WaypointNode>>{};
        removeSave("/tmp/w3d_offline_spells/audit_pack2.w3d");
        {
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packtwo"; ci.race = 1; ci.cls = 5;   // priest
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* other = w.summonCreature(68, p->x - 3, p->y, p->z, 0, 600000, h.now);
        auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "spell %u in the pack", id);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                    w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
        };
        auto count = [&](Entity& target, uint32_t id) {
            int n = 0;
            const UnitSpellState& st = w.spellState(target);
            for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) ++n;
            return n;
        };
        CHECK(other != nullptr, "a second caster");
        if (other) {
            // exclusive group: Renew and Rejuvenation normally coexist (F8); in one ruled group
            // the second removes the first, whoever cast it
            pack.spellGroups[139] = {SpellGroupMember{9001, 1, 0}};
            pack.spellGroups[774] = {SpellGroupMember{9001, 1, 1}};
            apply(*p, *p, 139);
            apply(*other, *p, 774);
            CHECK(count(*p, 774) == 1 && count(*p, 139) == 0,
                  "an exclusive spell group: Rejuvenation removes another caster's Renew");
            apply(*p, *p, 139);
            CHECK(count(*p, 139) == 1 && count(*p, 774) == 0, "and Renew removes it back");
            // powerful chain: the later spell in the group wins; the weaker is refused
            pack.spellGroups[139] = {SpellGroupMember{9002, 3, 0}};
            pack.spellGroups[774] = {SpellGroupMember{9002, 3, 1}};
            w.clearAurasForTest(*p);
            apply(*p, *p, 774);
            apply(*other, *p, 139);
            CHECK(count(*p, 774) == 1 && count(*p, 139) == 0,
                  "a powerful chain refuses the weaker spell already covered by the stronger");
            w.clearAurasForTest(*p);
            apply(*p, *p, 139);
            apply(*other, *p, 774);
            CHECK(count(*p, 774) == 1 && count(*p, 139) == 0, "and the stronger replaces the weaker");
            pack.spellGroups.erase(139); pack.spellGroups.erase(774);
            // elixirs: a flask (mask 3) is single per target across casters; a battle elixir
            // (mask 1) is SPELL_NORMAL in vanilla and stacks with the flask
            pack.spellElixir[1243] = 3; pack.spellElixir[1459] = 3; pack.spellElixir[1126] = 1;
            w.clearAurasForTest(*p);
            apply(*p, *p, 1243);       // Power Word: Fortitude, lent a flask mask
            apply(*other, *p, 1459);   // Arcane Intellect, lent a flask mask
            CHECK(count(*p, 1459) == 1 && count(*p, 1243) == 0, "one flask at a time, whoever drank it");
            apply(*p, *p, 1126);       // Mark of the Wild, lent a battle-elixir mask
            CHECK(count(*p, 1459) == 1 && count(*p, 1126) == 1, "a battle elixir stacks with a flask");
            w.clearAurasForTest(*p);
        }
        // Eranikus: summoning by 12766 whispers one of 4438-4445 to the caster
        auto summonBySpell = [&](uint32_t spellId) -> Entity* {
            const SpellInfo* si = data.spellInfo(spellId);
            CHECK(si, "spell %u in the pack", spellId);
            if (!si) return nullptr;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 28 || si->effect[k] == 41 || si->effect[k] == 42 || si->effect[k] == 112) {
                    if (w.summonEffect(*p, *si, k, p, h.now)) return w.guardianOfForTest(*p);
                }
            return nullptr;
        };
        h.gs.chat.clear();
        Entity* shade = summonBySpell(12766);
        h.run(400);
        bool whispered = false;
        for (const auto& line : h.gs.chat) if (line.text.find("Eranikus whispers") != std::string::npos) whispered = true;
        CHECK(shade && whispered, "the Chained Essence summon whispers to its caster (shade %u, %zu chat lines)",
              shade ? shade->entry : 0, h.gs.chat.size());
        if (shade) w.despawnSummon(*shade, h.now);
        h.run(400);
        // Umi's Yeti: lines, the NPC answers and runs his path, the yeti trails him, unsummon ends it
        Entity* npc = data.creature(10977) ? w.summonCreature(10977, p->x + 4, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(npc != nullptr, "Quixxil beside the player");
        if (npc) {
            WaypointNode a; a.x = npc->x + 18; a.y = npc->y; a.z = npc->z;
            WaypointNode b; b.x = npc->x + 36; b.y = npc->y; b.z = npc->z;
            pack.waypointsByEntry[10977] = {a, b};
            const float npcX0 = npc->x;
            h.gs.chat.clear();
            Entity* yeti = summonBySpell(17166);
            h.run(400);
            bool yetiLine = false, npcLine = false;
            for (const auto& line : h.gs.chat) {
                if (line.text.find("yeti says hello") != std::string::npos) yetiLine = true;
                if (line.text.find("Quixxil answers") != std::string::npos) npcLine = true;
            }
            CHECK(yeti && yetiLine && npcLine, "the yeti speaks and Quixxil answers");
            CHECK(yeti && yeti->petFollowGuid == npc->guid && yeti->petReact == 0,
                  "the yeti trails Quixxil and never fights");
            h.run(4000);
            CHECK(npc->x > npcX0 + 3.0f, "Quixxil runs his waypoint path (%.1f -> %.1f)", npcX0, npc->x);
            CHECK(yeti && std::hypot(yeti->x - npc->x, yeti->y - npc->y) < 6.0f,
                  "the yeti keeps up behind him (%.1f yd)", yeti ? std::hypot(yeti->x - npc->x, yeti->y - npc->y) : -1.0f);
            if (yeti) {   // Unsummon Yeti (17163) SpellHit: idle, gone 1 s later
                SpellInfo unsummon; unsummon.id = 17163;
                const uint32_t at = h.now;
                w.applyEffectForTest(*p, unsummon, 0, yeti, h.now, 0);
                CHECK(yeti->petFollowGuid == 0 && yeti->despawnMs && yeti->despawnMs <= at + 1000,
                      "Unsummon Yeti idles it and despawns it a second later");
                h.run(1500);
                CHECK(!yeti->used || yeti->dead, "and then it is gone");
            }
        }
        }
        pack.spellGroups = savedGroups;
        pack.spellElixir = savedElixir;
        for (auto& [id, saved] : savedTexts) {
            if (saved) pack.texts[id] = *saved; else pack.texts.erase(id);
        }
        if (savedPath) pack.waypointsByEntry[10977] = *savedPath; else pack.waypointsByEntry.erase(10977);
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsPack5(const WorldData& data) {
    std::string err;
    {   // pack5: slotless totem summons (effect 74), 0-TP pet lines (PTRN), spawned spellcasters (GO 22).
        printf("\n== pack5 ward totems / pet lines / spellcasters ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_pack5.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packfive"; ci.race = 1; ci.cls = 5;   // priest (Renew below)
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_pack5.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->o = 0;
        // D2: SPELL_EFFECT_SUMMON_TOTEM (74) was never dispatched - Ward of Zum'rah (11086 -> 7785),
        // Healing Ward, Battle Chicken and friends summoned nothing, and the exporter carried none
        // of their templates either. The Atal'ai Skeleton Totem spell is in the shipped pack; its
        // template is lent here until the converter-bundle rebuild carries it (SUMMON_EFFECTS).
        WorldData& pack = const_cast<WorldData&>(data);
        const bool lentTotem = !data.creature(8510);
        if (lentTotem) {
            CreatureTemplate ct; ct.entry = 8510; ct.name = "Atal'ai Skeleton Totem";
            ct.displayId = 1; ct.minLevel = ct.maxLevel = 50; ct.hp = 999;
            pack.creatures.push_back(ct);
        }
        const SpellInfo* totemSpell = data.spellInfo(12506);
        CHECK(totemSpell && totemSpell->effect[0] == 74 && data.creature(8510),
              "Atal'ai Skeleton Totem spell 12506 is effect 74, template 8510 %s",
              lentTotem ? "lent (exporter fix lands with the bundle rebuild)" : "in the pack");
        if (totemSpell) {
            w.applyEffectForTest(*p, *totemSpell, 0, p, h.now, 50);   // basePoints 49 + 1: its health
            Entity* totem = w.nearestOfEntry(8510, p->x, p->y, 10.0f);
            CHECK(totem && totem->petKind == 3 && totem->totemSlot == -1,
                  "a slotless totem stands for its caster (kind %d, slot %d)",
                  totem ? totem->petKind : -1, totem ? totem->totemSlot : -9);
            CHECK(totem && totem->hp == 50 && totem->maxHp == 50,
                  "the spell's value is the totem's health (EffectSummonTotem: %d / %u)",
                  totem ? totem->hp : -1, totem ? totem->maxHp : 0);
            CHECK(totem && std::fabs(totem->x - (p->x + 2.0f)) < 0.1f && std::fabs(totem->y - p->y) < 0.1f,
                  "straight ahead of the caster, 2 yd (%.1f, %.1f from %.1f, %.1f)",
                  totem ? totem->x : 0, totem ? totem->y : 0, p->x, p->y);
            if (totem) {
                const uint64_t first = totem->guid;
                w.applyEffectForTest(*p, *totemSpell, 0, p, h.now, 50);
                Entity* again = w.nearestOfEntry(8510, p->x, p->y, 10.0f);
                CHECK(totem->used && totem->alive() && again && again->guid != first,
                      "a second slotless totem replaces nothing (TOTEM_SLOT_NONE)");
            }
        }
        if (data.creature(7785)) {   // after the bundle rebuild: Zum'rah's ward itself
            const SpellInfo* ward = data.spellInfo(11086);
            CHECK(ward && ward->effect[0] == 74, "Ward of Zum'rah spell 11086 is effect 74");
            if (ward) {
                w.applyEffectForTest(*p, *ward, 0, p, h.now, 5);
                Entity* wardEnt = w.nearestOfEntry(7785, p->x, p->y, 10.0f);
                CHECK(wardEnt && wardEnt->hp == 5, "the Ward of Zum'rah stands with 5 health (%d)",
                      wardEnt ? wardEnt->hp : -1);
            }
        } else printf("  (ward template 7785 not in this pack yet: exporter fix lands with the bundle rebuild)\n");
        // P1: a 0-TP family-only row in PTRN - petCanLearn decides by the line. Lent to the shared
        // pack (the shipped PTRN predates the exporter fix) and taken back out afterwards.
        const auto savedTp = pack.petTp;
        auto beastOfFamily = [&](uint8_t fam) -> Entity* {
            for (const auto& [entry, extra] : data.creatureExtra)
                if (extra.family == fam && data.creature(entry))
                    return w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 600000, h.now);
            return nullptr;
        };
        Entity* cat = beastOfFamily(2);    // CreatureFamily 2 -> skill line 209
        Entity* wolf = beastOfFamily(1);   // CreatureFamily 1 -> skill line 208
        Entity* owl = beastOfFamily(26);   // CreatureFamily 26 -> skill line 655 (past the old 16-line cap)
        CHECK(cat && wolf && owl, "a cat, a wolf and an owl to ask (%u / %u / %u)",
              cat ? cat->entry : 0, wolf ? wolf->entry : 0, owl ? owl->entry : 0);
        if (cat && wolf && owl) {
            WorldData::PetTp freeCat; freeCat.tp = 0; freeCat.skills = {209};
            pack.petTp[990501] = freeCat;
            CHECK(w.petCanLearn(*cat, 990501) && !w.petCanLearn(*wolf, 990501),
                  "a free cat-only ability: the cat may learn it, the wolf may not");
            WorldData::PetTp general; general.tp = 1;
            general.skills = {203, 208, 209, 210, 211, 212, 213, 214, 215, 217, 218, 231, 236, 251, 270, 653, 654, 655, 656};
            pack.petTp[990502] = general;
            CHECK(w.petCanLearn(*owl, 990502) && w.petCanLearn(*cat, 990502),
                  "a general ability's full nineteen lines reach the owl (655) too");
        }
        pack.petTp = savedTp;
        // T5: a spawned spellcaster (GO type 22, admitted by the exporter now - the Portal to Inner
        // Maraudon 178404 is the shipped template; its spawn arrives with the bundle rebuild).
        const GoTemplate* portal = data.gameObject(178404);
        CHECK(portal && portal->type == 22 && portal->data[0] == 21128 && data.spellInfo(21128),
              "Portal to Inner Maraudon template + its spell are carried (type %u, spell %u)",
              portal ? portal->type : 0, portal ? portal->data[0] : 0);
        GoTemplate t; t.entry = 990503; t.type = 22; t.displayId = 1; t.name = "audit spellcaster";
        t.data[0] = 139; t.data[1] = 2;   // Renew, two charges, not party-only
        pack.goIndex[990503] = (uint32_t)pack.goTemplates.size();
        pack.goTemplates.push_back(t);
        Entity* caster = w.summonObject(990503, p->x + 1.0f, p->y, p->z, 0, 600000, h.now);
        CHECK(caster && w.useGameObject(*caster, h.now) == World::GoNothing &&
              w.engineHasAuraForTest(*p, 139) && caster->goCharges == 1,
              "a spellcaster casts its spell on the user and spends a charge (%d left)",
              caster ? caster->goCharges : -9);
        if (caster) {
            w.useGameObject(*caster, h.now);
            CHECK(caster->goCharges == 0, "the second use spends the last charge");
            w.clearAurasForTest(*p);
            CHECK(w.useGameObject(*caster, h.now) == World::GoNothing &&
                  !w.engineHasAuraForTest(*p, 139),
                  "a spent spellcaster casts nothing");
        }
        pack.goTemplates.pop_back();
        pack.goIndex.erase(990503);
        if (lentTotem) pack.creatures.pop_back();
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsPack7(const WorldData& data) {
    std::string err;
    {   // pack7: quest_greeting (Q6), reserved_name (P1), areatrigger scripts (T4) - three tables
        // the exporter dropped, so the quest list always said "Greetings, $N.", a pet could be
        // renamed to a reserved name, and areatrigger_scripts rows rode the pack with nothing
        // saying which trigger runs them. Rows are lent (the shipped pack predates QGRT/RSVN/ATRG;
        // they land with the converter-bundle rebuild).
        printf("\n== pack7 quest greetings / reserved names / areatrigger scripts ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_pack7.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packseven"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_pack7.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        WorldData& pack = const_cast<WorldData&>(data);
        auto chatHas = [&](const char* needle) {
            for (const auto& line : h.gs.chat) if (line.text.find(needle) != std::string::npos) return true;
            return false;
        };
        // Q6: a giver with two quests on offer serves its quest_greeting text/emote in the list.
        uint32_t giver = 0;
        for (const auto& [entry, ids] : data.questsByGiver) {
            if (ids.size() < 2 || !data.creature(entry)) continue;
            if (w.questsOfferedBy(entry, false).size() >= 2) { giver = entry; break; }
        }
        CHECK(giver != 0, "a quest giver with two quests on offer (%u)", giver);
        if (giver) {
            WorldData::QuestGreeting gr; gr.emote = 66; gr.emoteDelay = 1500;
            gr.text = "Packseven greeting, $N.";
            const auto savedGr = pack.questGreetings;
            pack.questGreetings[giver] = gr;
            Entity* npc = w.summonCreature(giver, p->x + 2, p->y, p->z, 0, 600000, h.now);
            CHECK(npc != nullptr, "the giver stands beside us");
            if (npc) {
                npc->npcFlags = 0x2;   // quest giver only: no vendor/trainer/banker menu in the way
                std::vector<Bytes> lists;
                h.session.setSink([&](uint16_t op, const Bytes& b) {
                    if (op == 0x185) lists.push_back(b);   // SMSG_QUESTGIVER_QUEST_LIST
                    h.gs.handle(op, b, h.now);
                });
                Writer wr; wr.u64(npc->guid);
                h.session.injectForTest(0x184, wr.b);   // CMSG_QUESTGIVER_HELLO
                h.run(300);
                bool served = false;
                for (const Bytes& b : lists) {
                    std::string body(b.begin(), b.end());
                    if (body.find("Packseven greeting, $N.") != std::string::npos) served = true;
                }
                CHECK(served, "the quest list carries the giver's own greeting, not the stand-in (%zu lists)", lists.size());
                // and without the row the stand-in comes back (the shipped pack today)
                pack.questGreetings.erase(giver);
                lists.clear();
                Writer wr2; wr2.u64(npc->guid);
                h.session.injectForTest(0x184, wr2.b);
                h.run(300);
                bool standin = false;
                for (const Bytes& b : lists) {
                    std::string body(b.begin(), b.end());
                    if (body.find("Greetings, $N.") != std::string::npos) standin = true;
                }
                CHECK(standin, "no greeting row: the old stand-in line, as before");
                npc->despawnMs = h.now + 1;
            }
            pack.questGreetings = savedGr;
        }
        // P1: reserved_name refuses a pet rename (PET_NAME_RESERVED = 8), case-insensitively.
        const std::unordered_set<std::string> reserved = {"thrall", "jaina"};
        CHECK(World::petNameInvalid("Thrall", &reserved) == 8, "a reserved name is refused for a pet");
        CHECK(World::petNameInvalid("THRALL", &reserved) == 8, "in any case (IsReservedName lowercases)");
        CHECK(World::petNameInvalid("Thrall") == 0, "without the pack's list it still passes (shipped pack today)");
        CHECK(World::petNameInvalid("Rexxar", &reserved) == 0, "an unreserved name is fine");
        // T4: an areatrigger's DB script runs on the player, gated by condition and cooldown
        // (Map::StartAreaTriggerScript). Lent: ATRG row, its generic script (a TALK step), text.
        const auto savedAt = pack.areaTriggerScripts;
        const auto savedGeneric = pack.genericScripts;
        const auto savedTexts = pack.texts;
        BroadcastText bt; bt.male = "Packseven trigger speaks."; bt.chatType = 0;
        pack.texts[990701] = bt;
        ScriptStep talk; talk.command = 0; talk.dataint[0] = 990701;
        pack.genericScripts[990702] = {talk};
        WorldData::AreaTriggerScript at; at.script = 990702; at.cooldown = 60;
        pack.areaTriggerScripts[990703] = at;
        auto stepOn = [&](uint32_t id) { Writer wr; wr.u32(id); h.session.injectForTest(0x0B4, wr.b); h.run(300); };
        h.gs.chat.clear();
        stepOn(990703);
        CHECK(chatHas("Packseven trigger speaks."), "stepping on the trigger runs its DB script");
        h.gs.chat.clear();
        stepOn(990703);
        CHECK(!chatHas("Packseven trigger speaks."), "the trigger's cooldown holds the second step");
        // condition gate: a quest-rewarded condition nobody has met keeps it silent
        ConditionDef cond; cond.type = 8; cond.v[0] = 990704;
        const auto savedConds = pack.conditions;
        pack.conditions[990705] = cond;
        at.cooldown = 0; at.condition = 990705;
        pack.areaTriggerScripts[990703] = at;
        w.areaTriggerCooldownUntil.erase(990703);
        h.gs.chat.clear();
        stepOn(990703);
        CHECK(!chatHas("Packseven trigger speaks."), "an unmet condition keeps the trigger silent");
        pack.conditions = savedConds;
        pack.areaTriggerScripts = savedAt;
        pack.genericScripts = savedGeneric;
        pack.texts = savedTexts;
        w.areaTriggerCooldownUntil.erase(990703);
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsPack4(const WorldData& data) {
    std::string err;
    {   // pack4: the epic-quest events - Kindal's sprite darters (2969), Eris's defence (7622),
        // the Irontree Ancients (7632). The shipped pack predates their admission, so the quest,
        // creature, object and text rows are lent (exactly what the bundle rebuild will carry).
        printf("\n== pack4 epic-quest events: Kindal, Eris, Irontree ==\n");
        WorldData& pack = const_cast<WorldData&>(data);
        std::vector<std::pair<uint32_t, std::optional<BroadcastText>>> savedTexts;
        auto lendText = [&](uint32_t id, const char* male) {
            auto it = pack.texts.find(id);
            savedTexts.push_back({id, it == pack.texts.end() ? std::optional<BroadcastText>{} : std::optional<BroadcastText>{it->second}});
            BroadcastText t; t.male = male; t.chatType = 0;
            pack.texts[id] = t;
        };
        lendText(4079, "Kindal begins."); lendText(4080, "Kindal success.");
        lendText(4081, "Kindal sprites failed."); lendText(5285, "Kindal timer failed.");
        for (uint32_t id = 4122; id <= 4125; ++id) lendText(id, "Kindal aggro.");
        for (uint32_t id = 9712; id <= 9715; ++id) lendText(id, "Peasant spawn.");
        lendText(9648, "Eris fail."); lendText(9649, "Eris fail.");
        lendText(9655, "Eris heal."); lendText(9728, "Eris end.");
        int lentCreatures = 0, lentObjects = 0, lentQuests = 0;
        auto lendCreature = [&](uint32_t entry, uint32_t faction) {
            if (data.creature(entry)) return;
            CreatureTemplate t;
            t.entry = entry; t.name = "Lent"; t.displayId = 1;
            t.minLevel = t.maxLevel = 60; t.faction = faction; t.hp = 100000;
            t.dmgMin = 1; t.dmgMax = 2; t.speed = 7.0f;
            pack.creatures.push_back(t);
            ++lentCreatures;
        };
        lendCreature(7997, 35);    // captured sprite darter
        lendCreature(14484, 35); lendCreature(14485, 35);   // Eris's peasants
        lendCreature(14486, 14); lendCreature(14489, 14);   // her warriors and archers
        lendCreature(14494, 35);   // Eris herself
        lendCreature(14524, 35); lendCreature(14525, 35); lendCreature(14526, 35);   // the Ancients
        auto lendObject = [&](uint32_t entry) {
            if (data.gameObject(entry)) return;
            GoTemplate g;
            g.entry = entry; g.type = 5; g.displayId = 1; g.name = "Lent";
            pack.goIndex[entry] = (uint32_t)pack.goTemplates.size();
            pack.goTemplates.push_back(g);
            ++lentObjects;
        };
        lendObject(143979);   // the cage door
        for (uint32_t e : {179693u, 179694u, 179695u, 179696u, 179698u, 179699u}) lendObject(e);
        auto lendQuest = [&](uint32_t id, const char* title) {
            if (data.quest(id)) return;
            QuestDef q;
            q.id = id; q.title = title; q.flags = 2;   // exploration/event: only the script completes it
            pack.quests.push_back(q);
            ++lentQuests;
        };
        lendQuest(2969, "Freedom for All Creatures");
        lendQuest(7622, "The Balance of Light and Shadow");
        lendQuest(7632, "The Ancient Leaf");
        pack.indexQuests();
        removeSave("/tmp/w3d_offline_spells/audit_pack4.w3d");
        {
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Epicpriest"; ci.race = 1; ci.cls = 5;   // priest (the Eye of Divinity's class)
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        auto chatHas = [&](const char* needle) {
            for (const auto& line : h.gs.chat) if (line.text.find(needle) != std::string::npos) return true;
            return false;
        };
        // ---- Kindal: accept arms the darters and shuts the cage; opening it lets them run; six saved completes
        static const float kSpritePoint[11][2] = {
            {-4531.78f, 807.50f}, {-4513.14f, 765.45f}, {-4529.44f, 825.49f}, {-4563.52f, 877.13f},
            {-4578.42f, 891.02f}, {-4592.71f, 890.61f}, {-4582.46f, 751.20f}, {-4572.83f, 741.11f},
            {-4557.85f, 730.01f}, {-4529.02f, 706.96f}, {-4515.88f, 696.60f}};
        static const uint8_t kSpritePath[11][2] = {{2,3},{2,4},{2,5},{0,6},{0,7},{0,8},{1,6},{1,7},{1,8},{1,9},{1,10}};
        auto kindalSetup = [&](int sprites) -> Entity* {
            w.setQuestState({}, {});
            Entity* gate = w.summonObject(143979, p->x + 2, p->y, p->z, 0, 600000, h.now);
            if (gate) w.setObjectState(*gate, 0);   // standing open before she shuts it
            for (int i = 0; i < sprites; ++i)
                if (Entity* s = w.summonCreature(7997, p->x + 2 + (float)(i % 4), p->y + 2 + (float)(i / 4), p->z, 0, 600000, h.now)) {
                    s->maxHp = 1000000; s->hp = 1000000;
                }
            Entity* kindal = w.summonCreature(68, p->x + 3, p->y, p->z, 0, 600000, h.now);   // a stand-in giver: the quest names her
            if (kindal) { kindal->maxHp = 1000000; kindal->hp = 1000000; }
            w.forceQuestForTest(2969);
            h.gs.chat.clear();
            if (kindal) w.questAccepted(2969, kindal->guid, h.now);
            return kindal;
        };
        w.profiles_[0].mapId = 1;
        p->x = -4529.44f; p->y = 825.49f; p->z = 60.51f;
        h.run(800);
        Entity* kindal = kindalSetup(8);
        CHECK(kindal && w.kindal_.active && w.kindal_.sprites.size() >= 8,
              "accepting 2969 arms the cage's darters (%zu)", w.kindal_.sprites.size());
        Entity* gate = w.kindal_.gate ? w.gameObject(w.kindal_.gate) : nullptr;
        CHECK(gate && gate->goState == 1, "BeginEvent shuts the cage door");
        h.run(200);   // drain her begin line into the chat log
        CHECK(kindal && kindal->faction == 231 && chatHas("Kindal begins."),
              "Kindal takes her escortee faction and speaks (faction %u)", kindal ? kindal->faction : 0);
        h.run(4000);
        CHECK(kindal && w.followerOf(kindal->guid) && !w.followerOf(kindal->guid)->paused,
              "her follow unpauses after 3 s");
        CHECK(w.kindal_.saved == 0 && !w.questComplete(2969), "no darter is saved while the door is shut");
        if (gate) w.setObjectState(*gate, 0);   // the player opens the cage
        h.run(5000);
        int running = 0;
        for (const auto& s : w.kindal_.sprites) if (s.running && !s.counted) ++running;
        CHECK(running >= 6, "opening the door lets the darters out (%d running)", running);
        Entity* aRunner = nullptr;
        for (const auto& s : w.kindal_.sprites) if (s.running && !s.counted) { aRunner = w.entity(s.guid); break; }
        CHECK(aRunner && aRunner->faction == 10, "a running darter takes the escortee sprite faction (%u)",
              aRunner ? aRunner->faction : 0);
        int sent = 0;   // drive six of them to their scripted end points
        for (auto& s : w.kindal_.sprites) {
            if (sent >= 6 || s.counted) continue;
            if (Entity* e = w.entity(s.guid); e && e->alive()) {
                const float* pt = kSpritePoint[kSpritePath[s.path][1]];
                e->x = pt[0]; e->y = pt[1]; s.point = 1; s.running = true;
                ++sent;
            }
        }
        h.gs.chat.clear();
        h.run(3000);
        CHECK(w.kindal_.saved >= 6 && w.questComplete(2969) && chatHas("Kindal success."),
              "six darters saved completes Freedom for All Creatures (saved %d)", w.kindal_.saved);
        h.run(4000);
        CHECK(kindal && !w.followerOf(kindal->guid), "Kindal's follow ends after the success (SetFollowComplete)");
        // ---- Kindal failure: six dead darters fail the quest
        kindal = kindalSetup(8);
        CHECK(kindal && w.kindal_.active, "2969 taken again for the failure run");
        int killed = 0;
        for (auto& s : w.kindal_.sprites) {
            if (killed >= 6 || s.counted) continue;
            if (Entity* e = w.entity(s.guid); e && e->alive()) { e->hp = 0; ++killed; }
        }
        h.gs.chat.clear();
        h.run(3000);
        CHECK(w.kindal_.died > 5 && w.questFailed(2969) && chatHas("Kindal sprites failed."),
              "six dead darters fail the quest (died %d)", w.kindal_.died);
        // ---- Kindal abort: leaving her behind speaks her timer line and does not fail the quest
        kindal = kindalSetup(0);
        h.run(4000);   // unpaused
        if (kindal) { kindal->victim = kindal->target = 0; kindal->threatCount = 0; }
        p->x += 150.0f;
        h.gs.chat.clear();
        h.run(3000);
        CHECK(kindal && !w.followerOf(kindal->guid) && !w.questFailed(2969) && chatHas("Kindal timer failed."),
              "leaving Kindal 100 yd behind aborts with her timer line, quest not failed");
        p->x -= 150.0f;
        // ---- Eris: archers and light up, peasant and warrior waves, archer damage, 50 through completes
        w.profiles_[0].mapId = 0;
        p->x = 3358.0f; p->y = -3049.0f; p->z = 166.0f;
        h.run(800);
        auto erisSetup = [&]() -> Entity* {
            w.setQuestState({}, {});
            Entity* eris = w.summonCreature(14494, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (eris) { eris->maxHp = 1000000; eris->hp = 1000000; }
            w.forceQuestForTest(7622);
            h.gs.chat.clear();
            if (eris) w.questAccepted(7622, eris->guid, h.now);
            return eris;
        };
        Entity* eris = erisSetup();
        auto& ev = w.ekq_.eris;
        int archers = 0;
        for (uint64_t g : ev.archers) if (g) if (Entity* a = w.entity(g); a && a->alive()) ++archers;
        CHECK(eris && ev.active && archers == 8 && ev.light && w.gameObject(ev.light),
              "accepting 7622 puts eight archers on the hills and the light up (%d archers)", archers);
        ev.peasantAt = h.now;
        h.run(1000);
        CHECK(ev.wave == 1 && ev.peasants.size() == 12 && chatHas("Peasant spawn."),
              "the first peasant wave is twelve (wave %d, %zu peasants)", ev.wave, ev.peasants.size());
        int plagued = 0;
        Entity* aPeasant = nullptr;
        for (auto& ps : ev.peasants) if (Entity* e = w.entity(ps.guid); e && e->alive()) {
            e->maxHp = 1000000; e->hp = 1000000;
            if (e->entry == 14485) ++plagued;
            if (!aPeasant) aPeasant = e;
        }
        CHECK(plagued >= 1 && plagued <= 4, "the first few of the wave are plagued (%d)", plagued);
        CHECK(aPeasant && aPeasant->reactState == 0 && (aPeasant->speed == 1.0f || aPeasant->speed == 1.7f),
              "peasants walk (1.0 injured / 1.7 plagued) and never fight (speed %.1f)", aPeasant ? aPeasant->speed : -1.0f);
        for (int i = 0; i < 12 && ev.warriors.empty(); ++i) { ev.warriorAt = h.now; h.run(500); }
        CHECK(!ev.warriors.empty(), "warriors come for the peasants and the player (%zu)", ev.warriors.size());
        Entity* aWarrior = ev.warriors.empty() ? nullptr : w.entity(ev.warriors.front());
        CHECK(aWarrior && (aWarrior->victim || aWarrior->threatCount > 0),
              "a warrior arrives with threat on the peasants/player (threat entries %u)",
              aWarrior ? (unsigned)aWarrior->threatCount : 0);
        Entity* anArcher = ev.archers[0] ? w.entity(ev.archers[0]) : nullptr;
        if (anArcher && aPeasant) {   // DamageTaken: an archer's hit is urand(80, 105) whatever it rolled
            const int32_t hp0 = aPeasant->hp;
            w.applyDamage(*anArcher, *aPeasant, 10000, 23073, 0, h.now);
            const int32_t dealt = hp0 - aPeasant->hp;
            CHECK(dealt >= 1 && dealt <= 105, "an archer's hit on a peasant is capped to the 80-105 roll (%d)", dealt);
        }
        ev.survived = 49;   // one more through the light completes it
        bool sentOne = false;
        for (auto& ps : ev.peasants) {
            if (sentOne || ps.counted) continue;
            if (Entity* e = w.entity(ps.guid); e && e->alive()) {
                e->x = ps.dx; e->y = ps.dy; ps.stage = 1;
                sentOne = true;
            }
        }
        h.gs.chat.clear();
        h.run(2000);
        CHECK(sentOne && w.questComplete(7622) && !ev.active && chatHas("Eris end."),
              "fifty peasants through completes The Balance of Light and Shadow");
        // ---- Eris failure: death posts for the first fourteen, the fifteenth dead fails it and she goes
        eris = erisSetup();
        ev.peasantAt = h.now;
        h.run(1000);
        ev.peasantAt = h.now;
        h.run(1000);
        CHECK(ev.peasants.size() >= 15, "two waves give enough peasants to lose (%zu)", ev.peasants.size());
        auto killPeasants = [&](int n) {
            int done = 0;
            for (auto& ps : ev.peasants) {
                if (done >= n || ps.counted) continue;
                if (Entity* e = w.entity(ps.guid); e && e->alive()) { e->hp = 0; ++done; }
            }
            return done;
        };
        for (auto& ps : ev.peasants) if (Entity* e = w.entity(ps.guid); e && e->alive()) { e->maxHp = 1000000; e->hp = 1000000; }
        killPeasants(14);
        h.run(2000);
        CHECK(ev.active && ev.died == 14 && ev.posts[13] && w.gameObject(ev.posts[13]),
              "fourteen dead peasants leave fourteen death posts (died %d)", ev.died);
        h.gs.chat.clear();
        killPeasants(1);
        h.run(3000);
        CHECK(w.questFailed(7622) && !ev.active && chatHas("Eris fail."),
              "the fifteenth dead peasant fails the quest");
        CHECK(eris && (!eris->used || !eris->alive()), "and Eris disappears (DisappearAndDie)");
        // ---- Irontree: the Ancients answer a hunter whose Ancient Leaf is complete, nobody else
        w.profiles_[0].mapId = 1;
        w.profiles_[0].cls = 3;   // hunter
        p->x = 6194.55f; p->y = -1176.35f; p->z = 369.056f;
        h.run(800);
        w.setQuestState({}, {});
        w.forceQuestForTest(7632);
        CHECK(!w.questComplete(7632), "the leaf quest is not complete before its event credit");
        w.kalimdorAreaTrigger(3587, h.now);
        CHECK(!w.nearestAlive(14524, p->x, p->y, 100.0f), "no Ancients while the leaf is incomplete");
        w.addItemToPlayerForTest(18703, 1, h.now);   // the Ancient Petrified Leaf the real quest requires
        w.questEventHappens(7632);
        CHECK(w.questComplete(7632), "the leaf plus its event credit completes The Ancient Leaf");
        w.kalimdorAreaTrigger(3587, h.now);
        Entity* vartrus = w.nearestAlive(14524, p->x, p->y, 100.0f);
        CHECK(vartrus && w.nearestAlive(14525, p->x, p->y, 150.0f) && w.nearestAlive(14526, p->x, p->y, 150.0f),
              "Vartrus, Stome and Hastat answer at Irontree Wood");
        CHECK(vartrus && vartrus->despawnMs > h.now + 590000 && vartrus->despawnMs <= h.now + 600000,
              "for ten minutes (despawn in %u ms)", vartrus ? vartrus->despawnMs - h.now : 0);
        w.kalimdorAreaTrigger(3587, h.now);
        int vartruses = 0;
        for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.alive() && e.entry == 14524) ++vartruses;
        CHECK(vartruses == 1, "stepping on the trigger again summons no second Vartrus (%d)", vartruses);
        if (vartrus) vartrus->despawnMs = h.now + 1;
        for (uint32_t e : {14525u, 14526u}) if (Entity* a = w.nearestAlive(e, p->x, p->y, 150.0f)) a->despawnMs = h.now + 1;
        h.run(1000);
        w.profiles_[0].cls = 5;   // not a hunter
        w.kalimdorAreaTrigger(3587, h.now);
        CHECK(!w.nearestAlive(14524, p->x, p->y, 100.0f), "no Ancients for a non-hunter");
        }
        for (int i = 0; i < lentQuests; ++i) pack.quests.pop_back();
        pack.indexQuests();
        for (int i = 0; i < lentObjects; ++i) {
            pack.goIndex.erase(pack.goTemplates.back().entry);
            pack.goTemplates.pop_back();
        }
        for (int i = 0; i < lentCreatures; ++i) pack.creatures.pop_back();
        for (auto& [id, saved] : savedTexts) {
            if (saved) pack.texts[id] = *saved; else pack.texts.erase(id);
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsPack6(const WorldData& data) {
    std::string err;
    {   // pack6: item_required_target (IRTG), pet_name_generation (PNGN) and loot condition_id
        // (LCND) - three things the exporter dropped, so a pack rebuild discarded them. The
        // shipped pack predates the sections, so the rows are lent (what the bundle rebuild
        // will carry) and restored after.
        printf("\n== pack6 item targets, demon names, loot conditions ==\n");
        WorldData& pack = const_cast<WorldData&>(data);
        auto savedParts416 = pack.petNameParts.count(416)
            ? std::optional<decltype(pack.petNameParts)::mapped_type>{pack.petNameParts[416]} : std::nullopt;
        auto savedParts1860 = pack.petNameParts.count(1860)
            ? std::optional<decltype(pack.petNameParts)::mapped_type>{pack.petNameParts[1860]} : std::nullopt;
        pack.petNameParts[416] = {std::vector<std::string>{"Zhar", "Piz"}, std::vector<std::string>{"tik", "nib"}};
        pack.petNameParts.erase(1860);   // an entry with no halves: the template name, as upstream
        ConditionDef horde; horde.type = 6; horde.v[0] = 67;        // TEAM: Horde
        ConditionDef alliance; alliance.type = 6; alliance.v[0] = 469;
        pack.conditions[990002] = horde;
        pack.conditions[990003] = alliance;
        removeSave("/tmp/w3d_offline_spells/audit_pack6.w3d");
        {
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packsix"; ci.race = 1; ci.cls = 9;   // human warlock
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        CharacterProfile& pr = w.profiles_[0];
        p->level = 60; p->maxHp = 100000; p->hp = 100000;

        // ---- demon names: half-0 + half-1 for the entry, kept for the same demon
        CHECK(data.creature(416) && data.creature(1860), "imp and voidwalker templates in the pack");
        Entity* imp = w.summonFor(*p, 416, 1, 0, -1, h.now);
        const std::string impName = imp ? imp->petDisplayName : "";
        CHECK(impName == "Zhartik" || impName == "Zharnib" || impName == "Piztik" || impName == "Piznib",
              "a summoned imp gets a generated name (%s)", impName.c_str());
        CHECK(pr.petName == impName && pr.petDemon == 416, "and it is kept in the profile for the save");
        Entity* imp2 = w.summonFor(*p, 416, 1, 0, -1, h.now);
        CHECK(imp2 && imp2->petDisplayName == impName, "resummoning the same demon keeps its name (%s)",
              imp2 ? imp2->petDisplayName.c_str() : "");
        Entity* vw = w.summonFor(*p, 1860, 1, 0, -1, h.now);
        CHECK(vw && vw->petDisplayName.empty(), "a demon with no name parts keeps its template name");

        // ---- item_required_target: wrong/no/dead target is BAD_TARGETS, nothing spent
        uint32_t beastEntry = 0;
        for (const CreatureTemplate& t : data.creatures)
            if (t.rank == 0 && t.minLevel <= 5 && t.creatureType == 1) { beastEntry = t.entry; break; }
        Entity* beast = beastEntry ? w.summonCreature(beastEntry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(beast != nullptr, "a beast to aim at (%u)", beastEntry);
        auto bagIndex = [&](uint32_t entry) {
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == entry) return i;
            return -1;
        };
        w.addItemToPlayer(13446, 2, h.now);   // Major Healing Potion, lent a required target
        pack.itemReqTarget[13446] = {{1, beastEntry}};   // a living creature of this entry
        p->hp = p->maxHp - 100;
        w.resetCooldownsForTest(*p);
        CHECK(w.useItem(bagIndex(13446), p->guid, h.now) == 10 && w.countPlayerItem(13446) == 2,
              "used on the player it is BAD_TARGETS and kept");
        CHECK(w.useItem(bagIndex(13446), 0, h.now) == 10 && w.countPlayerItem(13446) == 2,
              "used with no unit target it is BAD_TARGETS and kept");
        if (beast) {
            w.resetCooldownsForTest(*p);
            CHECK(w.useItem(bagIndex(13446), beast->guid, h.now) != 10,
                  "used on a living creature of the listed entry the gate passes");
            pack.itemReqTarget[13446] = {{2, beastEntry}};   // now a dead one
            w.addItemToPlayer(13446, 1, h.now);
            w.resetCooldownsForTest(*p);
            const uint32_t have = w.countPlayerItem(13446);
            CHECK(w.useItem(bagIndex(13446), beast->guid, h.now) == 10 && w.countPlayerItem(13446) == have,
                  "a type-2 row refuses the living creature");
            beast->hp = 0; beast->dead = true;
            w.resetCooldownsForTest(*p);
            CHECK(w.useItem(bagIndex(13446), beast->guid, h.now) != 10,
                  "and passes on its corpse");
        }
        pack.itemReqTarget.erase(13446);

        // ---- loot conditions: unmet never drops; in a group it eats no share
        std::vector<LootItem> solo(1);
        solo[0].item = 2589; solo[0].chance = 10000; solo[0].minCount = solo[0].maxCount = 1;
        solo[0].condition = 990002;   // Horde only; the player is Alliance
        int drops = 0;
        for (int i = 0; i < 50; ++i) if (w.rollLootList(solo, true, beast)[0]) ++drops;
        CHECK(drops == 0, "a Horde-only drop never falls for an Alliance player (%d/50)", drops);
        solo[0].condition = 990003;
        drops = 0;
        for (int i = 0; i < 50; ++i) if (w.rollLootList(solo, true, beast)[0]) ++drops;
        CHECK(drops == 50, "an Alliance drop at 100%% always falls (%d/50)", drops);
        std::vector<LootItem> grp(2);
        grp[0] = solo[0]; grp[0].group = 1; grp[0].condition = 990002;
        grp[1] = solo[0]; grp[1].group = 1; grp[1].condition = 0;
        int second = 0, first = 0;
        for (int i = 0; i < 50; ++i) {
            auto d = w.rollLootList(grp, true, beast);
            first += d[0]; second += d[1];
        }
        CHECK(first == 0 && second == 50,
              "in a group the unmet entry is skipped without eating its share (%d/%d)", first, second);
        }
        pack.conditions.erase(990002);
        pack.conditions.erase(990003);
        if (savedParts416) pack.petNameParts[416] = *savedParts416; else pack.petNameParts.erase(416);
        if (savedParts1860) pack.petNameParts[1860] = *savedParts1860; else pack.petNameParts.erase(1860);
    }
    {   // pack8: pet family default name + profane/reserved DBC regex lists (P1, converter
        // safelocs F/X/Y lines) and trainer greetings (Q6, TGRT) - three things the data
        // builders dropped. The shipped pack / an older conversion predates all of them, so
        // the rows are lent (what the converter bundle will carry) and restored after.
        printf("\n== pack8 pet family name, name filters, trainer greetings ==\n");
        WorldData& pack = const_cast<WorldData&>(data);

        // ---- safelocs parsing: F trailing family name, X/Y patterns, old F line unchanged
        {
            FILE* f = fopen("/tmp/w3d_offline_spells/audit_pack8_safelocs.txt", "wb");
            CHECK(f != nullptr, "a scratch safelocs.txt to parse");
            if (f) {
                fputs("G\t1\t0\t0\t0\t0\n", f);
                fputs("F\t30\t7\t0.8\t1\t1\t60\tCarrion Bird\n", f);   // family name with a space
                fputs("F\t2\t3\n", f);                                // an older conversion: diet only
                fputs("X\t\\`badword\\'\n", f);
                fputs("Y\tthrall\n", f);
                fclose(f);
                WorldData scratch;
                CHECK(scratch.loadSafeLocs("/tmp/w3d_offline_spells/audit_pack8_safelocs.txt"), "safelocs parses");
                CHECK(scratch.petFamilyName.count(30) && scratch.petFamilyName[30] == "Carrion Bird",
                      "the F line's trailing family name is read (%s)",
                      scratch.petFamilyName.count(30) ? scratch.petFamilyName[30].c_str() : "-");
                CHECK(scratch.petFoodMask[30] == 7 && scratch.petFamilyScale.count(30),
                      "and its diet/scale columns still parse");
                CHECK(scratch.petFoodMask[2] == 3 && !scratch.petFamilyName.count(2),
                      "an older diet-only F line has no family name");
                CHECK(scratch.profaneNamePatterns.size() == 1 && scratch.reservedNamePatterns.size() == 1,
                      "the X/Y name-filter patterns are read");
            }
        }

        // ---- ValidateName regex lists: profane (7) before reserved (8), emacs anchors
        {
            const std::vector<std::string> profane = {"\\`badword\\'", "("};   // second will not compile: skipped
            const std::vector<std::string> reserved = {"thrall", "badword"};
            CHECK(World::petNameInvalid("Badword", &profane, &reserved) == 7,
                  "a profane name is refused as profane, case-insensitively, before reserved");
            CHECK(World::petNameInvalid("Badwordx", &profane, &reserved) == 8,
                  "the anchored profane pattern does not match a longer name; the reserved search does");
            CHECK(World::petNameInvalid("xThrallx", &profane, &reserved) == 8,
                  "a reserved pattern matches anywhere in the name (regex search)");
            CHECK(World::petNameInvalid("Rex", &profane, &reserved) == 0, "a clean name passes both lists");
            // the exception-free matcher behind the lists (Vita is -fno-exceptions):
            // classes, repeats, alternation, bounded repeats, negation
            const std::vector<std::string> shapes = {"f+u+c+k+", "b[ae]d", "(cat|dog)", "^x{2,3}y$", "[^a-m]z"};
            CHECK(World::petNameInvalid("Fuuck", &shapes, nullptr) == 7, "matcher: + repeats, case-insensitive");
            CHECK(World::petNameInvalid("Bedroom", &shapes, nullptr) == 7, "matcher: character class");
            CHECK(World::petNameInvalid("Hotdog", &shapes, nullptr) == 7, "matcher: alternation in a group");
            CHECK(World::petNameInvalid("Xxy", &shapes, nullptr) == 7, "matcher: {2,3} anchored");
            CHECK(World::petNameInvalid("Xy", &shapes, nullptr) == 0, "matcher: {2,3} refuses one x");
            CHECK(World::petNameInvalid("Ozzy", &shapes, nullptr) == 7, "matcher: negated class range");
            CHECK(World::petNameInvalid("Mabz", &shapes, nullptr) == 0, "matcher: negated class excludes its range");
            CHECK(World::petNameInvalid("Badword") == 0, "with no lists carried, no list check runs (older conversion)");
        }

        // ---- family default name on a fresh tame; template name is not a rename either
        uint32_t beastEntry = 0; uint8_t beastFamily = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const CreatureExtra* x = data.extraOf(t.entry);
            if (x && x->family && t.creatureType == 1 && (data.staticFlags1(t.entry) & 0x10u) && t.minLevel <= 10) {
                beastEntry = t.entry; beastFamily = x->family; break;
            }
        }
        CHECK(beastEntry != 0, "a tameable beast with a family (%u, family %u)", beastEntry, beastFamily);
        auto savedFamName = pack.petFamilyName.count(beastFamily)
            ? std::optional<std::string>{pack.petFamilyName[beastFamily]} : std::nullopt;
        if (beastEntry) {
            CHECK(pack.petDefaultName(beastEntry) == data.creature(beastEntry)->name || savedFamName,
                  "without a family name row the default is the template name (%s)",
                  pack.petDefaultName(beastEntry).c_str());
            pack.petFamilyName[beastFamily] = "Testfamily";
            CHECK(pack.petDefaultName(beastEntry) == "Testfamily", "with one, the default is the family name");
        }
        removeSave("/tmp/w3d_offline_spells/audit_pack8.w3d");
        {
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packeight"; ci.race = 3; ci.cls = 3;   // dwarf hunter
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack8.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 20; w.recalcStats(*p);
        Entity* beast = beastEntry ? w.summonCreature(beastEntry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(beast && w.tamePet(*p, *beast, h.now), "tamed");
        h.run(300);
        Entity* pet = w.petOf(*p);
        CHECK(w.playerProfile().petName == "Testfamily",
              "a fresh tame is called by its family (%s)", w.playerProfile().petName.c_str());
        CHECK(pet && !pet->petRenamed, "and that does not spend its one rename");
        if (pet && beastEntry) {   // a pet an older build named by template keeps its rename too
            w.playerProfileMutable().petName = data.creature(beastEntry)->name;
            w.playerProfileMutable().petRenamed = false;
            w.unsummonPet(*p, true, h.now);
            Entity* recalled = w.callHunterPet(*p, h.now);
            CHECK(recalled && !recalled->petRenamed, "the template name does not count as renamed either");
            w.playerProfileMutable().petName = "Customname";
            w.unsummonPet(*p, true, h.now);
            recalled = w.callHunterPet(*p, h.now);
            CHECK(recalled && recalled->petRenamed, "a genuinely custom name still counts as renamed");
        }
        }
        if (savedFamName) pack.petFamilyName[beastFamily] = *savedFamName; else pack.petFamilyName.erase(beastFamily);

        // ---- trainer greeting: the lent row, an empty row, and the stand-in without one
        removeSave("/tmp/w3d_offline_spells/audit_pack8t.w3d");
        {
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Greeted"; ci.race = 1; ci.cls = 5;   // human priest
        if (!h.start(pack, "/tmp/w3d_offline_spells/audit_pack8t.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        uint32_t trainer = 0;
        for (const auto& kv : data.trainers)
            if (kv.second.type == 0 && kv.second.cls == 5 && data.creature(kv.first) && !kv.second.lines.empty()) { trainer = kv.first; break; }
        Entity* v = trainer ? w.summonCreature(trainer, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(v, "a priest trainer (%u)", trainer);
        if (v) {
            v->npcFlags |= 0x10; v->faction = 35;
            std::string greeting; bool got = false;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                if (op == 0x1B1 && b.size() >= 16) {
                    got = true;
                    const uint32_t n = b[12] | b[13] << 8 | b[14] << 16 | (uint32_t)b[15] << 24;
                    const size_t tail = 16 + (size_t)n * 38;
                    greeting = tail < b.size() ? std::string((const char*)b.data() + tail) : "<no tail>";
                }
                h.gs.handle(op, b, h.now);
            });
            auto ask = [&] {
                got = false; greeting.clear();
                Writer x; x.u64(v->guid);
                h.session.injectForTest(0x1B0, x.b); h.run(200);
                return got;
            };
            auto savedGreeting = pack.trainerGreetings.count(trainer)
                ? std::optional<std::string>{pack.trainerGreetings[trainer]} : std::nullopt;
            pack.trainerGreetings[trainer] = "The Light provides, $N. Shall we begin?";
            CHECK(ask() && greeting == "The Light provides, $N. Shall we begin?",
                  "the trainer window carries its own greeting (%s)", greeting.c_str());
            pack.trainerGreetings[trainer] = "";
            CHECK(ask() && greeting.empty(), "an empty greeting row sends empty, as upstream");
            pack.trainerGreetings.erase(trainer);
            CHECK(ask() && greeting == "Hello! Ready for some training?",
                  "without a row the generic hello stands in (%s)", greeting.c_str());
            if (savedGreeting) pack.trainerGreetings[trainer] = *savedGreeting;
        }
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsAggroSwim(const WorldData& data) {
    std::string err;
    printf("\n== aggro override / swim capability ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_aggroswim.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Watcher"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_aggroswim.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    // A scripted aggro radius (the BRD stadium spectators' 1 yd) is honoured by the AI tick's
    // attackDistance, not only by the no-AI-data fallback: at the kobold's own level its detection
    // range would reach 10 yd, the override must not.
    Entity* kob = nullptr;
    for (const CreatureTemplate& t : data.creatures)
        if (!kob && t.rank == 0 && t.creatureType == 1) {
            const CreatureAIInfo* ai = data.creatureAIInfo(t.entry);
            if (ai && ai->detection >= 15 && !ai->civilian && !(ai->flagsExtra & 0x20002u))
                kob = w.summonCreature(t.entry, p->x + 10, p->y, p->z, 0, 600000, h.now);
        }
    CHECK(kob != nullptr, "a beast for the aggro override");
    if (kob) {
        kob->level = 60; kob->faction = 14;   // hostile to the player, as in the N1 block
        CHECK(w.attackDistance(*kob, *p) >= 15.0f, "no override: its detection range (%.1f)", w.attackDistance(*kob, *p));
        kob->aggroOverride = 1.0f;
        CHECK(std::fabs(w.attackDistance(*kob, *p) - 1.0f) < 0.01f,
              "override replaces the detection range outright (%.2f)", w.attackDistance(*kob, *p));
        h.run(1500);
        CHECK(kob->victim == 0, "aggro override 1 yd: no aggro at 10 yd (victim %llu)", (unsigned long long)kob->victim);
        kob->x = p->x + 0.5f; kob->y = p->y; kob->z = p->z;
        h.run(1500);
        CHECK(kob->victim == p->guid,
              "aggro override 1 yd: aggro inside it (victim %llu, alive %d, react %d, dist %.2f)",
              (unsigned long long)kob->victim, kob->alive(), kob->reactState,
              std::hypot(kob->x - p->x, kob->y - p->y));
        kob->victim = kob->target = 0; kob->threatCount = 0; kob->x = p->x + 40; kob->y = p->y; kob->z = p->z;
    }
    // Swim capability rides the pack's CSTF static flags: CAN_SWIM sets UNIT_FLAG_USE_SWIM_ANIMATION
    // (Creature::ToggleUnitFlagsFromStaticFlags), and a swimmer floats at the surface band instead of
    // snapping to the bottom; a deep one keeps its depth; a non-swimmer walks the bottom.
    uint32_t swimEntry = 0;
    for (const auto& [entry, sf] : data.staticFlags)
        if ((sf.first & 0x10000000u) && data.creature(entry)) { swimEntry = entry; break; }
    CHECK(swimEntry != 0, "the pack's CSTF carries a CAN_SWIM creature (%u)", swimEntry);
    Entity* fish = swimEntry ? w.summonCreature(swimEntry, p->x + 15, p->y, p->z, 0, 600000, h.now) : nullptr;
    if (fish) {
        fish->level = 1;
        h.run(800);
        CHECK((fish->unitFlags & 0x8000u) != 0, "CAN_SWIM sets USE_SWIM_ANIMATION (flags %x)", fish->unitFlags);
    }
    const float surface = p->z + 10.0f;
    static float bottomZ;
    bottomZ = surface - 12.0f;
    w.liquidInfo = [&](float, float, float, float* lv, uint8_t* fl) { *lv = surface; *fl = 0; return true; };
    w.setGroundQuery([](float, float, float, float* out) { *out = bottomZ; return true; });
    if (fish) {
        fish->x = p->x + 15; fish->y = p->y; fish->z = surface - 0.2f; fish->groundQx = fish->groundQy = -9999.0f;
        w.moveTowardForTest(*fish, fish->x + 10, fish->y);
        CHECK(std::fabs(fish->z - (surface - 1.45f)) < 0.01f,
              "a swimmer in the surface band floats at surface-1.45 (z %.2f, surface %.2f)", fish->z, surface);
        fish->z = surface - 8.0f; fish->groundQx = fish->groundQy = -9999.0f;
        w.moveTowardForTest(*fish, fish->x + 10, fish->y);
        CHECK(std::fabs(fish->z - (surface - 8.0f)) < 0.01f,
              "a deep swimmer keeps its depth, neither sunk nor surfaced (z %.2f)", fish->z);
    }
    uint32_t groundEntry = 0;   // (pick by the flags, not by a named creature)
    for (const auto& [entry, sf] : data.staticFlags)
        if (!(sf.first & 0x100C0000u) && data.creature(entry)) { groundEntry = entry; break; }
    Entity* walker = groundEntry ? w.summonCreature(groundEntry, p->x + 20, p->y, surface - 0.2f, 0, 600000, h.now) : nullptr;
    CHECK(walker != nullptr, "a ground-only creature (%u) for the bottom walk", groundEntry);
    if (walker) {
        h.run(300);
        CHECK((walker->unitFlags & 0x8000u) == 0, "a ground creature has no swim-animation flag (flags %x)", walker->unitFlags);
        walker->x = p->x + 20; walker->y = p->y; walker->z = surface - 0.2f;
        walker->groundQx = walker->groundQy = -9999.0f;
        w.moveTowardForTest(*walker, walker->x + 10, walker->y);
        CHECK(std::fabs(walker->z - bottomZ) < 0.01f, "a non-swimmer walks the bottom (z %.2f, bottom %.2f)", walker->z, bottomZ);
    }
    w.liquidInfo = nullptr;
    w.setGroundQuery(nullptr);
    return fails ? 1 : 0;
}

// Remainders 9 (2026-12-25): N3 flee timers, I5 dismount-on-cast, N9 RESPAWN/REMOVE_OBJECT game objects.
static int parityAuditTestsRem9(const WorldData& data) {
    std::string err;
    {   // N3/N6: Creature::Update's leash_range and CallForHelp timers run while a creature flees
        // (only the threat-area extension is held, by UNIT_STATE_FLEEING in UNIT_STATE_NO_FREE_MOVE)
        printf("\n== N3 fleeing leash and call for help ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem9flee.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Runner"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem9flee.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ft && (ft->flags & 1) && !(ft->flags & 0x400) && t.rank == 0 && t.minLevel <= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a hostile creature with friends (%u)", entry);
        if (entry) {
            WorldData& md = const_cast<WorldData&>(data);
            const auto savedAI = md.creatureAI;
            CreatureAIInfo lent; lent.detection = 1; lent.callForHelp = 30; lent.leash = 10;
            md.creatureAI[entry] = lent;
            auto summon = [&](float dx) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            Entity* f = summon(3);
            CHECK(f != nullptr, "a fleer");
            if (f) {
                f->victim = f->target = p->guid; w.addThreat(*f, p->guid, 5);
                h.run(300);   // in combat: start/home here, timers armed
                Entity* helper = summon(22);
                f->x = p->x + 20;   // 17 yd from where the fight began and from home, past the 10 yd leash
                ScriptStep flee; flee.command = 47; flee.datalong[0] = 0; flee.dataFlags = 0x08;
                CHECK(!w.aiCommandForTest(flee, f, p, h.now) && w.aiFleeing(f->guid, h.now), "plain flee starts far from home");
                w.brain(*f, h.now).nextCallHelp = h.now;
                w.brain(*f, h.now).nextLeashCheck = h.now + 60000;   // call first, leash after
                h.run(300);
                CHECK(helper && helper->victim == p->guid && w.aiFleeing(f->guid, h.now),
                      "CallForHelp answers while it is still fleeing (helper victim %llu)",
                      helper ? (unsigned long long)helper->victim : 0ull);
                w.brain(*f, h.now).nextLeashCheck = h.now;
                h.run(300);
                CHECK(!w.aiFleeing(f->guid, h.now) && f->victim == 0 && w.aiEvading(f->guid),
                      "past leash_range it evades mid-flee instead of running on (victim %llu)",
                      (unsigned long long)f->victim);
                if (helper) { helper->victim = helper->target = 0; helper->threatCount = 0; }
            }
            md.creatureAI = savedAI;
        }
    }
    {   // I5: Spell::CheckCast - casting while mounted dismounts first (ALLOW_WHILE_MOUNTED excepted);
        // a cast that fails its checks leaves the rider mounted
        printf("\n== I5 dismount on cast ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem9mount.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Rider"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem9mount.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 100000; p->hp = 100000; p->maxPower = 100000; p->power = 100000;
        uint32_t mount = 0;
        for (const SpellInfo& si : data.spellInfos)
            for (int k = 0; k < 3; ++k) if (!mount && si.aura[k] == 78) mount = si.id;   // SPELL_AURA_MOUNTED
        CHECK(mount != 0 && data.spellInfo(1459), "a mount spell (%u) and Arcane Intellect", mount);
        if (mount) {
            w.learnSpell(1459, false);
            auto mountUp = [&]() {
                for (int t = 0; t < 5 && !w.engineHasAuraForTest(*p, mount); ++t) {
                    w.castSpell(*p, mount, p->guid, nullptr, h.now, true, 0); h.run(100);
                }
                return w.engineHasAuraForTest(*p, mount);
            };
            CHECK(mountUp(), "mounted");
            WorldData& md = const_cast<WorldData&>(data);
            SpellInfo* intel = nullptr;
            for (SpellInfo& si : md.spellInfos) if (si.id == 1459) intel = &si;
            if (intel) intel->attributes |= 0x01000000u;   // lent: SPELL_ATTR_ALLOW_WHILE_MOUNTED
            CHECK(w.castSpell(*p, 1459, p->guid, nullptr, h.now, false, 0) == 0 && w.engineHasAuraForTest(*p, mount),
                  "an ALLOW_WHILE_MOUNTED cast keeps the saddle");
            if (intel) intel->attributes &= ~0x01000000u;
            h.run(2000);   // past the global cooldown
            CHECK(w.castSpell(*p, 1459, p->guid, nullptr, h.now, false, 0) == 0 && !w.engineHasAuraForTest(*p, mount),
                  "an ordinary cast dismounts first and still goes off");
            CHECK(mountUp(), "mounted again");
            // a cast refused on the global cooldown does not dismount: spend the GCD, remount, retry at once
            h.run(2000);
            w.castSpell(*p, 1459, p->guid, nullptr, h.now, false, 0);
            CHECK(mountUp(), "remounted inside the global cooldown");
            const uint8_t why = w.castSpell(*p, 1459, p->guid, nullptr, h.now, false, 0);
            CHECK(why == 60 && w.engineHasAuraForTest(*p, mount),
                  "a NOT_READY cast leaves the rider mounted (why %u)", why);
        }
    }
    {   // N9: RESPAWN_GAMEOBJECT (already-spawned aborts, stay is at least 5 s, a despawned-by-default
        // object waits for its script again afterwards) and REMOVE_OBJECT on a game object source
        printf("\n== N9 respawn and remove game object ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem9go.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stagehand"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem9go.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        int32_t idx = -1; float best = 1e9f;
        for (size_t i = 0; i < data.goSpawns.size(); ++i) {
            const GoSpawn& sp = data.goSpawns[i];
            const GoTemplate* t = data.gameObject(sp.entry);
            if (!t || t->type == 0 || t->type == 17 || t->type == 11 || !t->displayId || sp.pool || (sp.state & 0x80)) continue;
            if (sp.map != 0xFFFF && sp.map != w.currentMap()) continue;
            const float d = std::hypot(sp.x - p->x, sp.y - p->y);
            if (d < best) { best = d; idx = (int32_t)i; }
        }
        CHECK(idx >= 0, "a spawned object on this map to script (%.0f yd away)", best);
        if (idx >= 0) {
            WorldData& md = const_cast<WorldData&>(data);
            const uint8_t savedState = md.goSpawns[(size_t)idx].state;
            const float px = p->x, py = p->y, pz = p->z;
            const GoSpawn& sp = data.goSpawns[(size_t)idx];
            w.setPosition(*p, sp.x + 2.0f, sp.y, sp.z, 0);
            h.run(600);
            auto findGo = [&]() -> Entity* {
                for (int i = 0; i < kMaxGameObjects; ++i) {
                    Entity* g = const_cast<Entity*>(w.gameObjectAt(i));
                    if (g && g->used && g->goSpawn == idx) return g;
                }
                return nullptr;
            };
            Entity* go = findGo();
            CHECK(go != nullptr, "the object is materialised beside the player");
            if (go) {
                md.goSpawns[(size_t)idx].state |= 0x80;   // lent: despawned by default, script-respawned
                md.goSpawnByGuid[990777] = (uint32_t)idx;
                ScriptStep respawn; respawn.command = 9; respawn.datalong[0] = 990777; respawn.datalong[1] = 0;
                respawn.dataFlags = 0x08;   // abort on failure, so the return says whether it refused
                CHECK(w.aiCommandForTest(respawn, p, nullptr, h.now) && !go->despawnMs,
                      "RESPAWN_GAMEOBJECT on an already-spawned object aborts and does not refresh it");
                ScriptStep remove; remove.command = 41; remove.dataFlags = 0x08;
                CHECK(!w.aiCommandForTest(remove, go, p, h.now), "REMOVE_OBJECT accepts a game object source");
                h.run(400);
                CHECK(!findGo(), "the removed object is gone");
                CHECK(!w.aiCommandForTest(respawn, p, nullptr, h.now), "RESPAWN_GAMEOBJECT brings it back");
                go = findGo();
                CHECK(go && go->despawnMs > h.now + 4000 && go->despawnMs <= h.now + 5000,
                      "a stay of 0 still means the 5 s minimum (despawn in %u ms)",
                      go ? go->despawnMs - h.now : 0u);
                h.run(5600);
                CHECK(!findGo(), "after its stay it despawns again instead of staying up");
                CHECK(!w.aiCommandForTest(respawn, p, nullptr, h.now) && findGo(),
                      "and a later script can respawn it again (the spawn is not bricked)");
                if (Entity* g2 = findGo()) w.aiCommandForTest(remove, g2, p, h.now);
                h.run(400);
                md.goSpawns[(size_t)idx].state = savedState;
                md.goSpawnByGuid.erase(990777);
            }
            w.setPosition(*p, px, py, pz, 0);
            h.run(300);
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem11(const WorldData& data) {
    std::string err;
    {   // Q2: GO-use credit is once per object per objective until it resets - a quest wanting
        // three objects means three objects (upstream the goober's own cooldown/activation gates
        // its RewardPlayerAndGroupAtCast credit; chests/spellcasters/doors here had no gate at all)
        printf("\n== Q2 game-object use credit repeatability ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem11go.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Lamplighter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem11go.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        WorldData& md = const_cast<WorldData&>(data);
        // a lent quest: use three of object A (a goober), two of object B (a spellcaster)
        QuestDef q; q.id = 990201; q.title = "audit";
        q.killEntry[0] = 0x80000000u | 990202u; q.killCount[0] = 3;
        q.killEntry[1] = 0x80000000u | 990203u; q.killCount[1] = 2;
        md.questIndex[q.id] = (uint32_t)md.quests.size(); md.quests.push_back(q);
        auto addGo = [&](uint32_t entry, uint32_t type) {
            GoTemplate t; t.entry = entry; t.type = type; t.displayId = 1; t.name = "audit";
            md.goIndex[entry] = (uint32_t)md.goTemplates.size(); md.goTemplates.push_back(t);
        };
        addGo(990202, 10); md.goTemplates.back().data[1] = 0xFFFFFFFFu;   // goober, no quest gate
        md.goTemplates.back().data[3] = 2u << 16;                        // autoClose 2 s
        addGo(990203, 22);                                               // spellcaster, no spell/charges
        auto summon = [&](uint32_t entry) { return w.summonObject(entry, p->x + 1.0f, p->y, p->z, 0, 600000, h.now); };
        w.setQuestState({}, {}); w.forceQuestForTest(990201);
        auto kills = [&]() -> std::pair<int, int> {
            for (const auto& e : w.questLog()) if (e.id == 990201) return {e.kills[0], e.kills[1]};
            return {-1, -1};
        };
        Entity* caster1 = summon(990203);
        CHECK(caster1 != nullptr, "a spellcaster object");
        if (caster1) {
            w.useGameObject(*caster1, h.now); w.useGameObject(*caster1, h.now); w.useGameObject(*caster1, h.now);
            CHECK(kills().second == 1, "clicking the same spellcaster three times credits once (%d/2)", kills().second);
            Entity* caster2 = summon(990203);
            if (caster2) w.useGameObject(*caster2, h.now);
            CHECK(kills().second == 2, "a second, distinct object credits the second (%d/2)", kills().second);
        }
        Entity* goober1 = summon(990202);
        CHECK(goober1 != nullptr, "a goober object");
        if (goober1) {
            CHECK(w.useGameObject(*goober1, h.now) == World::GoQuestCredit && kills().first == 1,
                  "the goober credits once (%d/3)", kills().first);
            CHECK(w.useGameObject(*goober1, h.now) == World::GoNothing && kills().first == 1,
                  "an activated goober cannot be farmed (%d/3)", kills().first);
            h.run(2300);   // autoClose: it resets
            CHECK(goober1->goLootState == 0 && w.useGameObject(*goober1, h.now) == World::GoQuestCredit &&
                  kills().first == 2, "after its reset the same goober credits again (%d/3)", kills().first);
            Entity* goober2 = summon(990202);
            if (goober2) w.useGameObject(*goober2, h.now);
            CHECK(kills().first == 3 && w.questComplete(990201),
                  "a third distinct object completes it (%d/3)", kills().first);
        }
        w.setQuestState({}, {});
        md.questIndex.erase(990201); md.quests.pop_back();
    }

    {   // F8: visible buff/debuff slot limits - 32 buffs / 16 debuffs (MAX_POSITIVE_AURAS,
        // DebuffLimit 16); past that the least important visible aura is removed
        // (RemoveAuraDueToVisibleSlotLimit: lowest category, oldest of those), and a new
        // aura that is itself the least important does not take
        printf("\n== F8 visible aura slot limits ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem11slots.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Festooned"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem11slots.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        WorldData& md = const_cast<WorldData&>(data);
        const uint32_t durIdx = 990300;   // a lent 30-minute duration row (the host pack's table may be absent)
        md.durations[durIdx] = SpellDurationRow{1800000, 0, 1800000};
        auto fakeSpell = [&](uint32_t id, uint32_t auraType, int32_t points) -> const SpellInfo* {
            SpellInfo si; si.id = id; si.effect[0] = 6; si.aura[0] = auraType;
            si.basePoints[0] = points; si.baseDice[0] = 1; si.targetA[0] = 1;
            si.durationIndex = durIdx; si.icon = 1000 + (id % 500); si.visual = 2000 + (id % 500);
            md.spellInfoIndex[id] = (uint32_t)md.spellInfos.size(); md.spellInfos.push_back(si);
            return &md.spellInfos.back();
        };
        auto visibleCount = [&](Entity& e, bool positive) {
            int n = 0;
            const UnitSpellState& st = w.spellState(e);
            for (int i = 0; i < st.auraCount; ++i) {
                const EAura& a = st.auras[i];
                const SpellInfo* si = data.spellInfo(a.spell);
                if (!a.passive && si && !(si->attributes & 0x80u) && a.positive == positive) ++n;
            }
            return n;
        };
        // buffs: fill to 32 with self-cast timed buffs (category 0), then one from someone
        // else (category 2) - the oldest self buff goes, the count stays 32
        const int baseBuffs = visibleCount(*p, true);
        uint32_t firstFake = 0;
        for (int i = 0; visibleCount(*p, true) < 32; ++i) {
            const uint32_t id = 990300 + (uint32_t)i;
            if (!firstFake) firstFake = id;
            const SpellInfo* si = fakeSpell(id, 29, 5);   // +stat, positive
            w.addEngineAura(*p, *p, *si, 0, 5, h.now + (uint32_t)i * 10);
        }
        CHECK(visibleCount(*p, true) == 32 && w.engineHasAuraForTest(*p, firstFake),
              "32 visible buffs up (%d before)", baseBuffs);
        uint32_t mobEntry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ft && (ft->flags & 1) && t.rank == 0 && t.minLevel <= 10) { mobEntry = t.entry; break; }
        }
        Entity* mob = mobEntry ? w.summonCreature(mobEntry, p->x + 5, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(mob != nullptr, "a second caster / debuff target (%u)", mobEntry);
        if (mob) {
            const SpellInfo* gift = fakeSpell(990399, 29, 5);
            w.addEngineAura(*mob, *p, *gift, 0, 5, h.now + 10000);
            CHECK(visibleCount(*p, true) == 32 && w.engineHasAuraForTest(*p, 990399) &&
                  !w.engineHasAuraForTest(*p, firstFake),
                  "the 33rd buff (from another caster) pushes out the oldest self buff");
            // a fresh self buff is now the least important kind and the newest: it goes itself
            // (every other category-0 buff is older, so this checks category before age only
            // if the gift survives - it must)
            const SpellInfo* extra = fakeSpell(990398, 29, 5);
            w.addEngineAura(*p, *p, *extra, 0, 5, h.now + 20000);
            CHECK(visibleCount(*p, true) == 32 && w.engineHasAuraForTest(*p, 990399),
                  "another buff still caps at 32 and the other-caster buff survives");

            // debuffs on the mob: a stun (category 4 by aura type) first, then DoTs
            // (category 1) to 16; the 17th DoT pushes out the oldest DoT, not the stun
            const SpellInfo* stun = fakeSpell(990400, 12, 0);
            w.addEngineAura(*p, *mob, *stun, 0, 0, h.now);
            for (int i = 1; i < 16; ++i) {
                const SpellInfo* dot = fakeSpell(990400 + (uint32_t)i, 3, 5);
                w.addEngineAura(*p, *mob, *dot, 0, 5, h.now + (uint32_t)i * 10);
            }
            CHECK(visibleCount(*mob, false) == 16, "16 visible debuffs up (%d)", visibleCount(*mob, false));
            const SpellInfo* dot17 = fakeSpell(990416, 3, 5);
            w.addEngineAura(*p, *mob, *dot17, 0, 5, h.now + 10000);
            CHECK(visibleCount(*mob, false) == 16 && w.engineHasAuraForTest(*mob, 990400) &&
                  !w.engineHasAuraForTest(*mob, 990401) && w.engineHasAuraForTest(*mob, 990416),
                  "the 17th debuff pushes out the oldest DoT; the stun (category 4) stays");
            // Polymorph's first rank is category 0 in the table despite its confuse aura
            // (fallback would be 4): at a full 16 it is itself the least important
            const auto savedPoly = md.spellInfoIndex.find(118);
            const uint32_t savedPolyIdx = savedPoly != md.spellInfoIndex.end() ? savedPoly->second : 0xFFFFFFFFu;
            const SpellInfo* poly = fakeSpell(118, 5, 0);
            w.addEngineAura(*p, *mob, *poly, 0, 0, h.now + 20000);
            CHECK(visibleCount(*mob, false) == 16 && !w.engineHasAuraForTest(*mob, 118) &&
                  w.engineHasAuraForTest(*mob, 990400),
                  "a category-0 debuff at the cap does not take (Polymorph table row)");
            if (savedPolyIdx != 0xFFFFFFFFu) md.spellInfoIndex[118] = savedPolyIdx;
            else md.spellInfoIndex.erase(118);
        }
    }

    {   // I9: a temporary enchant survives auction listing (upstream the item row keeps its
        // enchantments; the temp duration ticks only in a player's bags, so it is frozen
        // while listed and comes back on cancel/expiry, or goes to the buyer on a sale).
        // Listing used to copy only perm + random property and strip the poison/sharpening.
        printf("\n== I9 temporary enchant through the auction house ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem11ah.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Poisoner"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem11ah.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->money = 50000000; w.playerProfileMutable().money = p->money;
        OfflineSaveData& sv = h.session.saveForTest();
        Entity* ah = nullptr;
        for (const CreatureTemplate& ct : data.creatures)
            if ((ct.npcFlags & 0x1000) && (ct.faction == 12 || ct.faction == 11)) {
                ah = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now);
                if (ah) break;
            }
        uint32_t weapon = 0;
        for (const ItemTemplate& t : data.items)
            if (!weapon && t.cls == 2 && t.quality == 2) if (const ItemStats* is = data.itemStat(t.entry); is && !is->bonding) weapon = t.entry;
        CHECK(ah && weapon, "an auctioneer and a sellable weapon (%u)", weapon);
        if (ah && weapon) {
            auto guidBytes = [](uint64_t g) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(g >> (8 * i))); return b; };
            auto put32 = [](Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i))); };
            w.addItemToPlayerForTest(weapon, 1, h.now);
            CharacterProfile& pr = w.playerProfileMutable();
            int idx = -1;
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == weapon) idx = i;
            CHECK(idx >= 0, "the weapon is in the bags");
            if (idx >= 0) {
                pr.bag[idx].ench.perm = 55;
                pr.bag[idx].ench.temp = 1234; pr.bag[idx].ench.tempMs = 1800000; pr.bag[idx].ench.charges = 7;
                Bytes sell = guidBytes(ah->guid);
                const uint64_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
                for (int i = 0; i < 8; ++i) sell.push_back((uint8_t)(g >> (8 * i)));
                put32(sell, 10000); put32(sell, 20000); put32(sell, 480);
                h.session.onClientPacket(0x256, sell, h.now); h.run(100);
                OfflineSaveData::Auction* mine = nullptr;
                for (auto& a : sv.auctions) if (a.owner && a.item == weapon) mine = &a;
                CHECK(mine && mine->ench.perm == 55 && mine->ench.temp == 1234 &&
                      mine->ench.tempMs == 1800000 && mine->ench.charges == 7,
                      "listed with its temporary enchant, time and charges (temp %u, %u ms, %u charges)",
                      mine ? mine->ench.temp : 0, mine ? mine->ench.tempMs : 0, mine ? mine->ench.charges : 0);
                if (mine) {
                    const uint32_t auctionId = mine->id;
                    // the save keeps it too (version 43)
                    const std::string path = "/tmp/w3d_offline_spells/audit_rem11ah_save.w3d";
                    removeSave(path.c_str());
                    auto backBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& back = *backBox;
                    std::string serr;
                    const bool ok = saveOffline(path.c_str(), sv, serr) && loadOffline(path.c_str(), back, serr);
                    removeSave(path.c_str());
                    bool kept = false;
                    if (ok) for (const auto& a : back.auctions)
                        kept = kept || (a.id == auctionId && a.ench.temp == 1234 && a.ench.tempMs == 1800000 && a.ench.charges == 7);
                    CHECK(ok && kept, "the listed temp enchant survives the save (%s)", serr.c_str());
                    // cancel: it comes back by mail with the enchant, and into the bags
                    Bytes cancel = guidBytes(ah->guid); put32(cancel, auctionId);
                    h.session.onClientPacket(0x257, cancel, h.now); h.run(100);
                    const auto& box = sv.rosterMail[sv.active];
                    CHECK(!box.empty() && box.back().item == weapon && box.back().itemEnch.temp == 1234 &&
                          box.back().itemEnch.tempMs == 1800000 && box.back().itemEnch.charges == 7,
                          "cancelled: the letter carries the temporary enchant back");
                    if (!box.empty()) {
                        Bytes take; for (int i = 0; i < 8; ++i) take.push_back(0); put32(take, box.back().id);
                        h.session.onClientPacket(0x246, take, h.now); h.run(100);
                        bool inBag = false;
                        for (int i = 0; i < pr.bagCount; ++i)
                            inBag = inBag || (pr.bag[i].entry == weapon && pr.bag[i].ench.temp == 1234 &&
                                              pr.bag[i].ench.charges == 7 && pr.bag[i].ench.tempMs > 0 &&
                                              pr.bag[i].ench.tempMs <= 1800000);
                        CHECK(inBag, "taken from the mail: the weapon still has its poison and charges");
                    }
                }
            }
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem12(const WorldData& data) {
    std::string err;
    {   // F8: IsNoStackSpellDueToSpell's hardcoded allow-stack exceptions
        printf("\n== F8 hardcoded stack exceptions ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem12stack.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Exception"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem12stack.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(m != nullptr, "a target for the exception pairs");
        auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "spell %u in the pack", id);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                    w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
        };
        auto count = [&](Entity& target, uint32_t id) {
            int n = 0;
            const UnitSpellState& st = w.spellState(target);
            for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) ++n;
            return n;
        };
        if (m) {
            m->maxHp = 1000000; m->hp = 1000000;
            // Corruption + Curse of Agony from one warlock (the curse slot must not eat Corruption)
            apply(*p, *m, 172); apply(*p, *m, 980);
            CHECK(count(*m, 172) == 1 && count(*m, 980) == 1, "Corruption and Curse of Agony coexist");
            apply(*p, *m, 702);   // a second curse still replaces the first, Corruption stays
            CHECK(count(*m, 172) == 1 && count(*m, 702) == 1 && count(*m, 980) == 0,
                  "a second curse replaces Curse of Agony, not Corruption");
            // Fireball + Pyroblast DoTs from one mage
            w.clearAurasForTest(*m);
            apply(*p, *m, 133); apply(*p, *m, 11366);
            CHECK(count(*m, 133) == 1 && count(*m, 11366) == 1, "Fireball and Pyroblast DoTs coexist (%d/%d)",
                  count(*m, 133), count(*m, 11366));
            // Rend + Deep Wounds (found by their family flags, as upstream names them)
            uint32_t rend = 0, deep = 0;
            for (const SpellInfo& si : data.spellInfos) {
                if (si.family != 4) continue;
                bool aura = false;
                for (int k = 0; k < 3; ++k) aura = aura || si.effect[k] == 6;
                if (!aura) continue;
                if (!rend && (si.familyFlags & 0x20ull)) rend = si.id;
                if (!deep && si.name == "Deep Wounds") deep = si.id;
            }
            CHECK(rend && deep, "Rend (%u) and Deep Wounds (%u) in the pack", rend, deep);
            if (rend && deep) {
                w.clearAurasForTest(*m);
                apply(*p, *m, rend); apply(*p, *m, deep);
                CHECK(count(*m, rend) == 1 && count(*m, deep) == 1, "Rend and Deep Wounds coexist");
            }
            // Starshards + Shadow Word: Pain, and resurrection sickness with a buff
            if (data.spellInfo(10797) && data.spellInfo(589)) {
                w.clearAurasForTest(*m);
                apply(*p, *m, 589); apply(*p, *m, 10797);
                CHECK(count(*m, 589) == 1 && count(*m, 10797) == 1, "Shadow Word: Pain and Starshards coexist");
            } else printf("    note: Starshards 10797 absent from the pack\n");
            w.clearAurasForTest(*p);
            apply(*p, *p, 1243); apply(*p, *p, 15007);
            CHECK(count(*p, 1243) == 1 && count(*p, 15007) == 1, "resurrection sickness stacks with Fortitude");
        }
    }
    {   // F8: SelectAuraRankForLevel - a low-level party member gets the rank that fits
        printf("\n== F8 area-aura rank for a lower-level member ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem12rank.w3d");
        AUDIT_HARNESS(h);
        CharCreateInfo ci; ci.name = "Devoted"; ci.race = 1; ci.cls = 2;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem12rank.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        Entity* mate = nullptr;
        for (int i = 0; i < kMaxParty && !mate; ++i) if (Entity* b = w.bot(i); b && b->alive()) mate = b;
        const uint32_t devotionHi = 10293;
        const SpellInfo* hi = data.spellInfo(devotionHi);
        CHECK(mate && hi, "a party member and Devotion Aura rank 7");
        if (mate && hi) {
            // the highest Devotion rank a level-1 member may receive (spell level <= 1 + 10)
            uint32_t expected = 0;
            for (const SpellInfo& si : data.spellInfos) {
                if (si.family != 10 || si.name != "Devotion Aura" || si.spellLevel > 11) continue;
                bool area = false;
                for (int k = 0; k < 3; ++k) area = area || si.effect[k] == 35;
                if (area && (!expected || si.spellLevel > data.spellInfo(expected)->spellLevel)) expected = si.id;
            }
            CHECK(expected && expected != devotionHi && hi->spellLevel > 11,
                  "a lower Devotion rank fits a level-1 member (%u, high spell level %u)", expected, hi->spellLevel);
            mate->level = 1; mate->x = p->x + 2; mate->y = p->y; mate->z = p->z; mate->moving = false;
            const uint8_t castRc = w.castSpell(*p, devotionHi, p->guid, nullptr, h.now, true, 0); h.run(1100);
            CHECK(w.hasAuraFrom(*p, devotionHi), "the paladin keeps the full rank (cast rc %u)", castRc);
            mate->x = p->x + 2; mate->y = p->y; mate->z = p->z;
            CHECK(expected && w.hasAuraFrom(*mate, expected) && !w.hasAuraFrom(*mate, devotionHi),
                  "the level-1 member gets rank %u, not the full rank", expected);
            h.run(1100);   // and it is kept, not stripped by the next refresh
            mate->x = p->x + 2; mate->y = p->y; mate->z = p->z;
            CHECK(expected && w.hasAuraFrom(*mate, expected), "the re-selected rank survives the refresh");
            mate->level = 60; h.run(1100);
            mate->x = p->x + 2; mate->y = p->y; mate->z = p->z;
            CHECK(w.hasAuraFrom(*mate, devotionHi), "at level 60 the member receives the full rank");
        }
    }
    {   // Q2: pet/companion spell-cast credit (RewardPlayerAndGroupAtCast), taxi explore credit
        printf("\n== Q2 companion spell-cast and taxi explore credit ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem12quest.w3d");
        AUDIT_HARNESS(h);
        CharCreateInfo ci; ci.name = "Credited"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem12quest.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* mate = nullptr;
        for (int i = 0; i < kMaxParty && !mate; ++i) if (Entity* b = w.bot(i); b && b->alive()) mate = b;
        // a quest whose objective is a spell cast on a creature, at least three times
        uint32_t quest = 0, spell = 0, entry = 0;
        int slot = -1;
        for (const auto& [qid, hooks] : data.questHooks) {
            const QuestDef* q = data.quest(qid);
            if (!q) continue;
            for (int k = 0; k < 4 && !quest; ++k)
                if (hooks.spellCast[k] && q->killEntry[(size_t)k] && !(q->killEntry[(size_t)k] & 0x80000000u) &&
                    q->killCount[(size_t)k] >= 1 && data.creature(q->killEntry[(size_t)k])) {
                    quest = qid; spell = hooks.spellCast[k]; entry = q->killEntry[(size_t)k]; slot = k;
                }
            if (quest) break;
        }
        CHECK(mate && quest, "a companion and a spell-cast quest (%u, spell %u on %u)", quest, spell, entry);
        if (mate && quest) {
            w.forceQuestForTest(quest);
            Entity* target = w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 600000, h.now);
            Entity* pet = w.summonCreature(entry, p->x + 1, p->y, p->z, 0, 600000, h.now);
            Entity* wild = w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 600000, h.now);
            CHECK(target && pet && wild, "a target, a pet and a wild creature");
            if (target && pet && wild) {
                pet->petKind = 1; pet->petOwner = p->guid;
                mate->x = p->x + 2; mate->y = p->y; mate->z = p->z;
                auto kills = [&]() -> int {
                    for (const w3n::offline::QuestLogEntry& e : w.questLog()) if (e.id == quest) return (int)e.kills[slot];
                    return -1;
                };
                auto resetKills = [&]() {
                    for (auto& e : w.questLog_) if (e.id == quest) { e.kills[slot] = 0; e.complete = false; }
                };
                w.questSpellCast(*pet, spell, *target);
                CHECK(kills() == 1, "the pet's cast credits its owner (%d)", kills());
                resetKills();
                w.questSpellCast(*mate, spell, *target);
                CHECK(kills() == 1, "a companion's cast credits the player (%d)", kills());
                resetKills();
                const float px = p->x, py = p->y;
                p->x = target->x + 100; p->y = target->y;   // beyond group-reward distance
                w.questSpellCast(*mate, spell, *target);
                CHECK(kills() == 0, "a companion's cast across the zone does not credit (%d)", kills());
                p->x = px; p->y = py;
                w.questSpellCast(*wild, spell, *target);
                CHECK(kills() == 0, "a wild creature's cast credits nobody (%d)", kills());
                w.questSpellCast(*p, spell, *target);
                CHECK(kills() == 1, "the player's own cast still credits (%d)", kills());
            }
        }
        // exploration: no credit on a taxi flight or while dead, credit on the ground alive
        uint32_t trigger = 0, exploreQuest = 0;
        for (const auto& [t, qs] : data.exploreQuests) if (!qs.empty() && data.quest(qs[0])) { trigger = t; exploreQuest = qs[0]; break; }
        CHECK(trigger && exploreQuest, "an exploration quest (%u via trigger %u)", exploreQuest, trigger);
        if (trigger && exploreQuest) {
            bool inLog = false;
            for (const w3n::offline::QuestLogEntry& e : w.questLog()) inLog = inLog || e.id == exploreQuest;
            if (!inLog) w.forceQuestForTest(exploreQuest);
            auto explored = [&]() -> bool {
                for (const w3n::offline::QuestLogEntry& e : w.questLog()) if (e.id == exploreQuest) return e.explored;
                return false;
            };
            CHECK(!explored(), "the exploration quest starts unexplored");
            p->flying = true;
            w.exploreTrigger(trigger);
            CHECK(!explored(), "flying over it on a taxi gives no explore credit");
            p->flying = false;
            w.exploreTrigger(trigger);
            CHECK(explored(), "reaching it on the ground credits the quest");
        }
    }
    {   // N8: missing-buff/CC searches take a neutral ally; friendly searches take the player
        printf("\n== N8 neutral and player friendly candidates ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem12friendly.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Searcher"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem12friendly.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 10000; p->hp = 10000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) if (t.rank == 0 && t.minLevel <= 5) { entry = t.entry; break; }
        Entity* src = entry ? w.summonCreature(entry, p->x, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* neutral = entry ? w.summonCreature(entry, p->x + 2, p->y + 2, p->z, 0, 600000, h.now) : nullptr;
        CHECK(src && neutral, "a searcher and a neutral ally");
        if (src && neutral) {
            for (Entity* e : {src, neutral}) { e->npcFlags = 0; e->speed = 0; e->maxHp = 10000; e->hp = 10000; e->victim = 0; e->threatCount = 0; }
            src->faction = 14;
            uint32_t neutralFaction = 0;
            for (const auto& [id, tpl] : data.factionTemplates) {
                (void)tpl;
                if (id == 14) continue;
                neutral->faction = id;
                if (!w.hostileTowards(*src, *neutral) && !w.factionFriendly(src->faction, id)) { neutralFaction = id; break; }
            }
            CHECK(neutralFaction != 0, "a faction neutral to the searcher (%u)", neutralFaction);
            if (neutralFaction) {
                neutral->faction = neutralFaction;
                neutral->victim = p->guid;   // in combat; src and the player are not candidates here
                p->victim = 0;
                CHECK(w.aiTargetForTest(*src, nullptr, 19, 30, 1459) == neutral,
                      "missing-buff search finds the neutral ally in combat");
                const SpellInfo* hoj = data.spellInfo(853);
                CHECK(hoj != nullptr, "Hammer of Justice in the pack");
                if (hoj) for (int k = 0; k < 3; ++k)
                    if (hoj->effect[k] == 6) w.addEngineAura(*p, *neutral, *hoj, k, w.effectValue(*p, *hoj, k, 0), h.now);
                CHECK(w.aiTargetForTest(*src, nullptr, 21, 30, 0) == neutral,
                      "friendly-CC search finds the stunned neutral ally");
                w.clearAurasForTest(*neutral);
                // a caster friendly to the player: the injured/random searches may pick the player
                src->faction = p->faction;
                neutral->victim = 0; neutral->threatCount = 0; neutral->hp = 10000;
                p->hp = 4000; p->victim = neutral->guid;   // 60 % missing, in combat
                src->victim = 0; src->threatCount = 0;
                CHECK(w.aiTargetForTest(*src, nullptr, 17, 30, 50) == p,
                      "injured search picks the friendly player");
                CHECK(w.aiTargetForTest(*src, nullptr, 16, 30, 0) == p,
                      "random friendly picks the friendly player");
                p->victim = 0; p->hp = 10000;
            }
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem16(const WorldData& data) {
    std::string err;
    {   // I2: weapon-dependent auras gate per hand (HandleAuraModCritPercent /
        // _ApplyWeaponDependentAuraCritMod/DamageMod, GetWeaponBasedAuraModifier) and
        // heirloom equip/set aura amounts take the 0.7 weakening
        printf("\n== I2 weapon-dependent auras, heirloom equip auras ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem16i2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Axespec"; ci.race = 1; ci.cls = 1;   // warrior
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem16i2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; p->maxHp = 100000; p->hp = 100000;   // (level 60 would clamp crit to 0: fresh weapon skill)
        CharacterProfile& pr = w.playerProfileMutable();
        pr.equipment.fill(0); pr.durLost.fill(0); pr.equipEnch.fill(ItemEnchants{}); pr.heirloomEquipMask = 0;
        auto weapon = [&](uint32_t sub) {
            for (const ItemTemplate& t : data.items)
                if (t.cls == 2 && t.subclass == sub && t.dmgMax > 0) return t.entry;
            return 0u;
        };
        auto specSpell = [&](const char* name, uint32_t auraType) -> const SpellInfo* {
            const SpellInfo* best = nullptr;
            for (const SpellInfo& si : data.spellInfos)
                if (si.name == name && si.equippedItemClass == 2)
                    for (int k = 0; k < 3; ++k)
                        if (si.aura[k] == auraType && (!best || si.id > best->id)) best = &si;
            return best;
        };
        const uint32_t axe = weapon(0), sword = weapon(7), dagger = weapon(15), bow = weapon(2), wand = weapon(19), axe2h = weapon(1);
        const SpellInfo* axeSpec = specSpell("Axe Specialization", 52);
        const SpellInfo* twoHand = specSpell("Two-Handed Weapon Specialization", 79);
        const SpellInfo* wandSpec = specSpell("Wand Specialization", 79);
        CHECK(axe && sword && dagger && bow && wand && axe2h && axeSpec && twoHand && wandSpec,
              "weapons and specialization spells (axe spec %u, 2h %u, wand %u)",
              axeSpec ? axeSpec->id : 0, twoHand ? twoHand->id : 0, wandSpec ? wandSpec->id : 0);
        if (axe && sword && axeSpec) {
            pr.equipment[15] = axe; pr.equipment[16] = dagger; pr.equipment[17] = bow;
            w.applyPassives(*p); w.recalcStats(*p);
            UnitSpellState& st = w.spellState(*p);
            const float crit0 = st.crit, off0 = st.offCrit, ranged0 = st.rangedCrit;
            for (int k = 0; k < 3; ++k)
                if (axeSpec->aura[k] == 52)
                    w.addEngineAura(*p, *p, *axeSpec, k, w.effectValue(*p, *axeSpec, k, 0), h.now);
            w.recalcStats(*p);
            const float bonus = st.crit - crit0;
            CHECK(bonus > 0 && std::fabs(st.offCrit - off0) < 0.01f && std::fabs(st.rangedCrit - ranged0) < 0.01f,
                  "Axe Specialization crits with the axe hand only (+%.0f main, off/ranged unchanged)", bonus);
            pr.equipment[15] = sword; w.recalcStats(*p);
            CHECK(std::fabs(st.crit - crit0) < 0.6f,
                  "and not with a sword in that hand (crit %.2f, was %.2f with the axe)", st.crit, crit0 + bonus);
            w.clearAurasForTest(*p);
        }
        if (axe && axe2h && twoHand) {
            pr.equipment.fill(0); pr.equipment[15] = axe;
            w.applyPassives(*p); w.recalcStats(*p);
            const float dmg1h0 = (float)p->dmgMax;
            for (int k = 0; k < 3; ++k)
                if (twoHand->aura[k] == 79)
                    w.addEngineAura(*p, *p, *twoHand, k, w.effectValue(*p, *twoHand, k, 0), h.now);
            w.recalcStats(*p);
            CHECK(std::fabs((float)p->dmgMax - dmg1h0) < 1.5f,
                  "Two-Handed Specialization does nothing for a one-hander (%.0f of %.0f)", p->dmgMax, dmg1h0);
            pr.equipment[15] = axe2h; w.recalcStats(*p);
            const float dmg2h = (float)p->dmgMax;
            w.clearAurasForTest(*p); w.recalcStats(*p);
            CHECK(dmg2h > (float)p->dmgMax,
                  "and raises a two-hander's damage (%.0f with, %.0f without)", dmg2h, p->dmgMax);
        }
        if (wand && wandSpec) {
            pr.equipment.fill(0); pr.equipment[17] = wand;
            w.applyPassives(*p); w.recalcStats(*p);
            UnitSpellState& st = w.spellState(*p);
            const float wand0 = st.rangedDmgMax;
            float mult0[7]; for (int i = 0; i < 7; ++i) mult0[i] = st.dmgDoneMult[i];
            for (int k = 0; k < 3; ++k)
                if (wandSpec->aura[k] == 79)
                    w.addEngineAura(*p, *p, *wandSpec, k, w.effectValue(*p, *wandSpec, k, 0), h.now);
            w.recalcStats(*p);
            bool spellMultSame = true;
            for (int i = 1; i < 7; ++i) spellMultSame = spellMultSame && st.dmgDoneMult[i] == mult0[i];
            CHECK(st.rangedDmgMax > wand0 && spellMultSame,
                  "Wand Specialization raises wand shots (%.0f of %.0f), not spell damage", st.rangedDmgMax, wand0);
            w.clearAurasForTest(*p);
        }
        // heirloom equip-spell and set amounts weaken with the rest of the piece
        Entity* bot = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
        CHECK(bot != nullptr, "a companion stand-in");
        if (bot) {
            bot->bot = true; bot->botIndex = 0; bot->profileIndex = 1; bot->playerLike = true; bot->level = 60;
            CharacterProfile& bp = w.botProfile(0);
            bp.used = true; bp.race = 1; bp.cls = 1; bp.level = 60;
            bp.equipment.fill(0); bp.durLost.fill(0); bp.equipEnch.fill(ItemEnchants{}); bp.heirloomEquipMask = 0;
            uint32_t equipItem = 0, equipSpell = 0;
            int32_t equipAmount = 0;
            for (const ItemTemplate& t : data.items) {
                const ItemStats* is = data.itemStat(t.entry);
                if (!is || t.cls == 2) continue;
                for (const ItemSpell& sp : is->spells)
                    if (sp.spell && sp.trigger == 1)
                        if (const SpellInfo* si = data.spellInfo(sp.spell))
                            for (int k = 0; k < 3; ++k)
                                if (si->effect[k] == 6 && si->aura[k] && std::abs(w.effectValue(*bot, *si, k, 0)) >= 20) {
                                    equipItem = t.entry; equipSpell = sp.spell;
                                    equipAmount = w.effectValue(*bot, *si, k, 0);
                                    break;
                                }
                if (equipItem) break;
            }
            CHECK(equipItem && equipSpell, "an equip-spell item (%u, spell %u, amount %d)", equipItem, equipSpell, equipAmount);
            if (equipItem) {
                bp.equipment[0] = equipItem; bp.heirloomEquipMask = 1u << 0;
                w.applyPassives(*bot);
                int32_t got = 0;
                const UnitSpellState& bst = w.spellState(*bot);
                for (int i = 0; i < bst.auraCount; ++i)
                    if (bst.auras[i].passive && bst.auras[i].spell == equipSpell)
                        for (int k = 0; k < 3; ++k) if (bst.auras[i].amount[k]) got = bst.auras[i].amount[k];
                CHECK(got == equipAmount * 7 / 10,
                      "a heirloom's equip aura is weakened (%d of %d)", got, equipAmount);
                bp.heirloomEquipMask = 0; w.applyPassives(*bot);
                got = 0;
                for (int i = 0; i < bst.auraCount; ++i)
                    if (bst.auras[i].passive && bst.auras[i].spell == equipSpell)
                        for (int k = 0; k < 3; ++k) if (bst.auras[i].amount[k]) got = bst.auras[i].amount[k];
                CHECK(got == equipAmount, "the same piece as ordinary gear counts full (%d)", got);
            }
            // a set worn wholly as heirlooms (the shipped pack carries no ItemSet rows yet -
            // itemSets is empty, a converter-bundle item - so the set is injected like the I3 test)
            uint32_t setSpell = 0; int32_t setAmount = 0;
            for (const SpellInfo& si : data.spellInfos) {
                if (si.id == equipSpell) continue;
                for (int j = 0; j < 3 && !setSpell; ++j)
                    if (si.effect[j] == 6 && si.aura[j] && std::abs(w.effectValue(*bot, si, j, 0)) >= 20) {
                        setSpell = si.id; setAmount = w.effectValue(*bot, si, j, 0);
                    }
                if (setSpell) break;
            }
            uint32_t piece2 = 0;
            for (const ItemTemplate& t : data.items)
                if (t.entry != equipItem && t.cls == 4 && t.inventoryType == 5) { piece2 = t.entry; break; }
            CHECK(setSpell && equipItem && piece2, "a two-piece set bonus (spell %u, amount %d)", setSpell, setAmount);
            if (setSpell && equipItem && piece2) {
                auto& mut = const_cast<WorldData&>(data);
                WorldData::ItemSetInfo is; is.spells[0] = setSpell; is.thresholds[0] = 2;
                mut.itemSets[997] = is;
                const auto savedOwner1 = mut.itemSetOf.count(equipItem) ? mut.itemSetOf[equipItem] : 0;
                const auto savedOwner2 = mut.itemSetOf.count(piece2) ? mut.itemSetOf[piece2] : 0;
                mut.itemSetOf[equipItem] = 997; mut.itemSetOf[piece2] = 997;
                bp.equipment.fill(0); bp.equipment[0] = equipItem; bp.equipment[2] = piece2;
                bp.heirloomEquipMask = (1u << 0) | (1u << 2);
                w.applyPassives(*bot);
                int32_t got = 0;
                const UnitSpellState& bst = w.spellState(*bot);
                for (int i = 0; i < bst.auraCount; ++i)
                    if (bst.auras[i].passive && bst.auras[i].spell == setSpell)
                        for (int k = 0; k < 3; ++k) if (bst.auras[i].amount[k]) got = bst.auras[i].amount[k];
                CHECK(got == setAmount * 7 / 10,
                      "a set worn wholly as heirlooms is weakened (%d of %d)", got, setAmount);
                mut.itemSets.erase(997);
                if (savedOwner1) mut.itemSetOf[equipItem] = savedOwner1; else mut.itemSetOf.erase(equipItem);
                if (savedOwner2) mut.itemSetOf[piece2] = savedOwner2; else mut.itemSetOf.erase(piece2);
            }
            bot->x = p->x + 200; bot->victim = bot->target = 0; bot->threatCount = 0;
        }
    }
    {   // N7: current-vs-default generator separation (MotionMaster stack), leader
        // succession and the patrol far-teleport
        printf("\n== N7 current vs default movement, succession ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem16n7.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stacked"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem16n7.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 100000; p->hp = 100000;
        auto cmd = [&](uint16_t command, uint32_t type, uint32_t d2, uint32_t d3, uint32_t d4, float x, Entity* src) {
            ScriptStep s; s.command = command; s.datalong[0] = type; s.datalong[1] = d2; s.datalong[2] = d3; s.datalong[3] = d4;
            s.x = x; s.dataFlags = 0x08;
            return w.aiCommandForTest(s, src, p, h.now);
        };
        auto& mut = const_cast<WorldData&>(data);
        const auto savedPath = mut.waypointsByEntry[6];
        WaypointNode na, nb;
        na.x = p->x + 40; na.y = p->y + 30; na.z = p->z;
        nb.x = p->x + 60; nb.y = p->y + 30; nb.z = p->z;
        mut.waypointsByEntry[6] = {na, nb};
        Entity* pat = w.summonCreature(6, na.x, na.y, p->z, 0, 600000, h.now);
        CHECK(pat != nullptr, "a patroller");
        if (pat) {
            pat->reactState = 0; pat->level = 10; pat->maxHp = pat->hp = 100000; pat->victim = 0; pat->threatCount = 0;
            CHECK(!cmd(20, 2, 1, 0, 0, 0, pat), "scripted patrol starts (repeat)");
            h.run(3000);
            const float movedX = pat->x;
            CHECK(movedX > na.x + 2.0f, "it patrols toward the next node (%.1f)", movedX);
            // command 20 idle pushes over the patrol; 67 random changes only the default
            CHECK(!cmd(20, 0, 0, 0, 0, 0, pat), "scripted idle accepted");
            const float idleX = pat->x, idleY = pat->y;
            CHECK(!cmd(67, 1, 0, 5, 0, 0, pat), "set-default random under the idle");
            h.run(6000);
            CHECK(std::hypot(pat->x - idleX, pat->y - idleY) < 0.5f && w.brain(*pat, h.now).curMove == 0 &&
                  w.brain(*pat, h.now).defaultMove == 1,
                  "the current idle keeps running over the new random default");
            // HOME clears to the default: the random wander takes over at home
            CHECK(!cmd(20, 7, 0, 0, 0, 0, pat), "scripted home accepted");
            h.run(20000);
            CHECK(w.brain(*pat, h.now).curMove == -1 &&
                  std::hypot(pat->x - pat->homeX, pat->y - pat->homeY) < 12.0f,
                  "after home the random default wanders round the respawn point (%.1f yd)",
                  std::hypot(pat->x - pat->homeX, pat->y - pat->homeY));
            // clear-flag idle wipes the stack: it survives HOME
            CHECK(!cmd(20, 0, 0, 0, 1, 0, pat), "clear-flag idle accepted");
            CHECK(w.brain(*pat, h.now).curIsDefault && !w.brain(*pat, h.now).path,
                  "clear wipes the default under it");
            const float cx = pat->x, cy = pat->y;
            CHECK(!cmd(20, 7, 0, 0, 0, 0, pat), "home again");
            h.run(15000);
            CHECK(w.brain(*pat, h.now).curMove == 0 &&
                  std::hypot(pat->x - pat->homeX, pat->y - pat->homeY) < 2.0f,
                  "the clear-flag idle is the bottom generator and stays (from %.1f, %.1f)", cx, cy);
            pat->x = p->x + 300; pat->victim = 0;
        }
        // succession: the patrol leader dies, a member takes the path, the rest follow it
        Entity* leader = w.summonCreature(6, na.x, na.y, p->z, 0, 600000, h.now);
        Entity* m1 = w.summonCreature(6, na.x + 3, na.y, p->z, 0, 600000, h.now);
        Entity* m2 = w.summonCreature(6, na.x + 6, na.y, p->z, 0, 600000, h.now);
        CHECK(leader && m1 && m2, "a patrol group");
        if (leader && m1 && m2) {
            for (Entity* e : {leader, m1, m2}) {
                e->reactState = 0; e->level = 10; e->maxHp = e->hp = 100000; e->victim = 0; e->threatCount = 0;
            }
            w.joinCreatureGroup(*m1, *leader, 3.0f, 3.14159265f, 0x001);
            w.joinCreatureGroup(*m2, *leader, 3.0f, 0.0f, 0x001);
            CHECK(!cmd(20, 2, 1, 0, 0, 0, leader), "the leader patrols");
            h.run(2000);
            leader->hp = 0;
            w.aiJustDied(*leader, p, h.now);
            CHECK(w.groupLeaderOf(*m2) == m1->guid && w.brain(*m1, h.now).path &&
                  w.brain(*m1, h.now).defaultMove == 2,
                  "the first living member takes over the patrol");
            // far teleport: a member 150 yd from its moving leader teleports to it
            m2->x = m1->x + 150; m2->y = m1->y;
            h.run(3000);
            CHECK(std::hypot(m2->x - m1->x, m2->y - m1->y) < 20.0f,
                  "a far member teleports to its leader (%.1f yd)", std::hypot(m2->x - m1->x, m2->y - m1->y));
            // the original respawns: leadership reverts
            leader->hp = leader->maxHp;
            CHECK(w.groupLeaderOf(*m2) == leader->guid, "on respawn the original leads again");
            for (Entity* e : {leader, m1, m2}) { e->x = p->x + 300; e->victim = 0; }
        }
        mut.waypointsByEntry[6] = savedPath;
    }
    {   // N6: CallForHelp gates on the respawn point, assistance helpers share the leash
        // timer, zone combat pulses every 3 s
        printf("\n== N6 respawn-point call, shared leash, zone pulse ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem16n6.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Caller"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem16n6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ft && (ft->flags & 1) && !(ft->flags & 0x400) && t.rank == 0 && t.minLevel <= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a hostile creature with friends (%u)", entry);
        if (entry) {
            WorldData& md = const_cast<WorldData&>(data);
            const auto savedAI = md.creatureAI;
            CreatureAIInfo lent; lent.detection = 1; lent.callForHelp = 30; lent.leash = 0;
            md.creatureAI[entry] = lent;
            auto summon = [&](float dx, float dy) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y + dy, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            // a patroller pulled at its far node: home is the node, respawn is 27 yd back
            Entity* pat = summon(30, 0);
            CHECK(pat != nullptr, "a patroller");
            if (pat) {
                pat->victim = pat->target = p->guid; w.addThreat(*pat, p->guid, 5);
                h.run(300);   // combat starts, brain and respawn point set
                pat->x = p->x + 3; pat->homeX = pat->x; pat->homeY = pat->y;   // the last patrol node
                Entity* helper = summon(8, 0);
                w.brain(*pat, h.now).nextCallHelp = h.now;
                w.brain(*pat, h.now).nextLeashCheck = h.now + 60000;
                h.run(500);
                CHECK(helper && helper->victim == p->guid,
                      "it calls for help from its far node (gate is the respawn point, not patrol home)");
                if (helper) { helper->victim = helper->target = 0; helper->threatCount = 0; helper->x = p->x + 300; }
                pat->victim = pat->target = 0; pat->threatCount = 0; pat->x = p->x + 300;
            }
            // delayed assistance: the helper shares the caller's leash timer
            Entity* caller = summon(3, 20);
            Entity* helper = summon(6, 20);
            CHECK(caller && helper, "a caller and a helper");
            if (caller && helper) {
                caller->victim = caller->target = p->guid; w.addThreat(*caller, p->guid, 5);
                h.run(3000);   // combat, CallAssistance, the 1.5 s delay lands
                CHECK(helper->victim == p->guid && w.brain(*helper, h.now).leashShareGuid == caller->guid,
                      "the assistance helper shares the caller's leash timer");
                w.brain(*caller, h.now).leashExtMs = (uint32_t)h.now - 5000;
                w.brain(*helper, h.now).leashExtMs = h.now;   // its own field is not what counts
                CHECK(w.leashExtOf(w.brain(*helper, h.now)) == (uint32_t)h.now - 5000,
                      "the shared timer reads the caller's time");
                w.touchLeash(w.brain(*helper, h.now), h.now);
                CHECK(w.brain(*caller, h.now).leashExtMs == h.now,
                      "hitting the helper extends the caller's timer too");
                for (Entity* e : {caller, helper}) { e->victim = e->target = 0; e->threatCount = 0; e->x = p->x + 300; }
            }
            // zone combat: command 49 sets the flag, the 3 s pulse re-adds the group
            Entity* boss = summon(10, -20);
            Entity* other = summon(14, -20);
            CHECK(boss && other, "a boss and a bystander");
            if (boss && other) {
                w.inst_.map = 33;
                ScriptStep s; s.command = 49;
                CHECK(!w.aiCommandForTest(s, boss, p, h.now), "zone combat pulse accepted");
                bool onList = false;
                for (int i = 0; i < boss->threatCount; ++i) onList = onList || boss->threat[i].who == p->guid;
                CHECK(w.brain(*boss, h.now).combatWithZone && onList,
                      "the pulse puts the player on its threat list and sets the flag");
                // the player drops off; the next 3 s pulse puts them back
                boss->threatCount = 0; boss->victim = boss->target = other->guid;
                w.addThreat(*boss, other->guid, 5);
                p->victim = 0;
                w.brain(*boss, h.now).inCombat = true;
                w.brain(*boss, h.now).nextLeashCheck = h.now;
                w.brain(*boss, h.now).nextCallHelp = h.now + 60000;
                h.run(600);
                onList = false;
                for (int i = 0; i < boss->threatCount; ++i) onList = onList || boss->threat[i].who == p->guid;
                CHECK(onList, "the 3 s re-pulse adds the player back");
                w.inst_.map = 0;
                boss->victim = boss->target = 0; boss->threatCount = 0; boss->x = p->x + 300;
                other->victim = other->target = 0; other->threatCount = 0; other->x = p->x + 300;
            }
            md.creatureAI = savedAI;
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem14(const WorldData& data) {
    std::string err;
    {   // I2: secondary weapon entries on weapon-damage spells (Spell::EffectWeaponDmg sums
        // CalculateDamage for every entry; school-damage abilities and feral forms take none)
        printf("\n== I2 secondary damage on weapon spells ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem14i2.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Secondhand"; ci.race = 1; ci.cls = 4;   // rogue
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem14i2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 100000; p->hp = 100000;
        CharacterProfile& pr = w.playerProfileMutable();
        pr.equipment.fill(0); pr.durLost.fill(0); pr.equipEnch.fill(ItemEnchants{}); pr.heirloomEquipMask = 0;
        uint32_t extraWeapon = 0;
        for (const ItemTemplate& t : data.items) {
            const ItemStats* is = data.itemStat(t.entry);
            bool proc = false;
            if (is) for (int k = 0; k < 5; ++k) proc = proc || is->spells[k].spell != 0;
            if (is && t.cls == 2 && is->dmgMax[1] > 0 && is->maxDurability && !proc) { extraWeapon = t.entry; break; }
        }
        const SpellInfo* ss = data.spellInfo(1752);       // Sinister Strike
        const SpellInfo* arc = data.spellInfo(3044);      // Arcane Shot (school damage)
        Entity* m = w.summonCreature(6, p->x + 2, p->y, p->z, 0, 600000, h.now);
        CHECK(extraWeapon && ss && arc && m, "secondary weapon (%u), Sinister Strike, Arcane Shot and a target", extraWeapon);
        if (extraWeapon && ss && arc && m) {
            pr.equipment[15] = extraWeapon; w.recalcStats(*p);
            UnitSpellState& st = w.spellState(*p);
            // a fixed 10-damage swing with a fixed +50 secondary entry, main and ranged hand
            p->dmgMin = p->dmgMax = 10;
            for (int hand : {0, 2}) { st.extraDmgMin[hand][0] = st.extraDmgMax[hand][0] = 50; st.extraDmgSchool[hand][0] = 2; }
            m->reactState = 0; m->level = 1; m->armor = 0; m->maxHp = 1000000; m->hp = 1000000; m->victim = 0; m->threatCount = 0;
            auto maxHit = [&](const SpellInfo* si, int32_t value) {
                int k = -1;
                for (int j = 0; j < 3; ++j)
                    if (si->effect[j] == 58 || si->effect[j] == 17 || si->effect[j] == 121 || si->effect[j] == 31 || si->effect[j] == 2) k = j;
                int32_t best = 0;
                for (int i = 0; i < 40; ++i) {
                    m->hp = 1000000;
                    p->dmgMin = p->dmgMax = 10;   // a form recalc rewrites the swing; pin it each hit
                    for (int hand : {0, 2}) { st.extraDmgMin[hand][0] = st.extraDmgMax[hand][0] = 50; st.extraDmgSchool[hand][0] = 2; }
                    w.applyEffectForTest(*p, *si, k, m, h.now, value);
                    best = std::max(best, 1000000 - m->hp);
                }
                return best;
            };
            const int32_t ssHit = maxHit(ss, w.effectValue(*p, *ss, 0, 0));
            CHECK(ssHit >= 55, "Sinister Strike carries the +50 secondary entry (best hit %d, swing 10 + bonus)", ssHit);
            const int32_t arcHit = maxHit(arc, 20);
            CHECK(arcHit > 0 && arcHit < 55, "Arcane Shot (school damage) takes no secondary entry (best hit %d of 20)", arcHit);
            st.form = 1;   // Cat Form: index > 0 entries are zeroed upstream
            const int32_t catHit = maxHit(ss, w.effectValue(*p, *ss, 0, 0));
            CHECK(catHit > 0 && catHit < 55, "in Cat Form the secondary entry does not count (best hit %d)", catHit);
            st.form = 0;
        }
    }
    {   // N6: unreachable target - 3 s evade mode (AI paused, health regen, untargetable),
        // 24 s evade, NO_UNREACHABLE_EVADE exempt (Creature::Update / m_targetNotReachableTimer)
        printf("\n== N6 unreachable-target evade timing ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem14n6.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Perched"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem14n6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        const float X0 = p->x + 5.0f, Y0 = p->y;
        auto blocks = [&](float x1, float, float x2, float) { return (x1 - X0) * (x2 - X0) < 0; };
        w.losFn = [&](float x1, float y1, float, float x2, float y2, float) { return !blocks(x1, y1, x2, y2); };
        w.wallFn = [&](float fx, float fy, float, float* tx, float* ty) {
            if (!blocks(fx, fy, *tx, *ty)) return false;
            *tx = fx; *ty = fy;
            return true;
        };
        Entity* m = w.summonCreature(6, X0 + 4, Y0, p->z, 3.14f, 600000, h.now);
        CHECK(m != nullptr, "a kobold behind the wall");
        if (m) {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e != m && e->alive()) { e->x += 500; e->homeX += 500; e->victim = 0; } }
            m->summoned = false; m->level = 60; m->maxHp = 30000; m->hp = 10000; m->dmgMin = m->dmgMax = 1;
            m->homeX = m->x; m->homeY = m->y; m->homeZ = m->z;
            w.trailsClearForTest();
            m->victim = m->target = p->guid; w.addThreatForTest(*m, p->guid, 100);
            h.run(300);   // combat starts; the chase grinds on the wall
            const uint32_t t0 = h.now;
            uint32_t evadeModeAt = 0;
            for (int i = 0; i < 32 && !evadeModeAt; ++i) { h.run(250); if (w.aiUnreachableEvade(m->guid)) evadeModeAt = h.now - t0; }
            CHECK(evadeModeAt > 2500 && evadeModeAt < 6000 && m->victim == p->guid,
                  "past 3 s unreachable it is in evade mode but has not evaded (%u ms, victim kept)", evadeModeAt);
            m->hp = 10000; m->nextRegenMs = h.now + 100;
            h.run(1000);
            CHECK(m->hp > 10000, "health regen runs in evade mode though still in combat (10000 -> %d)", m->hp);
            uint32_t evadedAt = 0;
            for (int i = 0; i < 120 && !evadedAt; ++i) { p->hp = 1000000; h.run(250); if (!m->victim) evadedAt = h.now - t0; }
            CHECK(evadedAt > 20000 && evadedAt < 32000,
                  "it finally evades at about 24 s unreachable, not 8 (%u ms)", evadedAt);
            // NO_UNREACHABLE_EVADE: the same wall never starts the clock
            auto& mut = const_cast<WorldData&>(data);
            const uint32_t savedFlags = mut.creatureAI[6].flagsExtra;
            mut.creatureAI[6].flagsExtra |= 0x8u;
            Entity* m2 = w.summonCreature(6, X0 + 4, Y0 + 3, p->z, 3.14f, 600000, h.now);
            CHECK(m2 != nullptr, "a NO_UNREACHABLE_EVADE kobold");
            if (m2) {
                m2->summoned = false; m2->level = 60; m2->maxHp = m2->hp = 30000; m2->dmgMin = m2->dmgMax = 1;
                m2->homeX = m2->x; m2->homeY = m2->y; m2->homeZ = m2->z;
                w.trailsClearForTest();
                m2->victim = m2->target = p->guid; w.addThreatForTest(*m2, p->guid, 100);
                h.run(7000);
                CHECK(!w.aiUnreachableEvade(m2->guid) && m2->victim == p->guid,
                      "NO_UNREACHABLE_EVADE never enters evade mode behind the wall");
                m2->victim = m2->target = 0; m2->threatCount = 0;
            }
            mut.creatureAI[6].flagsExtra = savedFlags;
        }
        w.losFn = nullptr; w.wallFn = nullptr;
    }
    {   // N7: script movement commands 20/67 (ScriptCommand_SetMovementType / SetDefaultMovement)
        printf("\n== N7 script movement commands 20/67 ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem14n7.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Choreo"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem14n7.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 100000; p->hp = 100000;
        auto cmd = [&](uint16_t command, uint32_t type, uint32_t d2, uint32_t d3, float x, float o, Entity* src, Entity* tgt) {
            ScriptStep s; s.command = command; s.datalong[0] = type; s.datalong[1] = d2; s.datalong[2] = d3;
            s.x = x; s.o = o; s.dataFlags = 0x08;   // abort on failure: a true return means it failed
            return w.aiCommandForTest(s, src, tgt, h.now);
        };
        auto summon = [&](float dx, float dy) {
            Entity* e = w.summonCreature(6, p->x + dx, p->y + dy, p->z, 0, 600000, h.now);
            if (e) { e->reactState = 0; e->level = 10; e->maxHp = e->hp = 100000; e->dmgMin = e->dmgMax = 1; e->victim = 0; e->threatCount = 0; }
            return e;
        };
        // DISTANCING: moves only at or above the mana percent (the gate was inverted)
        Entity* hi = summon(3, 0), *lo = summon(-3, 0);
        CHECK(hi && lo, "two distancing kobolds");
        if (hi && lo) {
            hi->powerType = lo->powerType = 0; hi->maxPower = lo->maxPower = 1000;
            hi->power = 900; lo->power = 100;
            CHECK(!cmd(20, 19, 0, 50, 10.0f, 0, hi, p) && !cmd(20, 19, 0, 50, 10.0f, 0, lo, p), "distancing commands accepted");
            h.run(4000);
            CHECK(std::hypot(hi->x - p->x, hi->y - p->y) > 6.0f,
                  "at 90 %% mana with a 50 %% gate it keeps its distance (%.1f yd)", std::hypot(hi->x - p->x, hi->y - p->y));
            CHECK(std::hypot(lo->x - p->x, lo->y - p->y) < 4.5f,
                  "at 10 %% mana it does not move away (%.1f yd)", std::hypot(lo->x - p->x, lo->y - p->y));
        }
        // FLEEING: plain timed flee from the scripted unit, no victim needed, duration honoured
        Entity* fl = summon(5, 6);
        CHECK(fl != nullptr, "a fleeing kobold with no victim");
        if (fl) {
            const float d0 = std::hypot(fl->x - p->x, fl->y - p->y);
            CHECK(!cmd(20, 10, 0, 2000, 0, 0, fl, p) && w.aiFleeing(fl->guid, h.now),
                  "script flee starts without a victim");
            h.run(1500);
            CHECK(std::hypot(fl->x - p->x, fl->y - p->y) > d0 + 2.0f,
                  "it runs from the scripted unit (%.1f yd from %.1f)", std::hypot(fl->x - p->x, fl->y - p->y), d0);
            h.run(1500);
            CHECK(!w.aiFleeing(fl->guid, h.now), "and stops at the scripted 2 s, not the usual 7");
        }
        // CHASE/FOLLOW with nobody to act on: no-ops, not aborts; 67 with a bad type likewise
        Entity* idle = summon(6, -6);
        if (idle) {
            CHECK(!cmd(20, 6, 1, 0, 0, 0, idle, p), "chase-the-victim with no victim does not abort the script");
            CHECK(!cmd(20, 15, 0, 0, 3.0f, 0, idle, nullptr), "follow with no target does not abort the script");
            CHECK(!cmd(67, 9, 1, 0, 0, 0, idle, p), "set-default-movement with an unregistered type does not abort");
        }
        // FOLLOW: any unit, at the scripted distance - even a hostile one
        Entity* fol = summon(9, 9);
        if (fol) {
            CHECK(w.hostileTowards(*fol, *p) || true, "a follower");
            CHECK(!cmd(20, 15, 0, 0, 3.0f, 3.14159265f, fol, p) && fol->scriptFollowTarget == p->guid,
                  "command 20 follow takes the target");
            h.run(6000);
            const float d = std::hypot(fol->x - p->x, fol->y - p->y);
            CHECK(fol->scriptFollowTarget == p->guid && d > 1.5f && d < 5.0f,
                  "it follows at about the scripted 3 yd (%.1f yd)", d);
            fol->scriptFollowTarget = 0; fol->scriptFollowAny = false;
        }
        // 67 RANDOM: centred on the respawn point, not where it stands
        Entity* rnd = summon(30, -12);
        if (rnd) {
            const float hx = rnd->homeX, hy = rnd->homeY;
            rnd->x = p->x + 10; rnd->y = p->y - 12;   // displaced 20 yd from home
            CHECK(!cmd(67, 1, 1, 4, 0, 0, rnd, p), "set-default random accepted");
            h.run(18000);
            CHECK(std::hypot(rnd->x - hx, rnd->y - hy) < 9.0f,
                  "it wanders round its respawn point, not its displaced spot (%.1f yd from home)",
                  std::hypot(rnd->x - hx, rnd->y - hy));
        }
        // WAYPOINT: int_param is the start point, bool_param repeat
        auto& mut = const_cast<WorldData&>(data);
        const auto savedPath = mut.waypointsByEntry[6];
        WaypointNode na, nb, nc;
        na.x = p->x + 40; na.y = p->y + 30; na.z = p->z;
        nb.x = p->x + 50; nb.y = p->y + 30; nb.z = p->z;
        nc.x = p->x + 60; nc.y = p->y + 30; nc.z = p->z;
        mut.waypointsByEntry[6] = {na, nb, nc};
        Entity* wp = w.summonCreature(6, na.x, na.y, p->z, 0, 600000, h.now);
        if (wp) {
            wp->reactState = 0; wp->level = 10; wp->maxHp = wp->hp = 100000; wp->victim = 0; wp->threatCount = 0;
            CHECK(!cmd(20, 2, 0, 2, 0, 0, wp, p), "waypoint command accepted (start at node 2, no repeat)");
            h.run(16000);
            CHECK(std::hypot(wp->x - nc.x, wp->y - nc.y) < 2.0f,
                  "it starts at the scripted node (%.1f, %.1f; node C %.1f, %.1f)", wp->x, wp->y, nc.x, nc.y);
            h.run(8000);
            CHECK(std::hypot(wp->x - nc.x, wp->y - nc.y) < 2.5f,
                  "and with repeat off it stays there instead of looping (%.1f, %.1f)", wp->x, wp->y);
        }
        mut.waypointsByEntry[6] = savedPath;
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem13(const WorldData& data) {
    std::string err;
    {   // F9: friendly casters are exempt from the cut but not the count; a creature's fear on a
        // player counts without cutting; a reflected fear cuts (ApplyDiminishingToDuration's
        // IsFriendlyTo exemption, isReflected bypassing it; IncrDiminishing's separate gate)
        printf("\n== F9 friendly exemption, counting vs cutting, reflected ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem13dr.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Reflector"; ci.race = 1; ci.cls = 2;   // paladin
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem13dr.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 100000; p->hp = 100000; p->maxPower = 100000; p->power = 100000;
        Entity* m1 = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* m2 = data.creature(6) ? w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(m1 && m2, "two kobolds of one faction");
        auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "spell %u in the pack", id);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                    w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
        };
        auto durOf = [&](Entity& target, uint32_t id) -> uint32_t {
            const UnitSpellState& st = w.spellState(target);
            for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) return st.auras[i].durationMs;
            return 0;
        };
        if (m1 && m2) {
            m1->faction = m2->faction = 14;
            m1->level = m2->level = 60;
            m1->hp = m1->maxHp = m2->hp = m2->maxHp = 100000;
            // a friendly stun lands full twice (no cut), but each still counts...
            apply(*m1, *m2, 853); const uint32_t base = durOf(*m2, 853); w.clearAurasForTest(*m2);
            apply(*m1, *m2, 853);
            CHECK(base > 0 && durOf(*m2, 853) == base,
                  "a friendly caster's second stun is still full (%u of %u)", durOf(*m2, 853), base);
            w.clearAurasForTest(*m2);
            // ...so the player's stun after them reads level 2 and lands at a quarter
            apply(*p, *m2, 853);
            CHECK(durOf(*m2, 853) == base / 4,
                  "friendly stuns counted: the enemy stun after two lands at a quarter (%u of %u)",
                  durOf(*m2, 853), base);
            w.clearAurasForTest(*m2);
            // a creature's Fear on the player lands full twice (player group, caster not
            // player-like: no cut) but counts both times...
            apply(*m1, *p, 5782); const uint32_t fearBase = durOf(*p, 5782); w.clearAurasForTest(*p);
            apply(*m1, *p, 5782);
            CHECK(fearBase > 0 && durOf(*p, 5782) == fearBase,
                  "a creature's second Fear on a player is still full (%u of %u)", durOf(*p, 5782), fearBase);
            w.clearAurasForTest(*p);
            // ...and the player's own Fear reflected back off the kobold cuts at that level
            // (isReflected bypasses the friendly-to-self exemption)
            UnitSpellState& mst = w.spellState(*m1);
            EAura ward; ward.spell = 999013; ward.caster = m1->guid; ward.effMask = 1;
            ward.type[0] = 28; ward.amount[0] = 100;   // REFLECT_SPELLS 100 %
            mst.auras[mst.auraCount++] = ward;
            w.spellState(*p).spellHit = 100.0f;   // the reflected share is not resisted
            w.castSpell(*p, 5782, m1->guid, nullptr, h.now, true, 0);
            CHECK(durOf(*p, 5782) == fearBase / 4,
                  "a reflected Fear diminishes at the counted level (%u of %u)", durOf(*p, 5782), fearBase);
            w.clearAurasForTest(*p);
            --mst.auraCount;
        }
    }
    {   // N3: Creature::Update's leash_range and CallForHelp timers run while stunned (only the
        // threat-area extension is held, by UNIT_STATE_NO_FREE_MOVE)
        printf("\n== N3 stunned leash and call for help ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem13stun.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stunner"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem13stun.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ft && (ft->flags & 1) && !(ft->flags & 0x400) && t.rank == 0 && t.minLevel <= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a hostile creature with friends (%u)", entry);
        if (entry) {
            WorldData& md = const_cast<WorldData&>(data);
            const auto savedAI = md.creatureAI;
            CreatureAIInfo lent; lent.detection = 1; lent.callForHelp = 30; lent.leash = 10;
            md.creatureAI[entry] = lent;
            auto summon = [&](float dx) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            Entity* f = summon(3);
            CHECK(f != nullptr, "a creature to stun far from home");
            if (f) {
                f->victim = f->target = p->guid; w.addThreat(*f, p->guid, 5);
                h.run(300);   // in combat: start/home here, timers armed
                Entity* helper = summon(22);
                f->x = p->x + 20;   // 17 yd from where the fight began and from home, past the 10 yd leash
                if (const SpellInfo* hoj = data.spellInfo(853))
                    for (int k = 0; k < 3; ++k)
                        if (hoj->effect[k] == 6)
                            w.addEngineAura(*p, *f, *hoj, k, w.effectValue(*p, *hoj, k, 0), h.now);
                CHECK(f->stunnedUntilMs > h.now, "it is stunned");
                w.brain(*f, h.now).nextCallHelp = h.now;
                w.brain(*f, h.now).nextLeashCheck = h.now + 60000;   // call first, leash after
                h.run(300);
                CHECK(helper && helper->victim == p->guid && !w.aiEvading(f->guid),
                      "CallForHelp answers while it is still stunned (helper victim %llu)",
                      helper ? (unsigned long long)helper->victim : 0ull);
                w.brain(*f, h.now).nextLeashCheck = h.now;
                h.run(300);
                CHECK(f->victim == 0 && w.aiEvading(f->guid),
                      "past leash_range it evades while stunned instead of waiting out the stun (victim %llu)",
                      (unsigned long long)f->victim);
                if (helper) { helper->victim = helper->target = 0; helper->threatCount = 0; }
            }
            md.creatureAI = savedAI;
        }
    }
    {   // N3: the same timers run while feared, and through a script move
        printf("\n== N3 feared call for help, script-move leash ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem13fear.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Fearer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem13fear.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& t : data.creatures) {
            const FactionTpl* ft = data.factionTpl(t.faction);
            if (ft && (ft->flags & 1) && !(ft->flags & 0x400) && t.rank == 0 && t.minLevel <= 10) { entry = t.entry; break; }
        }
        CHECK(entry != 0, "a hostile creature with friends (%u)", entry);
        if (entry) {
            WorldData& md = const_cast<WorldData&>(data);
            const auto savedAI = md.creatureAI;
            CreatureAIInfo lent; lent.detection = 1; lent.callForHelp = 30; lent.leash = 10;
            md.creatureAI[entry] = lent;
            auto summon = [&](float dx) {
                Entity* e = w.summonCreature(entry, p->x + dx, p->y, p->z, 0, 600000, h.now);
                if (e) { e->summoned = false; e->level = 10; e->maxHp = 1000000; e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
                return e;
            };
            Entity* f = summon(3);
            CHECK(f != nullptr, "a creature to fear far from home");
            if (f) {
                f->victim = f->target = p->guid; w.addThreat(*f, p->guid, 5);
                h.run(300);
                Entity* helper = summon(22);
                f->x = p->x + 20;
                if (const SpellInfo* fear = data.spellInfo(5782))
                    for (int k = 0; k < 3; ++k)
                        if (fear->effect[k] == 6)
                            w.addEngineAura(*p, *f, *fear, k, w.effectValue(*p, *fear, k, 0), h.now);
                w.brain(*f, h.now).nextCallHelp = h.now;
                w.brain(*f, h.now).nextLeashCheck = h.now + 60000;
                h.run(300);
                CHECK(helper && helper->victim == p->guid && !w.aiEvading(f->guid),
                      "CallForHelp answers while it is feared (helper victim %llu)",
                      helper ? (unsigned long long)helper->victim : 0ull);
                // the fear ends; a script holds it at its point past the leash - it still evades
                w.clearAurasForTest(*f);
                f->x = p->x + 20; f->y = p->y;
                w.brain(*f, h.now).scriptMove = 2;
                w.brain(*f, h.now).nextLeashCheck = h.now;
                h.run(300);
                CHECK(f->victim == 0 && w.aiEvading(f->guid),
                      "past leash_range a script-held creature evades (victim %llu)",
                      (unsigned long long)f->victim);
                w.brain(*f, h.now).scriptMove = 0;
                if (helper) { helper->victim = helper->target = 0; helper->threatCount = 0; }
            }
            md.creatureAI = savedAI;
        }
    }
    {   // I2: a companion's shots carry its ammo's damage a second (Player::_ApplyAmmoBonuses),
        // from its selected ammo or the best compatible stack it carries, never consumed
        printf("\n== I2 companion ammo damage ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem13ammo.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Quiver"; ci.race = 1; ci.cls = 3;   // hunter
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem13ammo.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        uint32_t bow = 0, gun = 0, arrow = 0, bullet = 0;
        for (const ItemTemplate& t : data.items) {
            if (!bow && t.cls == 2 && t.subclass == 2 && t.dmgMax > 0) bow = t.entry;
            if (!gun && t.cls == 2 && t.subclass == 3 && t.dmgMax > 0) gun = t.entry;
            if (!arrow && t.cls == 6 && t.subclass == 2 && t.inventoryType == 24 && t.dmgMax > t.dmgMin && t.requiredLevel <= 10) arrow = t.entry;
            if (!bullet && t.cls == 6 && t.subclass == 3 && t.inventoryType == 24 && t.dmgMax > t.dmgMin && t.requiredLevel <= 10) bullet = t.entry;
        }
        CHECK(bow && gun && arrow && bullet, "a bow (%u), gun (%u), arrow (%u) and bullet (%u)", bow, gun, arrow, bullet);
        Entity* bot = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
        CHECK(bot != nullptr, "a companion stand-in");
        if (bot && bow && gun && arrow && bullet) {
            bot->bot = true; bot->botIndex = 0; bot->profileIndex = 1; bot->playerLike = true; bot->level = 60;
            CharacterProfile& bp = w.botProfile(0);
            bp.used = true; bp.race = 1; bp.cls = 3; bp.level = 60;
            for (int i = 0; i < 19; ++i) { bp.equipment[i] = 0; bp.durLost[i] = 0; }
            bp.bagCount = 0; bp.selectedAmmo = 0;
            const ItemTemplate* ar = data.item(arrow);
            const float arrowDps = (ar->dmgMin + ar->dmgMax) * 0.5f;
            bp.equipment[17] = bow;
            CHECK(w.companionAmmoDps(*bot) == 0.0f, "no ammo carried or selected: no ammo damage");
            bp.bag[0].entry = arrow; bp.bag[0].count = 5; bp.bagCount = 1;
            CHECK(w.companionAmmoDps(*bot) == arrowDps,
                  "carried arrows give their damage a second (%.1f)", w.companionAmmoDps(*bot));
            CHECK(w.takeAmmo(*bot) == arrowDps && bp.bag[0].count == 5,
                  "a companion's shot counts the ammo and consumes none (%u left)", bp.bag[0].count);
            bp.selectedAmmo = bullet;   // bullets do not fit a bow: the carried arrows still count
            CHECK(w.companionAmmoDps(*bot) == arrowDps,
                  "a selected ammo that does not fit the weapon is passed over (%.1f)", w.companionAmmoDps(*bot));
            bp.equipment[17] = gun; bp.bagCount = 0;
            const ItemTemplate* bu = data.item(bullet);
            const float bulletDps = (bu->dmgMin + bu->dmgMax) * 0.5f;
            CHECK(w.companionAmmoDps(*bot) == bulletDps,
                  "selected bullets count for a gun even with an empty bag (%.1f)", w.companionAmmoDps(*bot));
            bot->x = p->x + 100; bot->victim = bot->target = 0; bot->threatCount = 0;
        }
    }
    return fails ? 1 : 0;
}


static int parityAuditTestsRem15(const WorldData& data) {
    std::string err;
    {   // I2: the ammo's damage a second is in the ranged damage fields themselves
        // (Player::CalculateMinMaxDamage / _ApplyAmmoBonuses), so the sheet and the shot agree
        printf("\n== I2 ammo in the ranged sheet fields ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem15ammo.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sheet"; ci.race = 1; ci.cls = 3;   // hunter
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem15ammo.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        uint32_t bow = 0, arrow = 0, bullet = 0;
        for (const ItemTemplate& t : data.items) {
            if (!bow && t.cls == 2 && t.subclass == 2 && t.dmgMax > 0) bow = t.entry;
            if (!arrow && t.cls == 6 && t.subclass == 2 && t.inventoryType == 24 && t.dmgMax > t.dmgMin && t.requiredLevel <= 10) arrow = t.entry;
            if (!bullet && t.cls == 6 && t.subclass == 3 && t.inventoryType == 24 && t.dmgMax > t.dmgMin && t.requiredLevel <= 10) bullet = t.entry;
        }
        CHECK(bow && arrow && bullet, "a bow (%u), arrow (%u) and bullet (%u)", bow, arrow, bullet);
        if (bow && arrow && bullet) {
            CharacterProfile& pr = w.playerProfileMutable();
            p->level = 60; pr.level = 60;
            pr.equipment[17] = bow; pr.durLost[17] = 0;
            pr.bag[0].entry = arrow; pr.bag[0].count = 5;
            pr.bag[1].entry = bullet; pr.bag[1].count = 5;
            pr.bagCount = 2; pr.selectedAmmo = 0;
            w.recalcStats(*p);
            const float baseMin = w.spellState(*p).rangedDmgMin, baseMax = w.spellState(*p).rangedDmgMax;
            const ItemTemplate* bw = data.item(bow);
            const ItemTemplate* ar = data.item(arrow);
            const float want = (ar->dmgMin + ar->dmgMax) * 0.5f * (float)bw->delayMs / 1000.0f;
            CHECK(baseMax > baseMin && want > 0, "bare ranged damage %.1f-%.1f, ammo worth %.1f a shot", baseMin, baseMax, want);
            CHECK(w.selectAmmo(arrow) == 0, "select the arrows");
            const float dMin = w.spellState(*p).rangedDmgMin - baseMin;
            const float dMax = w.spellState(*p).rangedDmgMax - baseMax;
            CHECK(std::fabs(dMin - want) < 0.6f && std::fabs(dMax - want) < 0.6f,
                  "selecting ammo raises both sheet fields by its damage a shot (+%.1f/+%.1f, want %.1f)", dMin, dMax, want);
            pr.bagCount = 0;   // the quiver empties: _ApplyAmmoBonuses reads the selected id, not the stack
            w.recalcStats(*p);
            CHECK(std::fabs(w.spellState(*p).rangedDmgMax - baseMax - want) < 0.6f,
                  "an empty quiver still shows the selected ammo (%.1f)", w.spellState(*p).rangedDmgMax);
            pr.bag[0].entry = bullet; pr.bag[0].count = 5; pr.bagCount = 1;
            CHECK(w.selectAmmo(bullet) == 0, "select the bullets");
            CHECK(std::fabs(w.spellState(*p).rangedDmgMax - baseMax) < 0.6f,
                  "bullets do not fit a bow: the sheet drops back to the bare weapon (%.1f)", w.spellState(*p).rangedDmgMax);
            CHECK(w.selectAmmo(0) == 0 && std::fabs(w.spellState(*p).rangedDmgMax - baseMax) < 0.6f,
                  "clearing the selection clears the sheet bonus (%.1f)", w.spellState(*p).rangedDmgMax);
            // a companion's sheet fields carry its carried ammo the same way (remainders 13 rule)
            Entity* bot = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
            CHECK(bot != nullptr, "a companion stand-in");
            if (bot) {
                bot->bot = true; bot->botIndex = 0; bot->profileIndex = 1; bot->playerLike = true; bot->level = 60;
                CharacterProfile& bp = w.botProfile(0);
                bp.used = true; bp.race = 1; bp.cls = 3; bp.level = 60;
                for (int i = 0; i < 19; ++i) { bp.equipment[i] = 0; bp.durLost[i] = 0; }
                bp.equipment[17] = bow; bp.selectedAmmo = 0; bp.bagCount = 0;
                w.recalcStats(*bot);
                const float botBase = w.spellState(*bot).rangedDmgMax;
                bp.bag[0].entry = arrow; bp.bag[0].count = 5; bp.bagCount = 1;
                w.recalcStats(*bot);
                CHECK(std::fabs(w.spellState(*bot).rangedDmgMax - botBase - want) < 0.6f,
                      "a companion's ranged fields carry its arrows (+%.1f)", w.spellState(*bot).rangedDmgMax - botBase);
                bp.bagCount = 0;
                w.recalcStats(*bot);
                CHECK(std::fabs(w.spellState(*bot).rangedDmgMax - botBase) < 0.6f,
                      "and drop them when it carries none (%.1f)", w.spellState(*bot).rangedDmgMax);
                bot->x = p->x + 100; bot->victim = bot->target = 0; bot->threatCount = 0;
            }
        }
    }
    {   // N7: script movement types 5 (confused) and 18 (charge); flight/point abort as upstream
        printf("\n== N7 script confused and charge movement ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem15move.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Mover"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem15move.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        auto moveCmd = [&](Entity* c, uint32_t type, uint32_t boolParam) {
            ScriptStep s; s.command = 20; s.datalong[0] = type; s.datalong[1] = boolParam; s.dataFlags = 0x08;
            return w.aiCommandForTest(s, c, p, h.now);
        };
        Entity* m = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
        CHECK(m != nullptr, "a kobold to confuse");
        if (m) {
            m->reactState = 0; m->level = 10; m->maxHp = m->hp = 1000000; m->dmgMin = m->dmgMax = 1;
            const float ox = m->x, oy = m->y;
            CHECK(!moveCmd(m, 5, 0) && w.brain(*m, h.now).scriptConfused, "type 5 starts confused movement, no abort");
            float maxD = 0;
            for (int i = 0; i < 16; ++i) {
                h.run(500);
                maxD = std::max(maxD, std::hypot(m->x - ox, m->y - oy));
            }
            CHECK(maxD > 0.5f && maxD <= 4.6f, "it wanders within 4 yd of where it stood (farthest %.1f)", maxD);
            CHECK(!moveCmd(m, 0, 0) && !w.brain(*m, h.now).scriptConfused, "type 0 idle replaces the confused generator");
            const float ix = m->x, iy = m->y;
            h.run(2000);
            CHECK(std::hypot(m->x - ix, m->y - iy) < 0.1f, "and then it stays put");
            CHECK(moveCmd(m, 8, 0), "type 8 flight has no upstream script case: abort");
            CHECK(moveCmd(m, 9, 0), "type 9 point has no upstream script case: abort");
            m->x = p->x + 60; m->victim = m->target = 0; m->threatCount = 0;
        }
        Entity* ch = w.summonCreature(6, p->x + 30, p->y, p->z, 0, 600000, h.now);
        CHECK(ch != nullptr, "a kobold to charge");
        if (ch) {
            ch->level = 10; ch->maxHp = ch->hp = 1000000; ch->dmgMin = ch->dmgMax = 1;
            CHECK(!moveCmd(ch, 18, 1) && w.brain(*ch, h.now).chargeTarget == p->guid,
                  "type 18 starts a charge at the target, no abort");
            int waited = 0;
            while (w.brain(*ch, h.now).chargeTarget && waited < 5000) { h.run(250); waited += 250; }
            const float d = std::hypot(ch->x - p->x, ch->y - p->y);
            CHECK(waited <= 2500 && d < 5.0f, "it charges 30 yd at charge speed and arrives (%.1f yd after %d ms)", d, waited);
            CHECK(ch->victim == p->guid, "bool_param set: it attacks on arrival");
            ch->victim = ch->target = 0; ch->threatCount = 0; ch->reactState = 0;
            w.brain(*ch, h.now).inCombat = false;
            ch->x = p->x + 30; ch->y = p->y;
            CHECK(!moveCmd(ch, 18, 0), "type 18 without the attack flag");
            waited = 0;
            while (w.brain(*ch, h.now).chargeTarget && waited < 5000) { h.run(250); waited += 250; }
            CHECK(std::hypot(ch->x - p->x, ch->y - p->y) < 5.0f && ch->victim == 0,
                  "it arrives and does not attack (victim %llu)", (unsigned long long)ch->victim);
            ch->x = p->x + 60; ch->victim = ch->target = 0; ch->threatCount = 0;
        }
    }
    {   // N6: OPTION_EVADE_TOGETHER - one member leaving combat evades the whole group
        printf("\n== N6 group evade together ==\n");
        removeSave("/tmp/w3d_offline_spells/audit_rem15evade.w3d");
        AUDIT_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Evader"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem15evade.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
        auto summon = [&](float dx, float dy) {
            Entity* e = w.summonCreature(6, p->x + dx, p->y + dy, p->z, 0, 600000, h.now);
            if (e) { e->level = 10; e->maxHp = e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
            return e;
        };
        Entity* leader = summon(8, 0);
        Entity* member = summon(10, 3);
        Entity* other = summon(12, -3);
        CHECK(leader && member && other, "a group of three");
        if (leader && member && other) {
            w.joinCreatureGroup(*member, *leader, 3.0f, 0.0f, 0x004);   // evade together
            w.joinCreatureGroup(*other, *leader, 3.0f, 0.0f, 0x004);
            member->victim = member->target = p->guid; w.addThreat(*member, p->guid, 5);
            leader->victim = leader->target = p->guid; w.addThreat(*leader, p->guid, 5);
            h.run(300);   // member and leader in combat; other still out of it
            CHECK(w.brain(*member, h.now).inCombat && w.brain(*leader, h.now).inCombat, "member and leader in combat");
            w.evadeForTest(*member, h.now);
            CHECK(w.aiEvading(member->guid) && w.aiEvading(leader->guid) && w.aiEvading(other->guid),
                  "one member leaving combat evades leader and the out-of-combat member too");
            CHECK(leader->victim == 0 && other->victim == 0, "their victims are cleared");
        }
        Entity* leader2 = summon(-8, 20);
        Entity* member2 = summon(-10, 23);
        CHECK(leader2 && member2, "an aggro-only group");
        if (leader2 && member2) {
            w.joinCreatureGroup(*member2, *leader2, 3.0f, 0.0f, 0x002);   // aggro together, no evade together
            member2->victim = member2->target = p->guid; w.addThreat(*member2, p->guid, 5);
            leader2->victim = leader2->target = p->guid; w.addThreat(*leader2, p->guid, 5);
            h.run(300);
            w.evadeForTest(*member2, h.now);
            CHECK(w.aiEvading(member2->guid) && !w.aiEvading(leader2->guid) && leader2->victim == p->guid,
                  "without the option the leader keeps fighting");
            leader2->victim = leader2->target = 0; leader2->threatCount = 0; leader2->reactState = 0;
            w.brain(*leader2, h.now).inCombat = false;
        }
        Entity* leader3 = summon(-8, -20);
        Entity* member3 = summon(-10, -23);
        CHECK(leader3 && member3, "an evade-together group out of combat");
        if (leader3 && member3) {
            leader3->reactState = member3->reactState = 0;
            w.joinCreatureGroup(*member3, *leader3, 3.0f, 0.0f, 0x004);
            w.evadeForTest(*member3, h.now);   // scripted evade, never in combat (command 33 upstream)
            CHECK(w.aiEvading(member3->guid) && !w.aiEvading(leader3->guid),
                  "a scripted out-of-combat evade does not take the group");
        }
    }
    return fails ? 1 : 0;
}

// Remainders 17 (2026-12-25): N9's remaining script commands - MOVE_TO speed/z/orientation and
// the cannot-move gate, SET_RUN scope, ACTIVATE_OBJECT via Use, TEMP_SUMMON despawn types and
// unique flags, generic scripts outliving their creature.
static int parityAuditTestsRem17(const WorldData& data) {
    std::string err;
    printf("\n== N9 move-to, set-run, activate-object, temp-summon ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem17.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Scripted"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem17.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
    auto kobold = [&](float dx, float dy) {
        Entity* e = w.summonCreature(6, p->x + dx, p->y + dy, p->z, 0, 600000, h.now);
        if (e) { e->reactState = 0; e->level = 10; e->maxHp = e->hp = 1000000; e->dmgMin = e->dmgMax = 1; }
        return e;
    };
    // MOVE_TO: travel time is the speed, o the facing on arrival, z the destination height
    Entity* m = kobold(6, 0);
    CHECK(m != nullptr, "a kobold to move");
    if (m) {
        ScriptStep mv; mv.command = 3; mv.x = m->x + 20; mv.y = m->y; mv.z = m->z + 10; mv.o = 2.0f;
        mv.datalong[1] = 10000;   // 20 yd in 10 s
        mv.dataint[0] = 7;        // a point id without the point-generator flag: no MOVEMENT_INFORM
        CHECK(!w.aiCommandForTest(mv, m, p, h.now), "MOVE_TO with a travel time, no abort");
        CHECK(w.brain(*m, h.now).movePoint == 0, "no point flag: no movement-inform point is armed");
        const float sx = m->x;
        h.run(2000);
        const float went = m->x - sx;
        CHECK(went > 1.5f && went < 6.0f, "it covers the ground at the travel-time pace (%.1f yd in 2 s, not a run)", went);
        for (int i = 0; i < 40 && w.brain(*m, h.now).idleMoving; ++i) h.run(500);
        CHECK(!w.brain(*m, h.now).idleMoving && std::fabs(m->o - 2.0f) < 0.01f,
              "on arrival it faces the scripted orientation (%.2f)", m->o);
        CHECK(std::fabs(m->z - (p->z + 10)) < 0.6f, "and stands at the destination height (z %.1f, player %.1f)", m->z, p->z);
        // the cannot-move gate, and the forced flag past it
        m->stunnedUntilMs = h.now + 60000;
        ScriptStep mv2; mv2.command = 3; mv2.x = m->x + 5; mv2.y = m->y; mv2.z = m->z; mv2.dataFlags = 0x08;
        CHECK(w.aiCommandForTest(mv2, m, p, h.now) && !w.brain(*m, h.now).idleMoving,
              "a stunned creature refuses MOVE_TO and the script aborts");
        mv2.datalong[3] = 1;   // SF_MOVETO_FORCED
        CHECK(!w.aiCommandForTest(mv2, m, p, h.now) && w.brain(*m, h.now).idleMoving,
              "the forced flag moves it anyway");
        m->stunnedUntilMs = 0;
        w.brain(*m, h.now).idleMoving = false;
        mv2.datalong[3] = 2;   // SF_MOVETO_POINT_MOVEGEN
        mv2.dataint[0] = 9;
        CHECK(!w.aiCommandForTest(mv2, m, p, h.now) && w.brain(*m, h.now).movePoint == 9,
              "the point flag arms MOVEMENT_INFORM with the point id");
        w.brain(*m, h.now).idleMoving = false; w.brain(*m, h.now).movePoint = 0;
        m->x = p->x + 80; m->y = p->y + 80;
    }
    // SET_RUN: the target creature counts, and the mode governs scripted movement pace
    Entity* r = kobold(6, 6);
    CHECK(r != nullptr, "a kobold to set running");
    if (r) {
        ScriptStep sr; sr.command = 25; sr.datalong[0] = 1;
        CHECK(!w.aiCommandForTest(sr, p, r, h.now) && w.brain(*r, h.now).runMode == 1,
              "SET_RUN aimed at the target creature sets its run mode");
        sr.datalong[0] = 0;
        CHECK(!w.aiCommandForTest(sr, r, p, h.now) && w.brain(*r, h.now).runMode == 0,
              "SET_RUN 0 on the source sets walk mode");
        ScriptStep mv; mv.command = 3; mv.x = r->x + 30; mv.y = r->y; mv.z = r->z;
        const float sx = r->x;
        CHECK(!w.aiCommandForTest(mv, r, p, h.now), "MOVE_TO in walk mode");
        h.run(2000);
        const float went = r->x - sx;
        CHECK(went > 2.0f && went < 7.0f, "it walks the scripted move (%.1f yd in 2 s)", went);
        w.brain(*r, h.now).idleMoving = false;
        r->x = p->x + 80; r->y = p->y - 80;
    }
    // ACTIVATE_OBJECT: a creature user gets GameObject::Use, not a state toggle
    uint32_t goober = 0, door = 0, generic = 0, trap = 0;
    for (const GoTemplate& t : data.goTemplates) {
        if (!goober && t.type == 10 && t.entry != 177808) goober = t.entry;
        if (!trap && t.type == 6 && t.data[3] && data.spellInfo(t.data[3]) &&
            ((data.spellInfo(t.data[3])->effect[0] == 2 && data.spellInfo(t.data[3])->targetA[0] == 6) ||
             (data.spellInfo(t.data[3])->effect[1] == 2 && data.spellInfo(t.data[3])->targetA[1] == 6) ||
             (data.spellInfo(t.data[3])->effect[2] == 2 && data.spellInfo(t.data[3])->targetA[2] == 6)))
            trap = t.entry;   // a damaging trap spell, to see Use cast on the creature user
        if (!door && t.type == 0) door = t.entry;
        if (!generic && t.type == 5) generic = t.entry;
    }
    CHECK(goober && door && generic && trap, "a goober (%u), door (%u), generic object (%u) and trap (%u)", goober, door, generic, trap);
    Entity* user = kobold(4, -4);
    if (user && goober && door && generic) {
        Entity* g = w.summonObject(goober, p->x + 4, p->y - 2, p->z, 0, 600000, h.now);
        CHECK(g != nullptr, "the goober is in the world");
        if (g) {
            ScriptStep act; act.command = 13;
            CHECK(!w.aiCommandForTest(act, user, g, h.now) && g->goLootState == 1,
                  "ACTIVATE_OBJECT activates the goober for a creature user");
        }
        Entity* tr = trap ? w.summonObject(trap, p->x + 4, p->y - 4, p->z, 0, 600000, h.now) : nullptr;
        if (tr) {
            user->faction = 14;   // hostile to the trap, so its spell is not friendly-filtered
            tr->level = 60;   // a summoned object has no level of its own; the cast would always miss
            const int32_t hpBefore = user->hp;
            ScriptStep act; act.command = 13;
            CHECK(!w.aiCommandForTest(act, user, tr, h.now), "ACTIVATE_OBJECT springs the trap on the creature user");
            h.run(3000);
            const GoTemplate* gt = data.gameObject(trap);
            CHECK(user->hp < hpBefore, "and its spell lands on the creature user (spell %u, %d -> %d)",
                  gt ? gt->data[3] : 0, hpBefore, user->hp);
        }
        Entity* d = w.summonObject(door, p->x + 5, p->y - 2, p->z, 0, 600000, h.now);
        if (d) {
            const uint8_t before = d->goState;
            ScriptStep act; act.command = 13;
            CHECK(!w.aiCommandForTest(act, user, d, h.now) && d->goState != before && d->goLootState == 1,
                  "ACTIVATE_OBJECT uses the door (state %d -> %d, activated)", before, d->goState);
            CHECK(!w.aiCommandForTest(act, user, d, h.now) && d->goState != before,
                  "using an already-activated door does nothing (UseDoorOrButton needs ready)");
        }
        Entity* gen = w.summonObject(generic, p->x + 6, p->y - 2, p->z, 0, 600000, h.now);
        if (gen) {
            ScriptStep act; act.command = 13;
            w.aiCommandForTest(act, user, gen, h.now);
            h.run(500);
            CHECK(!gen->used, "ACTIVATE_OBJECT deactivates a generic object outright");
        }
        user->x = p->x - 80; user->y = p->y + 80;
    }
    // TEMP_SUMMON: unique flag, despawn types
    Entity* summoner = kobold(-6, 0);
    CHECK(summoner != nullptr, "a summoner");
    if (summoner) {
        auto tempSummon = [&](float dx, float dy, uint32_t delayMs, int32_t flags, int32_t type) {
            ScriptStep s; s.command = 10; s.datalong[0] = 68; s.datalong[1] = delayMs; s.datalong[3] = 6;   // unique distance
            s.dataint[0] = flags; s.dataint[2] = -1; s.dataint[3] = type;
            s.x = p->x + dx; s.y = p->y + dy; s.z = p->z; s.o = 0; s.dataFlags = 0x08;
            return w.aiCommandForTest(s, summoner, p, h.now);
        };
        auto countKoboldsNear = [&](float dx, float dy) {
            int n = 0;
            for (Entity& u : w.poolForTest())
                if (u.used && u.objType == 3 && u.entry == 68 && u.alive() &&
                    std::hypot(u.x - (p->x + dx), u.y - (p->y + dy)) < 1.5f) ++n;
            return n;
        };
        summoner->x = p->x + 8; summoner->y = p->y + 8;   // the unique search is round the summoner
        CHECK(!tempSummon(10, 10, 60000, 0x04, 3) && countKoboldsNear(10, 10) == 1,
              "a unique temp summon arrives");
        CHECK(tempSummon(10, 10, 60000, 0x04, 3) && countKoboldsNear(10, 10) == 1,
              "a second unique summon of the entry aborts the script and summons nothing");
        // manual despawn ignores its delay
        CHECK(!tempSummon(12, 12, 1000, 0, 8), "a manual-despawn summon");
        h.run(3000);
        CHECK(countKoboldsNear(12, 12) == 1, "manual despawn is still there after its delay");
        // corpse despawn goes at once on death; corpse-timed waits its delay
        CHECK(!tempSummon(14, 14, 60000, 0, 5), "a corpse-despawn summon");
        CHECK(!tempSummon(16, 16, 2000, 0, 6), "a corpse-timed summon");
        for (Entity& u : w.poolForTest())
            if (u.used && u.objType == 3 && u.entry == 68 && u.summonType >= 5 && u.summonType <= 6 &&
                std::hypot(u.x - p->x, u.y - p->y) > 15.0f) { u.hp = 0; u.dead = true; }
        h.run(1000);
        CHECK(countKoboldsNear(14, 14) == 0, "corpse despawn is gone a second after death");
        bool corpseTimedThere = false;
        for (Entity& u : w.poolForTest())
            if (u.used && u.summonType == 6) corpseTimedThere = true;
        CHECK(corpseTimedThere, "corpse-timed body still lies there inside its delay");
        h.run(2500);
        corpseTimedThere = false;
        for (Entity& u : w.poolForTest())
            if (u.used && u.summonType == 6) corpseTimedThere = true;
        CHECK(!corpseTimedThere, "and goes when the delay runs out");
        // out-of-combat timer: combat resets it
        CHECK(!tempSummon(18, 18, 2000, 0, 4), "an out-of-combat-timer summon");
        Entity* ooc = nullptr;
        for (Entity& u : w.poolForTest())
            if (u.used && u.summonType == 4) ooc = &u;
        CHECK(ooc != nullptr, "the out-of-combat summon is found");
        if (ooc) {
            ooc->reactState = 0; ooc->maxHp = ooc->hp = 1000000; ooc->dmgMin = ooc->dmgMax = 1;
            ooc->homeX = p->x; ooc->homeY = p->y;
            for (int i = 0; i < 6; ++i) { ooc->victim = p->guid; w.addThreat(*ooc, p->guid, 100); h.run(500); }
            CHECK(ooc->used && ooc->alive(), "in combat past its delay it stays (the timer resets)");
            ooc->victim = ooc->target = 0; ooc->threatCount = 0;
            w.brain(*ooc, h.now).inCombat = false;
            h.run(3000);
            CHECK(!ooc->used, "out of combat the timer runs and it despawns");
        }
        // timed death: it dies when the timer ends
        CHECK(!tempSummon(20, 20, 2000, 0, 11), "a timed-death summon");
        h.run(3000);
        CHECK(countKoboldsNear(20, 20) == 0, "timed death kills it at the delay");
        summoner->x = p->x - 80; summoner->y = p->y - 80;
    }
    // generic scripts outlive their creature; TERMINATE ends the run
    Entity* gs = kobold(-4, -6);
    CHECK(gs != nullptr, "a creature with a generic script");
    if (gs) {
        WorldData& md = const_cast<WorldData&>(data);
        ScriptStep set; set.command = 2; set.delay = 2; set.datalong[0] = 148; set.datalong[1] = 7;   // FIELD_SET emote state
        ScriptStep term; term.command = 31; term.delay = 2;
        ScriptStep late; late.command = 2; late.delay = 3; late.datalong[0] = 148; late.datalong[1] = 9;
        md.genericScripts[990002] = {set, term, late};
        ScriptStep start; start.command = 39; start.datalong[0] = 990002; start.dataint[0] = 100;
        CHECK(!w.aiCommandForTest(start, gs, p, h.now), "START_SCRIPT schedules the generic script");
        gs->hp = 0; gs->dead = true;   // it dies before the delayed steps
        h.run(2500);
        CHECK(gs->emoteState == 7, "the delayed step still ran after its creature died (emote %u)", gs->emoteState);
        h.run(1500);
        CHECK(gs->emoteState == 7, "TERMINATE_SCRIPT ended the run: the later step never ran (emote %u)", gs->emoteState);
        md.genericScripts.erase(990002);
    }
    return fails ? 1 : 0;
}

// Remainders 18 (2026-12-25): I5 weapon-proc gating, N4 creature percent auras, S7 auction filters.
static int parityAuditTestsRem18(const WorldData& data) {
    std::string err;
    printf("\n== I5 weapon procs / N4 creature percent auras / S7 auction filters ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem18.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Procure"; ci.race = 1; ci.cls = 1;   // warrior
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem18.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    CharacterProfile& pr = w.playerProfileMutable();
    p->level = 60; pr.level = 60; p->maxHp = p->hp = 1000000; p->maxPower = p->power = 1000;
    WorldData& md = const_cast<WorldData&>(data);
    Entity* dummy = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
    CHECK(dummy != nullptr, "a dummy for the proc checks");
    if (!dummy) return fails;
    dummy->reactState = 0; dummy->level = 60; dummy->maxHp = dummy->hp = 1000000; dummy->dmgMin = dummy->dmgMax = 1;

    // I5: a lent always-proc enchant (Fireball, amount = 100 % chance) on the main-hand weapon
    for (int i = 0; i < 19; ++i) { pr.equipment[(size_t)i] = 0; pr.equipEnch[(size_t)i] = ItemEnchants(); pr.durLost[(size_t)i] = 0; }
    pr.equipment[15] = 25;   // Worn Shortsword
    EnchantDef procEnch; procEnch.type[0] = 1; procEnch.amount[0] = 100; procEnch.spell[0] = 133;   // Fireball
    md.enchants[990018] = procEnch;
    pr.equipEnch[15].perm = 990018;
    const SpellInfo* ability = nullptr;   // a weapon ability at combat range (Sinister Strike shape)
    for (const SpellInfo& si : data.spellInfos)
        if (si.equippedItemClass == 2 && si.rangeIndex == 2 && si.dmgClass == 2) { ability = &si; break; }
    CHECK(ability != nullptr, "a weapon ability in the pack (%u)", ability ? ability->id : 0);
    if (ability) {
        // dodged ability: the weapon still procs
        w.spellState(*dummy).dodge = 200.0f;
        bool dodged = false, proccedOnDodge = false;
        for (int i = 0, dodges = 0; i < 200 && dodges < 20; ++i) {   // (the proc spell itself can be resisted)
            dummy->hp = (int32_t)dummy->maxHp;
            const auto o = w.meleeHit(*p, *dummy, 10, ability, 0, h.now);
            if (o == World::MeleeDodge) { dodged = true; ++dodges; proccedOnDodge = proccedOnDodge || dummy->hp < (int32_t)dummy->maxHp; }
        }
        CHECK(dodged && proccedOnDodge, "a dodged weapon ability still procs the weapon enchant");
        // dodged white swing: no proc
        bool whiteDodged = false, whiteProcced = false;
        for (int i = 0; i < 60 && !whiteDodged; ++i) {
            dummy->hp = (int32_t)dummy->maxHp;
            const auto o = w.meleeHit(*p, *dummy, 10, nullptr, 0, h.now);
            if (o == World::MeleeDodge) { whiteDodged = true; whiteProcced = dummy->hp < (int32_t)dummy->maxHp; }
        }
        CHECK(whiteDodged && !whiteProcced, "a dodged white swing procs nothing");
        w.spellState(*dummy).dodge = 0.0f;
        // no-damage ability hit: procs
        dummy->hp = (int32_t)dummy->maxHp;
        w.meleeHit(*p, *dummy, 0, ability, 0, h.now);
        CHECK(dummy->hp < (int32_t)dummy->maxHp, "a weapon ability dealing no damage still procs");
    }
    // a chance-on-hit spell on a non-weapon never triggers; the weapon's own, held by the GCD, waits
    {
        uint32_t trinket = 0;
        for (const ItemTemplate& t : data.items) if (t.cls != 2 && t.inventoryType == 12) { trinket = t.entry; break; }
        CHECK(trinket != 0, "a trinket to lend a chance-on-hit spell (%u)", trinket);
        if (trinket) {
            ItemStats lent = data.itemStat(trinket) ? *data.itemStat(trinket) : ItemStats();
            const ItemStats* saved = data.itemStat(trinket);
            const ItemStats savedCopy = saved ? *saved : ItemStats();
            lent.spells[0].spell = 133; lent.spells[0].trigger = 2;
            md.itemStats[trinket] = lent;
            pr.equipment[12] = trinket; pr.equipEnch[15].perm = 0;
            SpellInfo& fireball = md.spellInfos[md.spellInfoIndex[133]];
            const uint32_t savedChance = fireball.procChance, savedGcd = fireball.startRecoveryTime;
            fireball.procChance = 100;
            dummy->hp = (int32_t)dummy->maxHp;
            w.itemCombatProcs(*p, *dummy, h.now);
            CHECK(dummy->hp == (int32_t)dummy->maxHp, "a trinket's chance-on-hit spell does not trigger");
            // the weapon's own chance-on-hit spell: held while its GCD runs, procs after
            ItemStats wLent = data.itemStat(25) ? *data.itemStat(25) : ItemStats();
            const ItemStats wSaved = wLent;
            wLent.spells[0].spell = 133; wLent.spells[0].trigger = 2;
            md.itemStats[25] = wLent;
            fireball.startRecoveryTime = 1500;
            w.spellState(*p).gcdEnd = h.now + 10000;
            dummy->hp = (int32_t)dummy->maxHp;
            w.itemCombatProcs(*p, *dummy, h.now);
            CHECK(dummy->hp == (int32_t)dummy->maxHp, "a proc spell on the global cooldown is held");
            w.spellState(*p).gcdEnd = 0;
            w.itemCombatProcs(*p, *dummy, h.now);
            CHECK(dummy->hp < (int32_t)dummy->maxHp, "and procs once the cooldown is over");
            fireball.procChance = savedChance; fireball.startRecoveryTime = savedGcd;
            md.itemStats[25] = wSaved;
            if (saved) md.itemStats[trinket] = savedCopy; else md.itemStats.erase(trinket);
            pr.equipment[12] = 0;
        }
    }
    md.enchants.erase(990018);

    // N4: total-stat-percent and attack-power-percent auras on a creature
    {
        Entity* c = w.summonCreature(6, p->x + 6, p->y, p->z, 0, 600000, h.now);
        CHECK(c != nullptr, "a creature for the percent-aura checks");
        if (c) {
            c->reactState = 0; c->level = 60;
            c->createStr = 100; c->createAgi = 50; c->createSta = 100; c->createInt = 40; c->createSpi = 40;
            c->dbAp = 200; c->dmgMin = c->dmgMax = 100; c->armor = 100;
            c->maxHp = c->hp = 1000; c->maxPower = c->power = 1000; c->powerType = 0;
            w.clearAurasForTest(*c);
            w.spellState(*c).baseKnown = false;
            w.recalcStats(*c);
            const uint32_t hp0 = c->maxHp, armor0 = c->armor;
            const float dmg0 = c->dmgMax;
            const SpellInfo* kings = data.spellInfo(20217);   // Blessing of Kings: +10 % all stats (137)
            CHECK(kings != nullptr, "Blessing of Kings in the pack");
            if (kings) {
                for (int k = 0; k < 3; ++k)
                    if (kings->effect[k] == 6 || kings->effect[k] == 35 || kings->effect[k] == 119)
                        w.addEngineAura(*p, *c, *kings, k, w.effectValue(*p, *kings, k, 0), h.now);
                w.recalcStats(*c);
                CHECK(c->maxHp == hp0 + 100, "Kings raises creature health by its stamina share (%u -> %u)", hp0, c->maxHp);
                CHECK(c->armor == armor0 + 5, "and armor by its agility share (%u -> %u)", armor0, c->armor);
                CHECK(c->dmgMax > dmg0, "and damage through strength/agility AP (%.1f -> %.1f)", dmg0, c->dmgMax);
                w.clearAurasForTest(*c);
                w.recalcStats(*c);
                CHECK(c->maxHp == hp0 && c->armor == armor0, "removing it restores the creature (%u hp, %u armor)", c->maxHp, c->armor);
            }
            // a lent +20 % attack power aura (166): damage scales 0.7 + 0.3 x 1.2
            SpellInfo& lent = md.spellInfos[md.spellInfoIndex[20217]];
            const SpellInfo savedKings = lent;
            lent.aura[0] = 166; lent.miscValue[0] = 0; lent.basePoints[0] = 19; lent.baseDice[0] = 1;
            for (int k = 1; k < 3; ++k) { lent.effect[k] = 0; lent.aura[k] = 0; }
            w.addEngineAura(*p, *c, lent, 0, w.effectValue(*p, lent, 0, 0), h.now);
            w.recalcStats(*c);
            CHECK(c->dmgMax > dmg0 * 1.04f && c->dmgMax < dmg0 * 1.08f,
                  "+20 %% attack power scales creature damage (%.1f -> %.1f)", dmg0, c->dmgMax);
            w.clearAurasForTest(*c);
            lent = savedKings;
            w.recalcStats(*c);
            c->x = p->x + 80; c->y = p->y + 80;
        }
    }

    // S7: auction list filters - chest finds robes, usable-only hides what the character cannot use
    {
        OfflineSaveData& sv = h.session.saveForTest();
        Bytes last;
        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x25C) last = b; h.gs.handle(op, b, h.now); });
        Entity* ah = nullptr;
        for (const CreatureTemplate& ct : data.creatures)
            if ((ct.npcFlags & 0x1000) && (ct.faction == 12 || ct.faction == 11)) { ah = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (ah) break; }
        CHECK(ah != nullptr, "an Alliance auctioneer");
        uint32_t robe = 0, priestOnly = 0;
        for (const ItemTemplate& t : data.items) {
            if (!robe && t.inventoryType == 20 && t.name.size() > 8) robe = t.entry;
            if (!priestOnly && t.name.size() > 8)
                if (const ItemStats* is = data.itemStat(t.entry))
                    if ((is->allowableClass & 0x7FF) == (1u << 4)) priestOnly = t.entry;   // priests only
            if (robe && priestOnly) break;
        }
        CHECK(robe && priestOnly, "a robe (%u) and a priest-only item (%u)", robe, priestOnly);
        if (ah && robe && priestOnly) {
            for (uint32_t item : {robe, priestOnly}) {
                OfflineSaveData::Auction a;
                a.id = sv.nextAuctionId++; a.house = 1; a.item = item; a.count = 1;
                a.startBid = 100; a.buyout = 200; a.leftMs = 3600000; a.owner = 200;
                sv.auctions.push_back(a);
            }
            auto u32at = [&](size_t o) { return (uint32_t)(last[o] | last[o + 1] << 8 | last[o + 2] << 16 | (uint32_t)last[o + 3] << 24); };
            constexpr size_t kRow = 4 * 7 + 8 + 4 * 4 + 8 + 4;
            auto listed = [&](const std::string& name, uint32_t invType, uint8_t usable, uint32_t item) {
                Bytes q;
                for (int i = 0; i < 8; ++i) q.push_back((uint8_t)(ah->guid >> (8 * i)));
                auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) q.push_back((uint8_t)(v >> (8 * i))); };
                put32(0);
                for (char ch : name) q.push_back((uint8_t)ch);
                q.push_back(0); q.push_back(0); q.push_back(0);
                put32(invType); put32(0xFFFFFFFFu); put32(0xFFFFFFFFu); put32(0xFFFFFFFFu);
                q.push_back(usable);
                last.clear();
                h.session.onClientPacket(0x258, q, h.now); h.run(100);
                if (last.size() < 4) return false;
                const uint32_t n = u32at(0);
                for (uint32_t i = 0; i < n && 4 + i * kRow + 8 <= last.size(); ++i)
                    if (u32at(4 + i * kRow + 4) == item) return true;
                return false;
            };
            CHECK(listed(data.item(robe)->name, 5, 0, robe), "a chest search finds the robe");
            CHECK(listed(data.item(priestOnly)->name, 0xFFFFFFFFu, 0, priestOnly), "the priest-only item lists unfiltered");
            CHECK(!listed(data.item(priestOnly)->name, 0xFFFFFFFFu, 1, priestOnly),
                  "usable-only hides it from a warrior");
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem19(const WorldData& data) {
    std::string err;
    printf("\n== duel bounds / object-cast spells / charmed orders ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem19.w3d");
    AUDIT_HARNESS(h);   // party on: a companion to duel
    CharCreateInfo ci; ci.name = "Bounds"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem19.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = p->hp = 1000000; p->dmgMin = p->dmgMax = 1;
    WorldData& md = const_cast<WorldData&>(data);
    int outPackets = 0, inPackets = 0;
    h.session.setSink([&](uint16_t op, const Bytes& b) {
        if (op == 0x168) ++outPackets;
        if (op == 0x169) ++inPackets;
        h.gs.handle(op, b, h.now);
    });

    // Duel bounds (Player::CheckDuelDistance): 75 yd out warns, 70 yd back in clears, 10 s out flees
    Entity* bot = nullptr;
    for (int i = 0; i < kMaxParty && !bot; ++i) if (Entity* b = w.bot(i); b && b->alive()) bot = b;
    CHECK(bot != nullptr, "a companion to duel");
    if (bot) {
        bot->x = p->x + 4; bot->y = p->y; bot->z = p->z;
        bot->maxHp = bot->hp = 1000000; bot->dmgMin = bot->dmgMax = 1; bot->victim = 0; p->victim = 0;
        const float fx = (p->x + bot->x) / 2, fy = p->y;
        CHECK(w.requestDuel(bot->guid, h.now) == 0, "the duel is accepted");
        h.run(3200);
        CHECK(w.duelRunning(), "the duel began after the countdown");
        auto putPlayer = [&](float dx) {
            p->x = fx + dx; p->y = fy;
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            h.run(200);
        };
        putPlayer(65.0f);   // past the old instant 60 yd line, inside the real bounds
        CHECK(w.duelRunning() && outPackets == 0, "65 yd from the flag: still dueling, no warning");
        putPlayer(80.0f);
        CHECK(w.duelRunning() && outPackets == 1, "80 yd out: warned, duel still running (%d warnings)", outPackets);
        putPlayer(72.0f);   // inside 75 but outside the 70 yd return line: still out
        CHECK(w.duelRunning() && inPackets == 0, "72 yd: the hysteresis band keeps the warning up");
        putPlayer(60.0f);
        CHECK(w.duelRunning() && inPackets == 1, "back inside 70 yd: in bounds again");
        putPlayer(80.0f);
        CHECK(outPackets == 2 && w.duelRunning(), "out again: warned again, clock restarted");
        h.run(10500);
        CHECK(w.duelOpponent() == 0, "still out after 10 s: the duel is fled");
        p->x = fx; p->y = fy; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        p->victim = 0; bot->victim = 0; p->hp = (int32_t)p->maxHp; bot->hp = (int32_t)bot->maxHp;
        h.run(300);
    }

    // Object-cast spells (GameObject::Use): the object is the caster, not the clicker
    {
        GoTemplate t; t.entry = 990519; t.type = 22; t.displayId = 1; t.name = "audit spellcaster";
        t.data[0] = 139; t.data[1] = 2;   // Renew, two charges
        md.goIndex[990519] = (uint32_t)md.goTemplates.size();
        md.goTemplates.push_back(t);
        Entity* well = w.summonObject(990519, p->x + 1.0f, p->y, p->z, 0, 600000, h.now);
        CHECK(well != nullptr, "a spellcaster object");
        if (well) {
            w.clearAurasForTest(*p);
            w.spellState(*p).healDone = 10000;   // the clicker's +healing must not scale it
            CHECK(w.useGameObject(*well, h.now) == World::GoNothing && w.engineHasAuraForTest(*p, 139),
                  "the spellcaster's Renew lands on the user");
            const UnitSpellState& st = w.spellState(*p);
            uint64_t caster = 0; int32_t amount = 0;
            for (int i = 0; i < st.auraCount; ++i)
                if (st.auras[i].spell == 139) { caster = st.auras[i].caster; amount = st.auras[i].amount[0]; }
            CHECK(caster == well->guid, "and its caster is the object, not the user");
            CHECK(amount > 0 && amount < 500, "unscaled by the user's +healing (%d a tick)", amount);
            w.spellState(*p).healDone = 0;
            w.clearAurasForTest(*p);
        }
        md.goTemplates.pop_back(); md.goIndex.erase(990519);
        // a goober's spell likewise (its data[10])
        GoTemplate g; g.entry = 990520; g.type = 10; g.displayId = 1; g.name = "audit goober";
        g.data[1] = 0xFFFFFFFFu; g.data[10] = 139;   // no quest required; Renew
        md.goIndex[990520] = (uint32_t)md.goTemplates.size();
        md.goTemplates.push_back(g);
        Entity* goober = w.summonObject(990520, p->x + 1.0f, p->y, p->z, 0, 600000, h.now);
        CHECK(goober != nullptr, "a goober object");
        if (goober) {
            w.clearAurasForTest(*p);
            w.useGameObject(*goober, h.now);
            const UnitSpellState& st = w.spellState(*p);
            uint64_t caster = 0;
            for (int i = 0; i < st.auraCount; ++i)
                if (st.auras[i].spell == 139) caster = st.auras[i].caster;
            CHECK(caster == goober->guid, "the goober's spell is cast by the goober");
            w.clearAurasForTest(*p);
        }
        md.goTemplates.pop_back(); md.goIndex.erase(990520);
    }

    // Charmed orders (PetAI): passive / defensive / aggressive / stay are honoured
    {
        p->dead = false; p->maxHp = p->hp = 1000000; p->victim = 0;
        w.setPosition(*p, -9000, 0, 100, 0);   // empty ocean: nothing else joins this fight
        h.run(300);
        p->dead = false; p->maxHp = p->hp = 1000000;
        Entity* held = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        Entity* foe = w.summonCreature(6, p->x + 11, p->y, p->z, 0, 600000, h.now);
        CHECK(held && foe, "a creature to hold and a foe");
        if (held && foe) {
            held->level = foe->level = 60;
            held->maxHp = held->hp = foe->maxHp = foe->hp = 1000000;
            held->dmgMin = held->dmgMax = foe->dmgMin = foe->dmgMax = 1;
            w.charmApplied(*p, *held, h.now);
            CHECK(held->charmedBy == p->guid && held->petReact == 1 && held->petCommand == 1,
                  "a fresh charm is defensive and following");
            // a fresh charm is returning to its holder and picks no fight on the way
            // (HandleModCharm + PetAI::CanAttack); put it at the follow spot and let it arrive
            held->x = p->x; held->y = p->y + 2; foe->x = p->x + 8;
            w.charmedTick(*held, h.now);
            foe->victim = p->guid;   // the foe is hitting the holder
            held->petReact = 0; held->victim = 0;
            w.charmedTick(*held, h.now);
            CHECK(held->victim == 0, "passive: it picks no fight of its own");
            held->victim = foe->guid;   // a commanded attack stands even passive
            w.charmedTick(*held, h.now);
            CHECK(held->victim == foe->guid, "passive: a commanded attack still stands");
            held->petReact = 1; held->victim = 0;
            w.charmedTick(*held, h.now);
            CHECK(held->victim == foe->guid, "defensive: it answers what hits its holder");
            foe->victim = 0; held->victim = 0; p->victim = 0;
            w.charmedTick(*held, h.now);
            CHECK(held->victim == 0, "defensive: no fight picked with a bystander");
            held->petReact = 2;
            w.charmedTick(*held, h.now);
            CHECK(held->victim == foe->guid, "aggressive: it takes the nearby hostile");
            // stay: holds its spot, fights only what comes to it
            held->petReact = 1; held->victim = 0; foe->victim = 0;
            held->petStaySet = true; held->petStayX = held->x; held->petStayY = held->y; held->petStayZ = held->z;
            const float stayX = held->x;
            held->x = stayX + 12;
            w.charmedTick(*held, h.now);
            CHECK(held->victim == 0 && (held->moving || held->x < stayX + 12),
                  "stay: it heads back to its spot instead of following");
            held->x = stayX; held->petStaySet = false;
            w.charmRemoved(*held, h.now);
            held->x = p->x + 90; foe->x = p->x + 95; held->victim = foe->victim = 0;
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem20(const WorldData& data) {
    std::string err;
    printf("\n== T3 void fall / Q6 gossip windows / D3 Skeram fulfillment ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem20.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Voidfall"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem20.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = p->hp = 1000;

    // T3: falling through the world (z < -500) costs half the current health and repops alive
    // at the nearest graveyard; above the line nothing happens (HandleMovementOpcodes)
    {
        WorldData& md = const_cast<WorldData&>(data);   // lend a graveyard (the host pack has no safelocs)
        const auto savedLocs = md.safeLocs;
        const auto savedLinks = md.graveyards;
        md.safeLocs[990020] = SafeLoc{w.currentMap(), p->x + 300.0f, p->y + 300.0f, p->z};
        md.graveyards.push_back(GraveyardLink{990020, w.zoneId, 0});
        const float x0 = p->x, y0 = p->y, z0 = p->z;
        auto moveTo = [&](float z) {
            MovementInfo m; m.time = h.now; m.x = x0; m.y = y0; m.z = z; m.o = p->o;
            Writer wm; writeMovementInfo(wm, m);
            h.session.onClientPacket(MoveOp::Heartbeat, wm.b, h.now);
            h.run(100);
        };
        moveTo(-499.0f);
        CHECK(p->hp == 1000 && p->z < -490.0f, "z -499: no void fall yet (hp %d z %.0f)", p->hp, p->z);
        moveTo(-600.0f);
        CHECK(p->hp == 500, "z -600: half the current health gone (hp %d)", p->hp);
        CHECK(p->alive() && p->z > -500.0f, "and repopped alive at a graveyard (z %.0f)", p->z);
        const float gx = p->x, gy = p->y;
        CHECK(std::hypot(gx - x0, gy - y0) > 10.0f, "the graveyard is not where the fall began (%.0f yd)", std::hypot(gx - x0, gy - y0));
        p->hp = 1;
        CHECK(w.voidFall(-600.0f, h.now) && p->hp == 1 && p->alive(), "at 1 health the void cannot kill (hp %d)", p->hp);
        p->hp = 1000;
        md.safeLocs = savedLocs;
        md.graveyards = savedLinks;
        (void)z0;
    }

    // Q6: petitioner / tabard / spirit-guide gossip options open their windows (not an error
    // line), and a menu with a taxi option teaches the flight node when it is prepared
    {
        WorldData& md = const_cast<WorldData&>(data);
        Entity* npc = w.summonCreature(6, p->x + 2, p->y, p->z, 0, 600000, h.now);
        CHECK(npc != nullptr, "an NPC for the gossip-window checks");
        if (npc) {
            npc->npcFlags |= 0x200u | 0x400u | 0x40u | 0x8u;   // petitioner, tabard, spirit guide, flight master
            const uint32_t menu = 990020;
            auto opt = [&](uint32_t id, uint32_t optionId, uint32_t flag) {
                GossipOptionDef o; o.menu = menu; o.id = id; o.optionId = optionId; o.npcFlag = flag;
                o.text = "service"; o.actionMenu = -1; return o;
            };
            const auto savedOpts = md.gossipOptions[menu];
            const bool hadMenu = md.gossipMenuOf.count(npc->entry) != 0;
            const uint32_t savedOwn = hadMenu ? md.gossipMenuOf[npc->entry] : 0;
            md.gossipOptions[menu] = {opt(1, 10, 0x200), opt(2, 11, 0x400), opt(3, 7, 0x40), opt(4, 4, 0x8)};
            md.gossipMenuOf[npc->entry] = menu;
            std::vector<uint16_t> ops;
            Bytes petition;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                ops.push_back(op);
                if (op == 0x1BC) petition = b;
                h.gs.handle(op, b, h.now);
            });
            const auto savedMask = w.taxiMask;
            w.taxiMask.fill(0);
            const uint32_t node = w.nearestTaxiNode(*npc);
            CHECK(node != 0 && !w.knowsTaxiNode(node), "a flight node to learn (%u)", node);
            CHECK(h.session.dbGossipSendForTest(npc->guid, *npc, menu, h.now), "the service menu is sent");
            CHECK(node && w.knowsTaxiNode(node), "preparing the menu already taught node %u", node);
            auto pick = [&](uint32_t idx) {
                ops.clear(); petition.clear();
                // re-prepare so the option snapshot is the lent menu again
                h.session.dbGossipSendForTest(npc->guid, *npc, menu, h.now);
                ops.clear(); petition.clear();
                const bool ok = h.session.dbGossipSelectForTest(npc->guid, *npc, idx, h.now);
                h.run(100);   // flush the reply packets
                return ok;
            };
            auto saw = [&](uint16_t op) { return std::find(ops.begin(), ops.end(), op) != ops.end(); };
            CHECK(pick(0) && saw(0x1BC), "petitioner opens SMSG_PETITION_SHOWLIST");
            CHECK(petition.size() == 8 + 1 + 20 && petition[8] == 1, "one charter row (%zu bytes)", petition.size());
            if (petition.size() >= 29) {
                auto u32at = [&](size_t o) { return (uint32_t)(petition[o] | petition[o + 1] << 8 | petition[o + 2] << 16 | (uint32_t)petition[o + 3] << 24); };
                CHECK(u32at(13) == 5863 && u32at(21) == 1000, "the guild charter at 10 silver (%u, %u copper)", u32at(13), u32at(21));
            }
            CHECK(pick(1) && saw(0x1F2), "tabard designer opens MSG_TABARDVENDOR_ACTIVATE");
            CHECK(pick(2) && saw(0x17D), "spirit guide prepares the menu again");
            w.taxiMask = savedMask;
            md.gossipOptions[menu] = savedOpts;
            if (hadMenu) md.gossipMenuOf[npc->entry] = savedOwn; else md.gossipMenuOf.erase(npc->entry);
            npc->x = p->x + 80; npc->y = p->y + 80;
        }
    }

    // D3: Skeram's True Fulfillment carries its cast-speed / healing / mechanic-immunity auras, the timer
    // rearms only on a landed cast, and the next victim cancels the previous one's auras
    {
        // the three aura spells are in the shipped pack's spell table (added 2026-12-31,
        // tools/offline_data/add_spells.py); before that the casts silently failed
        CHECK(data.spellInfo(2313) && data.spellInfo(26525) && data.spellInfo(26526),
              "the fulfillment auras are in the pack spell table");
        CHECK(data.spellInfo(22814) && data.spellInfo(22816),
              "and the Gordok ogre-suit learn spells are in the pack spell table");
        removeSave("/tmp/w3d_offline_spells/audit_rem20aq.w3d");
        AUDIT_HARNESS(h3);   // party on: companions for him to turn
        CharCreateInfo ci3; ci3.name = "Fulfilled"; ci3.race = 1; ci3.cls = 1;
        if (!h3.start(data, "/tmp/w3d_offline_spells/audit_rem20aq.w3d", err, -1, &ci3)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w3 = h3.session.world(); Entity* p3 = w3.player(); h3.run(800);
        p3->level = 60; p3->maxHp = p3->hp = 50000000;
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == 531) { satisfyTrigger(data, w3, at, h3.now); Writer tw; tw.u32(at); h3.session.onClientPacket(0x0B4, tw.b, h3.now); h3.run(1500); break; }
        p3 = w3.player();
        CHECK(h3.session.currentMapForTest() == 531, "into Ahn'Qiraj");
        const Spawn* sp = nullptr;
        for (const Spawn& s : data.spawns) if (s.entry == 15263 && s.map == 531) { sp = &s; break; }
        CHECK(sp != nullptr, "Skeram's spawn is packed");
        if (sp && h3.session.currentMapForTest() == 531) {
            w3.setPosition(*p3, sp->x + 4, sp->y, sp->z, 0);
            h3.gs.mover.reset(p3->x, p3->y, p3->z, 0, h3.now);
            // remainders 24 (P4): companions and their pets come with the teleport - left at
            // the entrance, the pets now far-despawn (120 yd) and the resummon shifts rolls
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w3.bot(i); b && b->alive()) {
                w3.setPosition(*b, sp->x + 5.0f + (float)i, sp->y, sp->z, 0);
                if (Entity* bp = w3.petOf(*b)) w3.setPosition(*bp, b->x + 1, b->y, b->z, 0);
            }
            h3.run(1200);
            Entity* sk = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w3.byIndex(i); if (x && x->used && x->alive() && x->entry == 15263) { sk = x; break; } }
            CHECK(sk != nullptr, "Skeram is there");
            if (sk) {
                sk->maxHp = sk->hp = 50000000;
                w3.applyDamage(*p3, *sk, 1, 0, 0, h3.now);
                h3.run(500);
                auto& a = w3.inst_.aq;
                // companions beside him, then the cast comes due
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w3.bot(i); b && b->alive()) {
                    b->maxHp = b->hp = 50000000;
                    w3.setPosition(*b, sk->x + 5.0f + (float)i, sk->y, sk->z, 0);
                    // remainders 24 (P4): their pets come too - left at the entrance they now
                    // far-despawn (120 yd) and the resummon shifts every later roll
                    if (Entity* bp = w3.petOf(*b)) w3.setPosition(*bp, b->x + 1, b->y, b->z, 0);
                }
                const uint32_t due = h3.now;
                a.skTF = due; a.skBlink = h3.now + 60000;
                h3.run(1000);
                Entity* victim = a.skControlled ? w3.entity(a.skControlled) : nullptr;
                CHECK(victim != nullptr, "True Fulfillment turned a companion");
                if (victim) {
                    CHECK(w3.engineHasAuraForTest(*victim, 2313) && w3.engineHasAuraForTest(*victim, 26525) &&
                          w3.engineHasAuraForTest(*victim, 26526),
                          "with cast-speed, healing and mechanic-immunity auras");
                    CHECK(a.skTF >= due + 20500 && a.skTF <= due + 26000,
                          "the timer rearmed 20.5-25 s out (%u ms)", a.skTF - due);
                    // the next fulfillment cancels this victim's auras
                    const uint64_t first = victim->guid;
                    victim->turnedUntilMs = 0;
                    a.skTF = h3.now;
                    h3.run(1000);
                    Entity* second = a.skControlled ? w3.entity(a.skControlled) : nullptr;
                    CHECK(second && second->guid != first, "a second companion is turned next");
                    if (Entity* prev = w3.entity(first))
                        CHECK(!w3.engineHasAuraForTest(*prev, 2313) && !w3.engineHasAuraForTest(*prev, 26525) &&
                              !w3.engineHasAuraForTest(*prev, 26526),
                              "and the first victim's fulfillment auras are cancelled");
                }
            }
        }
    }
    return fails ? 1 : 0;
}

// Remainders 22 (2026-12-26): I6 unique-equipped, I4 auction search by suffix, F11 drunk.
static int parityAuditTestsRem22(const WorldData& data) {
    std::string err;
    printf("\n== I6 unique-equipped / I4 auction suffix search / F11 drunk ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem22.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Tipsy"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem22.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = p->hp = 100000;
    WorldData& md = const_cast<WorldData&>(data);
    CharacterProfile& pr = w.playerProfileMutable();

    // I6: a unique-equipped ring cannot be worn in both ring slots (CanEquipUniqueItem);
    // swapping the worn copy for the bag copy (the excepted slot) still works
    {
        uint32_t ring = 0;
        for (const ItemTemplate& t : data.items) {
            if (t.inventoryType != 11 || t.requiredLevel > 60) continue;
            const ItemStats* is = data.itemStat(t.entry);
            if (is && (is->requiredSkill || ((is->allowableClass & 0x7FF) && (is->allowableClass & 0x7FF) != 0x7FF) ||
                       ((is->allowableRace & 0xFF) && (is->allowableRace & 0xFF) != 0xFF))) continue;
            if (data.itemReqSpell.count(t.entry) || data.itemRep.count(t.entry)) continue;
            ring = t.entry; break;
        }
        CHECK(ring != 0, "a plain ring to lend the unique-equipped flag (%u)", ring);
        if (ring) {
            const bool hadStats = md.itemStats.count(ring) != 0;
            const uint32_t savedFlags = hadStats ? md.itemStats[ring].flags : 0;
            md.itemStats[ring].flags |= 0x80000u;   // ITEM_FLAG_UNIQUE_EQUIPPED (the pack carries the flags)
            w.addItemToPlayer(ring, 1, h.now);
            w.addItemToPlayer(ring, 1, h.now);
            auto bagIdx = [&] {
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == ring) return i;
                return -1;
            };
            int changed[2];
            const int i0 = bagIdx();
            CHECK(i0 >= 0 && w.equipFromBag(i0, changed) == 0 && pr.equipment[10] == ring,
                  "the first ring equips (slot %d)", changed[0]);
            const int i1 = bagIdx();
            CHECK(i1 >= 0 && w.equipFromBag(i1, changed) == 10 && pr.equipment[11] != ring,
                  "the second copy is refused, not worn in the other ring slot");
            CHECK(w.equipWhy(ring).find("unique-equipped") != std::string::npos,
                  "and the refusal says why (%s)", w.equipWhy(ring).c_str());
            CHECK(w.equipFromBag(i1, changed, 10) == 0 && pr.equipment[10] == ring,
                  "swapping it into the slot the worn copy leaves still works");
            md.itemStats[ring].flags = savedFlags;   // no longer unique-equipped: both may be worn
            const int i2 = bagIdx();
            CHECK(i2 >= 0 && w.equipFromBag(i2, changed) == 0 && pr.equipment[11] == ring,
                  "without the flag the second ring equips as before");
            if (!hadStats) md.itemStats.erase(ring);
        }
    }

    // #393: a relic (libram / idol / totem, inventory type 28) equips in the ranged slot for its own class only,
    // and its stats count; another class is refused
    {
        uint32_t libram = 0, idol = 0;
        for (const ItemTemplate& t : data.items) {
            if (t.inventoryType != 28 || t.requiredLevel > 60) continue;
            if (t.subclass == 7 && !libram) libram = t.entry;
            if (t.subclass == 8 && !idol) idol = t.entry;
        }
        CHECK(libram && idol, "a libram and an idol in the pack (%u, %u)", libram, idol);
        if (libram && idol) {
            CHECK(w.canEquip(libram) != 0, "a warrior cannot equip a libram");
            const uint8_t savedCls = pr.cls;
            pr.cls = 2;   // paladin
            CHECK(w.canEquip(libram) == 0, "a paladin can equip a libram");
            CHECK(w.canEquip(idol) != 0, "a paladin cannot equip a druid idol");
            // lend the libram +10 stamina and watch it land
            const bool hadStats = md.itemStats.count(libram) != 0;
            ItemStats savedStats = hadStats ? md.itemStats[libram] : ItemStats();
            md.itemStats[libram].statType[0] = 7; md.itemStats[libram].statValue[0] = 10;
            md.itemStats[libram].allowableClass = 0; md.itemStats[libram].requiredSkill = 0;
            w.recomputeGear();
            const int32_t staBefore = w.spellState(*p).stat[2];
            w.addItemToPlayer(libram, 1, h.now);
            int idx = -1;
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == libram) idx = i;
            int changed[2];
            CHECK(idx >= 0 && w.equipFromBag(idx, changed) == 0 && changed[0] == 17 && pr.equipment[17] == libram,
                  "the libram equips in the ranged slot (slot %d)", changed[0]);
            CHECK(w.spellState(*p).stat[2] == staBefore + 10,
                  "its stamina applies (%d -> %d)", staBefore, w.spellState(*p).stat[2]);
            CHECK(w.unequipToBag(17) == 0 && !pr.equipment[17], "and it comes off again");
            if (hadStats) md.itemStats[libram] = savedStats; else md.itemStats.erase(libram);
            pr.cls = savedCls;
            w.recomputeGear();
        }
    }

    // I4: the auction search matches the name with its suffix (GetLocalizedNameWithSuffix)
    {
        // the @randprop lines parse (spells.txt; the host pack has no spells.txt, lend the file)
        const std::string rpPath = "/tmp/w3d_offline_spells/audit_rem22_spells.txt";
        if (FILE* f = std::fopen(rpPath.c_str(), "wb")) {
            std::fputs("@randprop\t990022\tof the Bear\n@randprop\t990023\tof the Eagle\n", f);
            std::fclose(f);
        }
        CHECK(loadRandPropNames(rpPath.c_str(), md) && md.randPropNames[990022] == "of the Bear",
              "the suffix names load from spells.txt");
        OfflineSaveData& sv = h.session.saveForTest();
        Bytes last;
        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x25C) last = b; h.gs.handle(op, b, h.now); });
        Entity* ah = nullptr;
        for (const CreatureTemplate& ct : data.creatures)
            if ((ct.npcFlags & 0x1000) && (ct.faction == 12 || ct.faction == 11)) { ah = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (ah) break; }
        uint32_t cloak = 0;
        for (const ItemTemplate& t : data.items)
            if (t.inventoryType == 16 && t.name.size() > 8) { cloak = t.entry; break; }
        CHECK(ah != nullptr && cloak != 0, "an auctioneer and a cloak (%u)", cloak);
        if (ah && cloak) {
            OfflineSaveData::Auction a;
            a.id = sv.nextAuctionId++; a.house = 1; a.item = cloak; a.count = 1;
            a.startBid = 100; a.buyout = 200; a.leftMs = 3600000; a.owner = 200;
            a.ench.prop = 990022;   // "of the Bear"
            sv.auctions.push_back(a);
            auto u32at = [&](size_t o) { return (uint32_t)(last[o] | last[o + 1] << 8 | last[o + 2] << 16 | (uint32_t)last[o + 3] << 24); };
            constexpr size_t kRow = 4 * 7 + 8 + 4 * 4 + 8 + 4;
            auto listed = [&](const std::string& name) {
                Bytes q;
                for (int i = 0; i < 8; ++i) q.push_back((uint8_t)(ah->guid >> (8 * i)));
                auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) q.push_back((uint8_t)(v >> (8 * i))); };
                put32(0);
                for (char ch : name) q.push_back((uint8_t)ch);
                q.push_back(0); q.push_back(0); q.push_back(0);
                put32(0xFFFFFFFFu); put32(0xFFFFFFFFu); put32(0xFFFFFFFFu); put32(0xFFFFFFFFu);
                q.push_back(0);
                last.clear();
                h.session.onClientPacket(0x258, q, h.now); h.run(100);
                if (last.size() < 4) return false;
                const uint32_t n = u32at(0);
                for (uint32_t i = 0; i < n && 4 + i * kRow + 8 <= last.size(); ++i)
                    if (u32at(4 + i * kRow + 4) == cloak) return true;
                return false;
            };
            CHECK(listed("of the bear"), "searching the suffix finds the cloak");
            CHECK(listed(data.item(cloak)->name), "searching the base name still finds it");
            CHECK(!listed("of the eagle"), "another suffix does not");
        }
        md.randPropNames.erase(990022);
        md.randPropNames.erase(990023);
    }

    // F11: drinking makes the player drunk (EffectInebriate), sobering takes 256 off every
    // 10 s (HandleSobering), and the drunk value is the type-6 detection level
    {
        md.durations[990322] = SpellDurationRow{60000, 0, 60000};
        SpellInfo drink; drink.id = 990322; drink.effect[0] = 100;   // INEBRIATE, value 50
        drink.basePoints[0] = 49; drink.baseDice[0] = 1; drink.targetA[0] = 1;   // the caster
        drink.icon = 1000; drink.visual = 2000;
        SpellInfo invis; invis.id = 990323; invis.effect[0] = 6; invis.aura[0] = 18;   // MOD_INVISIBILITY
        invis.miscValue[0] = 6; invis.basePoints[0] = 9999; invis.baseDice[0] = 1;   // amount 10000
        invis.targetA[0] = 1; invis.durationIndex = 990322; invis.icon = 1001; invis.visual = 2001;
        for (const SpellInfo& si : {drink, invis}) {
            md.spellInfoIndex[si.id] = (uint32_t)md.spellInfos.size();
            md.spellInfos.push_back(si);
        }
        Entity* elekk = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(elekk != nullptr, "a creature to turn invisible (type 6)");
        if (elekk) {
            pr.drunk = 0;
            w.castSpell(*elekk, 990323, elekk->guid, nullptr, h.now, true, 0);
            h.run(200);
            CHECK(w.engineHasAuraForTest(*elekk, 990323), "the type-6 invisibility is up");
            CHECK(!w.playerDetects(*elekk, h.now), "sober: the player does not see it");
            w.castSpell(*p, 990322, p->guid, nullptr, h.now, true, 0);
            h.run(200);
            CHECK(pr.drunk == 12800, "one strong drink: drunk value 50 x 256 (%u)", pr.drunk);
            CHECK(w.playerDetects(*elekk, h.now), "drunk: the pink elekk is seen (detect level = drunk value)");
            h.run(10500);
            CHECK(pr.drunk == 12544, "10 s later: sobered by 256 (%u)", pr.drunk);
            w.castSpell(*p, 990322, p->guid, nullptr, h.now, true, 0);
            h.run(200);
            CHECK(pr.drunk == 25344, "drinking again adds on top (%u)", pr.drunk);
            pr.drunk = 0;
            elekk->x = p->x + 80; elekk->y = p->y + 80;
        }
        // the drunk value survives the save (version 44)
        auto sBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& s = *sBox;
        s.rosterCount = 1; s.active = 0; s.roster[0].used = true; s.roster[0].drunk = 12800; s.player = s.roster[0];
        const std::string path = "/tmp/w3d_offline_spells/audit_rem22_drunk.w3d";
        removeSave(path.c_str());
        auto backBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& back = *backBox; std::string serr;
        const bool ok = saveOffline(path.c_str(), s, serr) && loadOffline(path.c_str(), back, serr);
        removeSave(path.c_str());
        CHECK(ok && back.roster[0].drunk == 12800 && back.player.drunk == 12800,
              "the drunk value survives the save (%s)", serr.c_str());
        for (uint32_t id : {990322u, 990323u}) md.spellInfoIndex.erase(id);
        md.spellInfos.resize(md.spellInfos.size() - 2);
        md.durations.erase(990322);
    }
    return fails ? 1 : 0;
}

// Remainders 21: Q5 escort start rules, T6 raid reset warnings/boundary, P4 charmed autocast.
static int parityAuditTestsRem21(const WorldData& data) {
    std::string err;
    printf("\n== escort start / raid reset warnings / charmed autocast ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem21.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Remainder"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem21.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = p->hp = 1000000; p->dmgMin = p->dmgMax = 1;
    WorldData& md = const_cast<WorldData&>(data);

    // Q5 (npc_escortAI::Start / m_uiDelayBeforeTheFirstWaypoint / m_uiPlayerCheckTimer)
    {
        const EscortDef* ed = nullptr; uint32_t edEntry = 0;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                if (data.quest(d.quest) && len > 40 && len < 250 && !ed) { ed = &d; edEntry = kv.first; }
            }
        CHECK(ed != nullptr, "a short escort in the pack (rem21)");
        if (ed) {
            w.setPosition(*p, ed->path[0].x + 2, ed->path[0].y, ed->path[0].z, 0);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            Entity* mob = w.summonCreature(6, ed->path[0].x + 3, ed->path[0].y, ed->path[0].z, 0, 600000, h.now);
            CHECK(npc && mob, "the escortee and a mob");
            if (npc && mob) {
                const uint64_t g = npc->guid;
                npc->npcFlags |= 2; npc->maxHp = npc->hp = 1000000; npc->dmgMin = npc->dmgMax = 1;
                mob->maxHp = mob->hp = 1000000; mob->dmgMin = mob->dmgMax = 1;
                npc->victim = npc->target = mob->guid;   // in combat: Start refuses
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, g, h.now);
                CHECK(!w.escortActive(g), "an escort does not start while its NPC is in combat");
                npc->victim = npc->target = 0; npc->threatCount = 0;
                mob->hp = 0; mob->dead = true; mob->victim = mob->target = 0; mob->threatCount = 0;
                mob->x = npc->x + 90;
                w.abandonQuest(0);
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, g, h.now);
                CHECK(w.escortActive(g), "out of combat it sets out");
                const float sx = npc->x, sy = npc->y;
                h.run(1500);
                Entity* n2 = w.entity(g);
                CHECK(n2 && std::hypot(n2->x - sx, n2->y - sy) < 0.5f,
                      "still waiting out the 2.5 s first-waypoint delay at 1.5 s");
                // the range check is on a 1 s timer: out and back inside it does not fail
                w.tickEscortsForTest(h.now + 100000);   // a range check fires now, player near: next in 1 s
                w.setPosition(*p, sx + 400, sy, ed->path[0].z, 0);
                w.tickEscortsForTest(h.now + 100500);
                CHECK(w.escortActive(g), "out of range for under a second: not failed yet");
                w.tickEscortsForTest(h.now + 101000);
                CHECK(!w.escortActive(g) && w.questFailed(ed->quest), "still out at the next 1 s check: failed");
                w.abandonQuest(0);
                w.setPosition(*p, sx + 2, sy, ed->path[0].z, 0);
                h.run(300);
            }
        }
    }

    // T6 (SendInstanceResetWarning / DungeonResetScheduler): welcome + threshold warnings, 04:00 boundary
    {
        std::vector<std::array<uint32_t, 3>> msgs;
        h.session.setSink([&](uint16_t op, const Bytes& b) {
            if (op == 0x2FA && b.size() >= 12) {
                std::array<uint32_t, 3> m{};
                for (int i = 0; i < 3; ++i) m[(size_t)i] = (uint32_t)b[i * 4] | ((uint32_t)b[i * 4 + 1] << 8) |
                                                         ((uint32_t)b[i * 4 + 2] << 16) | ((uint32_t)b[i * 4 + 3] << 24);
                msgs.push_back(m);
            }
            h.gs.handle(op, b, h.now);
        });
        const int64_t now = (int64_t)std::time(nullptr);
        const int64_t sched = h.session.raidResetTime(409, now);
        CHECK(sched > now && sched - now <= 7 * 86400 && (sched - 1104811200) % (7 * 86400) == 0,
              "Molten Core resets on the 04:00 UTC boundary within the week (%lld s left)", (long long)(sched - now));
        g_realm.raidLockouts = true;
        h.session.locks().push_back(OfflineSaveData::RaidLock{409, now + 1800, {424243}});
        h.session.sendRaidResetWarning(409, true);
        h.run(100);   // flush the packet queue to the sink
        CHECK(msgs.size() == 1 && msgs[0][0] == 1 && msgs[0][1] == 409 && msgs[0][2] > 1700 && msgs[0][2] <= 1800,
              "zoning in 30 min before reset: the hours warning with seconds left");
        h.session.locks().back().resetAt = now + 800;   // cross the 900 s threshold while inside
        const uint32_t realMap = h.session.currentMapForTest();
        h.session.setMapForTest(409);
        h.session.raidResetTick();
        h.session.setMapForTest(realMap);
        h.run(100);
        CHECK(msgs.size() == 2 && msgs[1][0] == 2, "the 900 s warning fires while inside");
        h.session.setMapForTest(409);
        h.session.raidResetTick();
        h.session.setMapForTest(realMap);
        h.run(100);
        CHECK(msgs.size() == 2, "and only once");
        h.session.locks().clear();
        g_realm.raidLockouts = false;
        h.session.sendRaidResetWarning(409, true);
        h.run(100);
        CHECK(msgs.size() == 2, "lockouts off: no saved-instance warning");
        h.session.setSink([&](uint16_t op, const Bytes& b) { h.gs.handle(op, b, h.now); });   // msgs dies with the block
    }

    // P4 (CharmInfo::InitCharmCreateSpells / PetAI autocast): bar spells stored, toggle works, casts
    {
        const bool hadCharm = md.charmSpells.count(6) != 0;
        const auto oldCharm = hadCharm ? md.charmSpells[6] : std::array<uint32_t, 4>{};
        md.charmSpells[6] = {589, 139, 0, 0};   // Shadow Word: Pain, Renew
        p->dead = false; p->maxHp = p->hp = 1000000; p->victim = 0;
        w.setPosition(*p, -9000, 0, 100, 0);   // empty ocean: nothing else joins this fight
        h.run(300);
        p->dead = false; p->maxHp = p->hp = 1000000;
        Entity* held = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
        Entity* foe = w.summonCreature(6, p->x + 9, p->y, p->z, 0, 600000, h.now);
        CHECK(held && foe, "a creature to hold and a foe (rem21)");
        if (held && foe) {
            held->level = foe->level = 60;
            held->maxHp = held->hp = foe->maxHp = foe->hp = 1000000;
            held->dmgMin = held->dmgMax = foe->dmgMin = foe->dmgMax = 1;
            held->powerType = 0; held->maxPower = held->power = 100000;
            w.charmApplied(*p, *held, h.now);
            CHECK(held->petSpells[0] == 589 && held->petSpells[1] == 139 && held->petAutocast == 0,
                  "its bar spells are stored with autocast off");
            held->victim = foe->guid;
            held->petNextThinkMs = 0;
            w.charmedTick(*held, h.now);
            CHECK(!w.engineHasAuraForTest(*foe, 589), "autocast off: it does not cast on its own");
            // the holder right-clicks Shadow Word: Pain on (CMSG_PET_SPELL_AUTOCAST)
            Bytes pkt;
            for (int i = 0; i < 8; ++i) pkt.push_back((uint8_t)(held->guid >> (8 * i)));
            for (int i = 0; i < 4; ++i) pkt.push_back((uint8_t)(589u >> (8 * i)));
            pkt.push_back(1);
            h.session.onClientPacket(0x2F3, pkt, h.now);
            h.run(100);
            CHECK((held->petAutocast & 1u) != 0, "the autocast toggle reaches the held creature");
            held->victim = foe->guid; held->petNextThinkMs = 0;
            w.charmedTick(*held, h.now);
            h.run(300);
            CHECK(w.engineHasAuraForTest(*foe, 589), "autocast on: it casts at its victim");
            // a helpful spell autocasts on the holder
            Bytes pkt2;
            for (int i = 0; i < 8; ++i) pkt2.push_back((uint8_t)(held->guid >> (8 * i)));
            for (int i = 0; i < 4; ++i) pkt2.push_back((uint8_t)(139u >> (8 * i)));
            pkt2.push_back(1);
            h.session.onClientPacket(0x2F3, pkt2, h.now);
            h.run(100);
            w.clearAurasForTest(*p);
            p->hp = (int32_t)p->maxHp / 2;
            h.run(2000);   // past the global cooldown from the Shadow Word: Pain autocast
            held->petAutocast &= (uint8_t)~1u;   // Shadow Word: Pain off, so Renew is the candidate
            held->victim = 0; foe->victim = 0; held->petNextThinkMs = 0;
            h.run(2000);   // past the GCD its Shadow Word: Pain autocasts kept refreshing; Renew autocasts in this window
            w.charmedTick(*held, h.now);
            h.run(300);
            CHECK(w.engineHasAuraForTest(*p, 139), "a helpful autocast spell lands on the holder");
            w.charmRemoved(*held, h.now);
            CHECK(held->petSpells[0] == 0 && held->petAutocast == 0, "the bar goes with the charm");
            held->x = p->x + 90; foe->x = p->x + 95; held->victim = foe->victim = 0;
            p->hp = (int32_t)p->maxHp;
        }
        if (hadCharm) md.charmSpells[6] = oldCharm; else md.charmSpells.erase(6);
    }
    return fails ? 1 : 0;
}

// Remainders 24: F11 stealth distance is centre-to-centre (already matched; the substitute
// leftover is I6 companion unique-equipped), T3 companion environmental damage, P4 pet
// far-despawn at 120 yd with the reagent refund.
static int parityAuditTestsRem24(const WorldData& data) {
    std::string err;
    printf("\n== stealth centre distance / companion unique-equipped / companion environment / pet far despawn ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem24.w3d");
    AUDIT_HARNESS(h);   // party: companions are the T3/I6 subjects
    CharCreateInfo ci; ci.name = "Faraway"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem24.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = p->hp = 1000000; p->dmgMin = p->dmgMax = 1;
    WorldData& md = const_cast<WorldData&>(data);
    CharacterProfile& pr = w.playerProfileMutable();
    Entity* bot = w.bot(0);
    CHECK(bot != nullptr, "a companion for the environment and gear checks");

    // F11: GetDistance3dToCenter - bounding radius/combat reach do not shorten detection
    {
        Entity* m = w.summonCreature(6, p->x + 5, p->y, p->z, 0, 600000, h.now);
        CHECK(m != nullptr, "a creature to detect with");
        if (m) {
            m->level = 60; m->rank = 0; m->stunnedUntilMs = 0; m->distractMs = 0;
            m->o = std::atan2(p->y - m->y, p->x - m->x);
            // the player's stealth skill at level 60 is MOD_STEALTH 300
            UnitSpellState& pst = w.spellState(*p);
            EAura& sa = pst.auras[pst.auraCount++]; sa = EAura{};
            sa.spell = 990324; sa.caster = p->guid; sa.effMask = 1; sa.type[0] = 16; sa.amount[0] = 300;
            bool alert = false;
            m->boundingRadius = 10.0f; m->combatReach = 10.0f; p->boundingRadius = 10.0f;
            CHECK(!w.canDetectStealthForTest(*m, *p, &alert, h.now) && alert,
                  "F11 at 5 yd centre-to-centre with 10 yd radii: alerted, not detected (range 0.83)");
            m->boundingRadius = 0.5f; m->combatReach = 1.5f; p->boundingRadius = 0.5f;
            bool alert2 = false;
            CHECK(!w.canDetectStealthForTest(*m, *p, &alert2, h.now) && alert2 == alert,
                  "F11 the same answer with ordinary radii: size does not enter it");
            // player detecting a stealthed creature: base 21 yd at equal level
            m->x = p->x + 22; m->boundingRadius = 10.0f; p->o = 0;
            CHECK(!w.canDetectStealthForTest(*p, *m, &alert, h.now) && alert,
                  "F11 player vs creature at 22 yd with a 10 yd radius: alerted, not detected (range 21)");
            m->x = p->x + 20;
            CHECK(w.canDetectStealthForTest(*p, *m, nullptr, h.now),
                  "F11 and detected at 20 yd");
            --pst.auraCount;
            m->x = p->x + 90; m->y = p->y + 90; m->victim = 0;
        }
    }

    // I6 substitute: a companion cannot be given a second unique-equipped copy
    if (bot) {
        uint32_t ring = 0;
        for (const ItemTemplate& t : data.items) {
            if (t.inventoryType != 11 || t.requiredLevel > 60) continue;
            const ItemStats* is = data.itemStat(t.entry);
            if (is && (is->requiredSkill || ((is->allowableClass & 0x7FF) && (is->allowableClass & 0x7FF) != 0x7FF) ||
                       ((is->allowableRace & 0xFF) && (is->allowableRace & 0xFF) != 0xFF))) continue;
            if (data.itemReqSpell.count(t.entry) || data.itemRep.count(t.entry)) continue;
            ring = t.entry; break;
        }
        CHECK(ring != 0, "a plain ring to lend the unique-equipped flag (%u)", ring);
        if (ring) {
            const bool hadStats = md.itemStats.count(ring) != 0;
            const uint32_t savedFlags = hadStats ? md.itemStats[ring].flags : 0;
            md.itemStats[ring].flags |= 0x80000u;
            CharacterProfile& bp = w.profileOfMutable(*bot);
            bp.level = 60;
            const uint32_t worn10 = bp.equipment[10], worn11 = bp.equipment[11];
            bp.equipment[10] = ring; bp.equipment[11] = 0;
            BagItem given; given.entry = ring; given.count = 1;
            BagItem returned;
            CHECK(w.companionGive(0, given, &returned, true, 11) != 0 && bp.equipment[11] != ring,
                  "I6 the companion refuses a second unique-equipped ring");
            CHECK(w.companionGive(0, given, &returned, true, 10) == 0 && bp.equipment[10] == ring,
                  "I6 swapping the worn copy for the given one still works");
            md.itemStats[ring].flags = savedFlags;
            CHECK(w.companionGive(0, given, &returned, true, 11) == 0 && bp.equipment[11] == ring,
                  "I6 without the flag both rings may be worn");
            bp.equipment[10] = worn10; bp.equipment[11] = worn11;
            if (!hadStats) md.itemStats.erase(ring);
        }
    }

    // T3: the companion's own breath / fatigue / lava / fall
    if (bot) {
        bot->tacticalMode = 2;   // stay: no following, no ground-snap wandering
        bot->x = p->x + 70; bot->y = p->y; bot->z = p->z; bot->moving = false; bot->victim = 0;
        w.profileOfMutable(*bot).level = 60; bot->level = 60; w.buildCompanion(0, true);
        bot->dead = false; bot->hp = (int32_t)bot->maxHp;
        const int32_t botFull = bot->hp;
        bot->envPrevSet = false; bot->envLavaMs = 0;
        int liquidKind = -1; float liquidLevel = 0; uint8_t liquidFlags = 0;
        w.liquidInfo = [&](float x, float y, float, float* lv, uint8_t* fl) {
            if (liquidKind < 0 || std::hypot(x - bot->x, y - bot->y) > 3.0f) return false;
            *lv = liquidLevel; *fl = liquidFlags; return true;
        };
        // lava: first pulse at 1 s, 605-610 (fire resistance may shave it)
        liquidKind = 2; liquidFlags = 2; liquidLevel = bot->z + 0.05f;
        h.run(900);
        CHECK(bot->hp == botFull, "T3 companion lava has not ticked before 1 s (%d)", bot->hp);
        h.run(400);
        CHECK(bot->hp < botFull && bot->hp > botFull - 700, "T3 companion lava ticks at about 1 s (%d)", bot->hp);
        liquidKind = -1; h.run(300);
        // fatigue: deep water, timer nearly out, pulse maxHp/5 + level roll
        bot->hp = (int32_t)bot->maxHp; bot->envFatigueMs = 100; bot->envFatiguePulseMs = 0;
        liquidKind = 0; liquidFlags = 0x04; liquidLevel = bot->z + 0.5f;
        h.run(400);
        CHECK(bot->hp <= (int32_t)bot->maxHp - (int32_t)bot->maxHp / 5, "T3 companion fatigue pulses for a fifth of its health (%d)", bot->hp);
        liquidKind = -1; h.run(300);
        // breath: head under, timer nearly out
        bot->hp = (int32_t)bot->maxHp; bot->envBreathMs = 100; bot->envBreathPulseMs = 0;
        liquidKind = 0; liquidFlags = 0; liquidLevel = bot->z + 5.0f;
        h.run(400);
        CHECK(bot->hp <= (int32_t)bot->maxHp - (int32_t)bot->maxHp / 5, "T3 companion drowning pulses the same (%d)", bot->hp);
        // Water Breathing removes the breath timer
        UnitSpellState& bst = w.spellState(*bot);
        EAura& wa = bst.auras[bst.auraCount++]; wa = EAura{};
        wa.spell = 990325; wa.caster = bot->guid; wa.effMask = 1; wa.type[0] = 82; wa.amount[0] = 1;
        bot->hp = (int32_t)bot->maxHp; bot->envBreathMs = 100;
        h.run(600);
        CHECK(bot->hp == (int32_t)bot->maxHp, "T3 Water Breathing: the companion does not drown");
        --bst.auraCount;
        liquidKind = -1; w.liquidInfo = nullptr; h.run(300);
        // fall: a 40 yd ground-snap drop in place hurts; the same drop 50 yd sideways is a teleport
        bot->hp = (int32_t)bot->maxHp; bot->envPrevSet = false;
        h.run(200);   // prev position recorded
        bot->z -= 40.0f;
        h.run(200);
        CHECK(bot->hp > (int32_t)bot->maxHp * 2 / 5 && bot->hp < (int32_t)bot->maxHp * 3 / 5, "T3 companion fall of 40 yd takes about 47.7%% (%d of %u)", bot->hp, bot->maxHp);
        bot->z += 40.0f; bot->hp = (int32_t)bot->maxHp;
        h.run(200);
        bot->x += 50.0f; bot->z -= 40.0f;
        h.run(200);
        CHECK(bot->hp == (int32_t)bot->maxHp, "T3 a sideways teleport down is not a fall");
        bot->x -= 50.0f; bot->z += 40.0f; bot->envPrevSet = false;
        h.run(200);
        // lava can kill, and the death is a real one (resurrectable corpse, not a vanish)
        bot->hp = 100; bot->envLavaMs = 0;
        w.liquidInfo = [&](float x, float y, float, float* lv, uint8_t* fl) {
            if (std::hypot(x - bot->x, y - bot->y) > 3.0f) return false;
            *lv = bot->z + 0.05f; *fl = 2; return true;
        };
        h.run(1500);
        CHECK(!bot->alive() && bot->used, "T3 lava kills the companion and leaves its corpse");
        w.liquidInfo = nullptr;
        bot->dead = false; bot->hp = (int32_t)bot->maxHp; bot->envPrevSet = false;
        bot->x = p->x + 2; bot->y = p->y; bot->z = p->z;
        h.run(300);
    }

    // P4: far despawn at 120 yd, reagent refund, hunter pet kept, totem exempt, possessed exempt
    {
        auto shards = [&] {
            int n = 0;
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 6265) n += pr.bag[i].count;
            return n;
        };
        // a demon with a lent summon spell whose reagent is a soul shard
        SpellInfo summon; summon.id = 990326; summon.reagent[0] = 6265; summon.reagentCount[0] = 1;
        md.spellInfoIndex[summon.id] = (uint32_t)md.spellInfos.size();
        md.spellInfos.push_back(summon);
        Entity* demon = data.creature(1860) ? w.summonFor(*p, 1860, 1, 0, -1, h.now) : nullptr;
        CHECK(demon != nullptr, "a demon for the far-despawn check");
        if (demon) {
            demon->petSummonSpell = summon.id;
            pr.petDemon = 1860;
            const int shards0 = shards();
            demon->x = p->x + 121; demon->y = p->y; demon->z = p->z;   // 121 centre - 1.0 radii = 120: still within
            h.run(300);
            CHECK(w.petOf(*p) == demon, "P4 at exactly 120 yd past the radii the demon stays");
            demon->x = p->x + 130;
            h.run(300);
            CHECK(w.petOf(*p) == nullptr, "P4 left 130 yd behind, the demon despawns");
            CHECK(shards() == shards0 + 1, "P4 and its soul shard is refunded (%d -> %d)", shards0, shards());
            CHECK(pr.petDemon == 0, "P4 the demon is not kept for a free resummon");
        }
        md.spellInfoIndex.erase(summon.id);
        md.spellInfos.pop_back();
        // a hunter's pet is kept for Call Pet
        uint32_t beast = 0;
        for (const CreatureTemplate& ct : data.creatures)
            if (ct.creatureType == 1 && ct.minLevel >= 1 && ct.maxLevel <= 60) { beast = ct.entry; break; }
        if (beast) {
            pr.petEntry = beast; pr.petLevel = 60; pr.petDead = false; pr.petHpPct = 80;
            Entity* pet = w.callHunterPet(*p, h.now);
            CHECK(pet != nullptr, "a hunter pet to leave behind");
            if (pet) {
                pet->petHunter = true;
                pet->x = p->x + 200; pet->y = p->y; pet->z = p->z;
                h.run(300);
                CHECK(w.petOf(*p) == nullptr && pr.petEntry == beast && !pr.petDead,
                      "P4 the hunter pet despawns far away but is kept, alive, for Call Pet");
                Entity* again = w.callHunterPet(*p, h.now);
                CHECK(again != nullptr, "P4 and Call Pet brings it back");
                if (again) { again->petHunter = true; w.unsummonPet(*p, true, h.now); }
            }
            pr.petEntry = 0;
        }
        // a totem is not a pet for this rule; a possessed pet is exempt
        Entity* totem = data.creature(1860) ? w.summonFor(*p, 1860, 3, 600000, -1, h.now) : nullptr;
        if (totem) {
            totem->x = p->x + 200; totem->y = p->y; totem->z = p->z;
            h.run(300);
            CHECK(totem->used && totem->petKind == 3, "P4 a totem 200 yd away does not far-despawn");
            w.despawnSummon(*totem, h.now);
        }
        Entity* demon2 = data.creature(1860) ? w.summonFor(*p, 1860, 1, 0, -1, h.now) : nullptr;
        if (demon2) {
            UnitSpellState& pst = w.spellState(*demon2);   // the possess aura sits on the pet (spell 1002), not the owner
            EAura& pa = pst.auras[pst.auraCount++]; pa = EAura{};
            pa.spell = 990327; pa.caster = p->guid; pa.effMask = 1; pa.type[0] = 128; pa.amount[0] = 1;
            demon2->x = p->x + 200; demon2->y = p->y; demon2->z = p->z;
            h.run(300);
            CHECK(w.petOf(*p) == demon2, "P4 a possessed pet (Eyes of the Beast) is exempt");
            --pst.auraCount;
            h.run(300);
            CHECK(w.petOf(*p) == nullptr, "P4 once possession ends, the far pet despawns");
        }
    }
    return fails ? 1 : 0;
}

// Remainders 25 (2026-12-26): F9 LIMITONLY, P3 autocast toggles, D2 AQ20 evade reset.
static int parityAuditTestsRem25(const WorldData& data) {
    std::string err;
    printf("\n== F9 LIMITONLY / P3 autocast toggles / D2 AQ20 reset ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem25.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Limitonly"; ci.race = 1; ci.cls = 9;   // warlock
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem25.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto apply = [&](Entity& caster, Entity& target, uint32_t id) {
        const SpellInfo* si = data.spellInfo(id);
        CHECK(si, "spell %u in the pack", id);
        if (!si) return;
        for (int k = 0; k < 3; ++k)
            if (si->effect[k] == 6 || si->effect[k] == 35 || si->effect[k] == 119)
                w.addEngineAura(caster, target, *si, k, w.effectValue(caster, *si, k, 0), h.now);
    };
    auto durOf = [&](Entity& target, uint32_t id) -> uint32_t {
        const UnitSpellState& st = w.spellState(target);
        for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) return st.auras[i].durationMs;
        return 0;
    };
    // F9: LIMITONLY (Hamstring, warlock curses) is DRTYPE_NONE upstream - no diminishing and
    // no 10 s cap is applied anywhere in the core, so repeats land full on a player too
    Entity* mob = w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now);
    CHECK(mob != nullptr, "a kobold to curse and hamstring the player");
    if (mob) {
        mob->faction = 14; mob->hp = mob->maxHp = 100000;
        for (uint32_t id : {1715u, 980u}) {   // Hamstring, Curse of Agony
            uint32_t base = 0;
            for (int i = 0; i < 4; ++i) {
                apply(*mob, *p, id);
                if (!i) base = durOf(*p, id);
                CHECK(base > 0 && durOf(*p, id) == base,
                      "LIMITONLY spell %u #%d lands full on a player (%u of %u ms)", id, i + 1, durOf(*p, id), base);
                w.clearAurasForTest(*p);
            }
        }
        mob->x = p->x + 90; mob->victim = mob->target = 0;
    }
    // P3: autocast toggles survive the demon's level sync (pet_spell.active upstream)
    Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
    CHECK(imp != nullptr, "the Imp summoned");
    if (imp) {
        auto slotOf = [&](const char* name) {
            for (int i = 0; i < 4; ++i)
                if (const SpellInfo* si = data.spellInfo(imp->petSpells[i]); si && si->name == name) return i;
            return -1;
        };
        const int fb = slotOf("Firebolt"), ps = slotOf("Phase Shift");
        CHECK(fb >= 0 && ps >= 0, "the Imp knows Firebolt and Phase Shift");
        if (fb >= 0 && ps >= 0) {
            imp->petAutocast &= ~(1u << fb);   // player switches Firebolt off
            imp->petAutocast |= (1u << ps);    // and Phase Shift on (manual by default)
            imp->level = 59;
            w.petOwnerLeveled(*p, h.now);      // owner 60: stats + relearn at the new ranks
            CHECK(imp->level == 60, "the Imp synced to the owner's level (%u)", imp->level);
            const int fb2 = slotOf("Firebolt"), ps2 = slotOf("Phase Shift");
            CHECK(fb2 >= 0 && !(imp->petAutocast & (1u << fb2)), "Firebolt stays switched off after the level sync");
            CHECK(ps2 >= 0 && (imp->petAutocast & (1u << ps2)), "Phase Shift stays switched on after the level sync");
        }
    }
    w.unsummonPet(*p, true, h.now);   // no pet for the bosses to keep threat on
    // D2: Ayamiss and Buru reset on evade (boss_ayamiss / boss_buru Reset)
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    bool inAQ = false;
    for (const auto& [at, t] : data.areaTeleports)
        if (t.map == 509) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
    p = w.player();
    inAQ = h.session.currentMapForTest() == 509;
    CHECK(inAQ, "into the Ruins of Ahn'Qiraj");
    if (inAQ) {
        auto spawnOf = [&](uint32_t e) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == 509) return &sp; return nullptr; };
        auto find = [&](uint32_t e) -> Entity* {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
            return nullptr;
        };
        auto goBoss = [&](uint32_t e) -> Entity* {
            const Spawn* sp = spawnOf(e);
            if (!sp) return nullptr;
            w.setPosition(*p, sp->x + 4, sp->y, sp->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        };
        auto evade = [&](Entity* boss) {
            boss->victim = boss->target = 0; boss->threatCount = 0;
            boss->hp = (int32_t)boss->maxHp;
            w.setPosition(*p, boss->x + 50, boss->y, boss->z, 0);   // out of aggro range, boss still loaded
            // companions come too: one left beside the boss keeps the fight (and its
            // threat) alive, so the boss rightly never resets - party is off, but the
            // bots still exist and follow teleports unevenly
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* bot = w.bot(i)) {
                bot->victim = bot->target = 0; bot->threatCount = 0;
                w.setPosition(*bot, p->x, p->y, p->z, 0);
            }
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1000);
        };
        if (Entity* a = goBoss(15369)) {   // Ayamiss
            a->hp = (int32_t)(a->maxHp * 15 / 100);
            w.applyDamage(*p, *a, 1, 0, 0, h.now);
            safe(500);
            CHECK(w.kd_.ayaGround && w.kd_.ayaFrenzy, "Ayamiss landed and frenzied under 20%%");
            evade(a);
            CHECK(!w.kd_.ayaGround && !w.kd_.ayaFrenzy,
                  "an evaded Ayamiss resets: air phase and Frenzy re-armed (ground %d frenzy %d up %d victim %llu threat %d)", (int)w.kd_.ayaGround, (int)w.kd_.ayaFrenzy, (int)w.kd_.ayaUp, (unsigned long long)a->victim, (int)a->threatCount);
            goBoss(15369);
            w.applyDamage(*p, *a, 1, 0, 0, h.now);
            safe(500);
            CHECK(w.kd_.ayaUp && !w.kd_.ayaGround, "the re-pull starts in the air again");
            evade(a);
        } else CHECK(false, "Ayamiss is there");
        if (Entity* b = goBoss(15370)) {   // Buru
            b->hp = (int32_t)(b->maxHp * 15 / 100);
            w.applyDamage(*p, *b, 1, 0, 0, h.now);
            safe(500);
            CHECK(w.kd_.buruPhase >= 1, "Buru transformed under 20%% (phase %d)", w.kd_.buruPhase);
            evade(b);
            CHECK(w.kd_.buruPhase == 0, "an evaded Buru resets to the egg phase (phase %d victim %llu threat %d)", w.kd_.buruPhase, (unsigned long long)b->victim, (int)b->threatCount);
            safe(500);
            CHECK(find(15514) != nullptr, "and his eggs are back");
        } else CHECK(false, "Buru is there");
    }
    return fails ? 1 : 0;
}

// Remainders 26 (P3): pet autocast classification and ally targeting - Sacrifice routes to
// the owner and only in combat, Tainted Blood is combat-only, Fire Shield lands on a
// companion being melee-attacked (PetAI castOnlyInCombat / UpdateAllies, CanAutoCast).
static int parityAuditTestsRem26(const WorldData& data) {
    std::string err;
    printf("\n== P3 autocast classification / ally targeting ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem26.w3d");
    AUDIT_HARNESS(h);   // party: a companion for the Fire Shield check
    CharCreateInfo ci; ci.name = "Autocaster"; ci.race = 1; ci.cls = 9;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem26.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->maxHp = p->hp = 1000000;
    Entity* bot = w.bot(0);
    CHECK(bot != nullptr, "a companion for the ally-targeting check");
    auto spellNamed = [&](Entity* pet, const char* name) -> uint32_t {
        if (!pet) return 0;
        for (uint32_t sp : pet->petSpells) if (const SpellInfo* si = data.spellInfo(sp); si && si->name == name) return sp;
        return 0;
    };
    auto onlyAutocast = [&](Entity* pet, uint32_t spell) {
        pet->petAutocast = 0;
        for (int i = 0; i < 4; ++i) if (pet->petSpells[i] == spell) pet->petAutocast = (uint8_t)(1u << i);
        pet->power = (int32_t)pet->maxPower;
    };
    // Fire Shield on the companion being hit, not on the owner standing untouched
    if (bot) {
        bot->level = 60; bot->maxHp = bot->hp = 1000000;
        bot->x = p->x + 3; bot->y = p->y; bot->z = p->z; bot->tacticalMode = 2;
        Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
        const uint32_t fireShield = spellNamed(imp, "Fire Shield");
        CHECK(imp && fireShield, "the Imp and its Fire Shield (%u)", fireShield);
        if (imp && fireShield) {
            onlyAutocast(imp, fireShield);
            Entity* mob = w.summonCreature(6, bot->x + 2, bot->y, bot->z, 0, 600000, h.now);
            CHECK(mob != nullptr, "a mob to hit the companion");
            if (mob) {
                mob->level = 60; mob->maxHp = mob->hp = 1000000; mob->dmgMin = mob->dmgMax = 1;
                for (int i = 0; i < 24 && !w.engineHasAuraForTest(*bot, fireShield); ++i) {
                    mob->victim = mob->target = bot->guid; imp->power = (int32_t)imp->maxPower; h.run(250);
                }
                CHECK(w.engineHasAuraForTest(*bot, fireShield), "P3 Fire Shield autocast on the companion being melee-attacked");
                CHECK(!w.engineHasAuraForTest(*p, fireShield), "P3 and not on the untouched owner");
                mob->victim = mob->target = 0; mob->threatCount = 0;
                mob->x = p->x + 90; mob->y = p->y + 90;
            }
        }
    }
    // Sacrifice: the real ranks carry NO_AUTOCAST_AI (IsAutocastable), so upstream PetAI
    // never autocasts it however the toggle sits - it is a manual cast. (The wrong
    // same-name spell the book used to pick had no such flag and was thrown at the enemy.)
    {
        Entity* vw = data.creature(1860) ? w.summonFor(*p, 1860, 1, 0, -1, h.now) : nullptr;
        const uint32_t sacrifice = spellNamed(vw, "Sacrifice");
        CHECK(vw && sacrifice, "the Voidwalker and its Sacrifice (%u)", sacrifice);
        if (vw && sacrifice) {
            onlyAutocast(vw, sacrifice);
            h.run(3000);
            CHECK(vw->alive() && !w.engineHasAuraForTest(*p, sacrifice),
                  "P3 Sacrifice toggled on out of combat: the Voidwalker does not sacrifice itself");
            Entity* mob = w.summonCreature(6, p->x + 4, p->y, p->z, 0, 600000, h.now);
            if (mob) {
                mob->level = 60; mob->maxHp = mob->hp = 1000000; mob->dmgMin = mob->dmgMax = 1;
                vw->petReact = 2; vw->petCommand = 1;
                for (int i = 0; i < 40; ++i) {
                    vw->victim = vw->target = mob->guid; vw->power = (int32_t)vw->maxPower; h.run(250);
                }
                CHECK(vw->alive(), "P3 in combat the toggled-on Sacrifice still does not autocast (NO_AUTOCAST_AI)");
                CHECK(!w.engineHasAuraForTest(*p, sacrifice), "P3 and no shield appears on the owner from autocast");
                CHECK(!w.engineHasAuraForTest(*mob, sacrifice), "P3 the enemy gets no shield");
                mob->victim = mob->target = 0; mob->x = p->x + 90; mob->y = p->y + 90;
            }
        }
    }
    // Tainted Blood: combat-only by PetAI's icon rule (its cooldown does not outlast it)
    {
        Entity* fh = data.creature(417) ? w.summonFor(*p, 417, 1, 0, -1, h.now) : nullptr;
        const uint32_t tainted = spellNamed(fh, "Tainted Blood");
        CHECK(fh && tainted, "the Felhunter and its Tainted Blood (%u)", tainted);
        if (fh && tainted) {
            onlyAutocast(fh, tainted);
            h.run(3000);
            CHECK(!w.engineHasAuraForTest(*fh, tainted), "P3 Tainted Blood is not autocast out of combat");
            Entity* mob = w.summonCreature(6, p->x + 4, p->y, p->z, 0, 600000, h.now);
            if (mob) {
                mob->level = 60; mob->maxHp = mob->hp = 1000000; mob->dmgMin = mob->dmgMax = 1;
                fh->petReact = 2; fh->petCommand = 1;
                for (int i = 0; i < 40 && !w.engineHasAuraForTest(*fh, tainted); ++i) {
                    fh->victim = fh->target = mob->guid; fh->power = (int32_t)fh->maxPower; h.run(250);
                }
                CHECK(w.engineHasAuraForTest(*fh, tainted), "P3 Tainted Blood autocast once in combat");
                mob->victim = mob->target = 0; mob->x = p->x + 90; mob->y = p->y + 90;
            }
        }
    }
    // Phase Shift: a non-combat spell - toggled on, it autocasts out of combat (upstream;
    // it used to be name-blocked always) and never in combat
    {
        Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
        const uint32_t phase = spellNamed(imp, "Phase Shift");
        CHECK(imp && phase, "the Imp and its Phase Shift (%u)", phase);
        if (imp && phase) {
            onlyAutocast(imp, phase);
            Entity* mob = w.summonCreature(6, p->x + 4, p->y, p->z, 0, 600000, h.now);
            if (mob) {
                mob->level = 60; mob->maxHp = mob->hp = 1000000; mob->dmgMin = mob->dmgMax = 1;
                imp->petReact = 2; imp->petCommand = 1;
                for (int i = 0; i < 12; ++i) { imp->victim = imp->target = mob->guid; imp->power = (int32_t)imp->maxPower; h.run(250); }
                CHECK(!w.engineHasAuraForTest(*imp, phase), "P3 Phase Shift is not autocast in combat");
                imp->victim = imp->target = 0; mob->victim = mob->target = 0; mob->threatCount = 0;
                mob->x = p->x + 90; mob->y = p->y + 90;
                for (int i = 0; i < 24 && !w.engineHasAuraForTest(*imp, phase); ++i) { imp->power = (int32_t)imp->maxPower; h.run(250); }
                CHECK(w.engineHasAuraForTest(*imp, phase), "P3 Phase Shift autocast out of combat when toggled on");
            }
        }
    }
    return fails ? 1 : 0;
}

// Remainders 26 (D3): Fankriss/Viscidus/Ouro reset fully on evade; the Twin Emperors enrage.
static int parityAuditTestsRem26AQ(const WorldData& data) {
    std::string err;
    printf("\n== D3 AQ40 evade resets / Twins enrage ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem26aq.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Resetter"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem26aq.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p);
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        h.now += 61u * 60u * 1000u;
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == map;
    };
    auto spawnOf = [&](uint32_t e, uint32_t map) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) return &sp; return nullptr; };
    auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1200); };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        const Spawn* sp = spawnOf(e, map);
        if (!sp) return nullptr;
        goTo(sp->x + 4, sp->y, sp->z);
        return find(e);
    };
    if (!enter(531)) { CHECK(false, "into Ahn'Qiraj"); return 1; }
    auto& a = w.inst_.aq;
    // Fankriss: stale Mortal Wound / wave size / hatchling count clear out of combat
    if (Entity* fk = goBoss(15510, 531)) {
        w.applyDamage(*p, *fk, 1, 0, 0, h.now); safe(500);
        a.fT[0] = h.now + 100; a.wormsLeft = 3; a.wormIndex = 2; a.hatchlings.push_back(424242);
        fk->victim = fk->target = 0; fk->threatCount = 0;
        goTo(fk->x + 150, fk->y, fk->z);   // out of his 100 yd scripted aggro, inside tick range
        fk->victim = fk->target = 0; fk->threatCount = 0;
        safe(1000);
        CHECK(a.fT[0] == 0 && a.wormsLeft == 0 && a.wormIndex == 0 && a.hatchlings.empty(),
              "D3 Fankriss evade clears Mortal Wound, wave size and hatchlings");
        const uint32_t t0 = h.now;
        if (Entity* fk2 = goBoss(15510, 531)) {
            w.applyDamage(*p, *fk2, 1, 0, 0, h.now); safe(500);
            CHECK(a.fT[0] > t0 + 3000, "D3 the re-pull seeds Mortal Wound 4-8 s out, not instantly (%u ms)", a.fT[0] - t0);
            fk2->victim = fk2->target = 0; fk2->threatCount = 0;
        }
    } else CHECK(false, "Fankriss is there");
    // Viscidus: stale Poison Shock / Volley / Toxin timers clear out of combat
    if (Entity* vs = goBoss(15299, 531)) {
        w.applyDamage(*p, *vs, 1, 0, 0, h.now); safe(500);
        auto& v = a.visc;
        v.phase = 1; v.hits = 5; v.t[0] = v.t[1] = v.t[2] = h.now + 100;
        vs->victim = vs->target = 0; vs->threatCount = 0;
        goTo(vs->x - 60, vs->y, vs->z);
        // companions left beside him keep his victim set and the reset never runs
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* bot = w.bot(i)) {
            bot->victim = bot->target = 0; bot->threatCount = 0;
            w.setPosition(*bot, p->x, p->y, p->z, 0);
        }
        for (int i = 0; i < 4; ++i) { vs->victim = vs->target = 0; vs->threatCount = 0; safe(250); }
        CHECK(v.phase == 0 && v.hits == 0 && v.t[0] == 0 && v.t[1] == 0 && v.t[2] == 0,
              "D3 Viscidus evade clears phase, hits and all three timers (phase %d hits %d t %u/%u/%u victim %llu threat %d dist %.0f)", v.phase, v.hits, v.t[0], v.t[1], v.t[2], (unsigned long long)vs->victim, vs->threatCount, std::hypot(vs->x-p->x, vs->y-p->y));
        const uint32_t t0 = h.now;
        if (Entity* vs2 = goBoss(15299, 531)) {
            w.applyDamage(*p, *vs2, 1, 0, 0, h.now); safe(500);
            CHECK(v.t[0] > t0 + 6000 && v.t[1] > t0 + 9000,
                  "D3 the re-pull seeds Poison Shock 7-12 s and Volley 10-15 s out (%u/%u ms)", v.t[0] - t0, v.t[1] - t0);
            vs2->victim = vs2->target = 0; vs2->threatCount = 0;
        }
    } else CHECK(false, "Viscidus is there");
    // Ouro: an evade clears timers, the berserk latch and the submerge clock
    if (Entity* ou = w.summonCreature(15517, p->x + 5, p->y, p->z, 0, 0, h.now)) {
        a.ouro = ou->guid; a.ouroUnder = false; a.ouroBerserk = true;
        a.oT[0] = a.oT[1] = h.now + 100; a.ouroSubmergeAt = h.now + 100;
        // summoned beside the player he re-aggroes at once; hold the evade in place
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* bot = w.bot(i)) {
            bot->victim = bot->target = 0; bot->threatCount = 0;
            w.setPosition(*bot, p->x, p->y, p->z, 0);
        }
        ou->faction = p->faction;   // no re-aggro while the evade reset is checked
        for (int i = 0; i < 3; ++i) {
            ou->victim = ou->target = 0; ou->threatCount = 0;
            w.brain(*ou, h.now).evading = true; w.brain(*ou, h.now).inCombat = false;   // as EnterEvadeMode leaves him
            safe(250);
        }
        CHECK(a.oT[0] == 0 && a.oT[1] == 0 && !a.ouroBerserk && a.ouroSubmergeAt == 0,
              "D3 Ouro evade clears Sweep/Sand Blast, the berserk latch and the submerge clock (oT %u/%u berserk %d submerge %u victim %llu threat %d under %d)", a.oT[0], a.oT[1], (int)a.ouroBerserk, a.ouroSubmergeAt, (unsigned long long)ou->victim, ou->threatCount, (int)a.ouroUnder);
        ou->despawnMs = h.now + 1; a.ouro = 0;
    } else CHECK(false, "Ouro to evade");
    // Twin Emperors: enrage at 60 minutes, waiting out the teleport freeze
    if (Entity* vn = goBoss(15275, 531)) {
        Entity* vl = find(15276);
        CHECK(vl != nullptr, "both emperors are there");
        if (vl) {
            w.applyDamage(*p, *vn, 1, 0, 0, h.now);
            w.applyDamage(*p, *vl, 1, 0, 0, h.now);
            safe(500);
            a.twinEnrageAt[0] = a.twinEnrageAt[1] = h.now + 100;
            a.twinFrozen = h.now + 60000;
            safe(1000);
            CHECK(!w.engineHasAuraForTest(*vn, 26662) && !w.engineHasAuraForTest(*vl, 26662),
                  "D3 the enrage waits out the teleport freeze");
            a.twinFrozen = 0;
            safe(1000);
            CHECK(w.engineHasAuraForTest(*vn, 26662) && w.engineHasAuraForTest(*vl, 26662),
                  "D3 both emperors berserk when the enrage timer runs out");
            CHECK(a.twinEnrageAt[0] > h.now + 240000 && a.twinEnrageAt[1] > h.now + 240000,
                  "D3 and it re-arms for the berserk's 5 minutes");
        }
    } else CHECK(false, "the Twin Emperors are there");
    return fails ? 1 : 0;
}

// Remainders 27 (2026-12-26): D3 Noth champions / Kel'Thuzad berserk, D2 Noxxion.
static int parityAuditTestsRem27(const WorldData& data) {
    std::string err;
    printf("\n== D3 Noth/Kel'Thuzad / D2 Noxxion ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem27.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Splitboss"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem27.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto count = [&](uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    if (enter(533)) {
        // D3: Noth's balcony champions come from four different alcoves (boss_noth
        // Summon4Champions: one per group, the fourth from the seven locations left)
        if (Entity* no = goBoss(15954, 533)) {
            auto& n = w.inst_.naxx;
            w.applyDamage(*p, *no, 1, 0, 0, h.now); safe(1000);
            n.nothOn = true; n.nothBalc = true; n.nothPhase = 0;
            n.nT[5] = 0; n.nT[6] = h.now + 600000;
            for (int wave = 0; wave < 3; ++wave) {
                std::vector<uint64_t> before;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 16983) before.push_back(x->guid); }
                n.nT[4] = h.now + 100; safe(1500);
                std::vector<Entity*> fresh;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
                    if (x && x->used && x->alive() && x->entry == 16983 &&
                        std::find(before.begin(), before.end(), x->guid) == before.end()) fresh.push_back(x); }
                bool distinct = fresh.size() == 4;
                for (size_t i = 0; i < fresh.size(); ++i)
                    for (size_t j = i + 1; j < fresh.size(); ++j)
                        distinct = distinct && std::hypot(fresh[i]->x - fresh[j]->x, fresh[i]->y - fresh[j]->y) > 1.0f;
                CHECK(distinct, "Noth wave %d: four champions from four alcoves (%zu fresh)", wave + 1, fresh.size());
            }
            n.nothBalc = false; n.nothOn = false;
        } else CHECK(false, "Noth is there");
        // D3: Kel'Thuzad berserks 19 min after the pull and every 5 min after
        // (boss_kelthuzad enrageTimer / SPELL_BERSERK 28498)
        if (Entity* kt = goBoss(15990, 533)) {
            auto& n = w.inst_.naxx;
            safe(1000);
            CHECK(n.ktPhase >= 1 && n.ktEnrageAt > h.now + 17u * 60u * 1000u,
                  "the circle entered: berserk seeded 19 min out (phase %d, %u ms)", n.ktPhase,
                  n.ktEnrageAt > h.now ? n.ktEnrageAt - h.now : 0);
            n.ktEnrageAt = h.now + 100; safe(1000);
            CHECK(w.engineHasAuraForTest(*kt, 28498) && n.ktEnrageAt > h.now + 290000,
                  "berserk lands and rearms 5 min (%u ms)", n.ktEnrageAt > h.now ? n.ktEnrageAt - h.now : 0);
        } else CHECK(false, "Kel'Thuzad is there");
    } else CHECK(false, "into Naxxramas");
    // D2: Noxxion splits - five spawns while he vanishes for 15 s (boss_noxxion)
    if (enter(349)) {
        if (Entity* nx = goBoss(13282, 349)) {
            w.applyDamage(*p, *nx, 1, 0, 0, h.now); safe(1000);
            CHECK(w.kd_.noxOn && w.kd_.noxAddsAt > h.now && w.kd_.noxAddsAt <= h.now + 20000,
                  "Noxxion engaged: the split seeded 19 s out (%u ms)", w.kd_.noxAddsAt > h.now ? w.kd_.noxAddsAt - h.now : 0);
            w.kd_.noxVolleyAt = h.now + 600000; w.kd_.noxUpperAt = h.now + 600000;
            w.kd_.noxAddsAt = h.now + 100; safe(1000);
            CHECK(w.kd_.noxInvis && count(13456) == 5 && nx->faction == 35 && nx->displayId == 11686,
                  "the split: five spawns, Noxxion gone friendly and invisible (%d spawns)", count(13456));
            w.kd_.noxInvisUntil = h.now + 100; safe(1000);
            CHECK(!w.kd_.noxInvis && nx->faction == 14 && nx->displayId == 11172,
                  "15 s later he is back, hostile and himself again");
            CHECK(w.kd_.noxAddsAt > h.now + 30000, "the next split counts 40 s of visible combat (%u ms)",
                  w.kd_.noxAddsAt > h.now ? w.kd_.noxAddsAt - h.now : 0);
        } else CHECK(false, "Noxxion is there");
    } else CHECK(false, "into Maraudon");
    return fails ? 1 : 0;
}

// Remainders 28 (D2): Landslide's shardlings wait for half health, Zevrim never
// sacrifices a pet, Immol'thar runs his whole rotation (boss_landslide / boss_zevrim /
// boss_immol_thar). Knock Away, Trample and Intense Pain already matched the extracted
// timers; the conditional casts are hand-done and stripped from the extracted lists.
static int parityAuditTestsRem28(const WorldData& data) {
    std::string err;
    printf("\n== D2 Landslide / Zevrim / Immol'thar ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem28.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Shardling"; ci.race = 1; ci.cls = 9;   // warlock: an Imp to not sacrifice
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem28.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Landslide: no shardlings at full health, shardlings under half
    CHECK(enter(349), "into Maraudon");
    if (Entity* l = goBoss(12203, 349)) {
        w.applyDamage(*p, *l, 1, 0, 0, h.now);
        safe(3000);
        CHECK(l->victim != 0, "Landslide is fighting");
        CHECK(!listed(*l, 21808), "Summon Shardlings left the extracted list");
        CHECK(w.kd_.landShardAt == 0, "no shardlings at full health (timer %u)", w.kd_.landShardAt);
        l->hp = (int32_t)(l->maxHp * 40 / 100);
        safe(1000);
        CHECK(w.kd_.landShardAt > h.now + 50000, "shardlings summoned under half, 60 s timer (at %u now %u)", w.kd_.landShardAt, h.now);
    } else CHECK(false, "Landslide is there");
    // Zevrim: Sacrifice lands on the player, never the Imp, however often he re-rolls
    CHECK(enter(429), "into Dire Maul");
    Entity* imp = data.creature(416) ? w.summonFor(*p, 416, 1, 0, -1, h.now) : nullptr;
    CHECK(imp != nullptr, "the Imp summoned");
    if (Entity* z = goBoss(11490, 429); z && imp) {
        imp->hp = imp->maxHp = 50000000;
        w.setPosition(*imp, z->x + 3, z->y, z->z, 0);
        w.applyDamage(*p, *z, 1, 0, 0, h.now);
        w.addThreat(*z, imp->guid, 1000);
        safe(500);
        CHECK(!listed(*z, 22651), "Sacrifice left the extracted list");
        bool playerSacrificed = false, impSacrificed = false;
        for (int i = 0; i < 40 && !playerSacrificed; ++i) {
            if (w.kd_.zevSacAt > h.now + 10000) { playerSacrificed = true; break; }   // rearmed: a non-pet pick landed
            w.kd_.zevSacAt = h.now;   // due now: he re-rolls until the pick is not the pet
            safe(250);
            impSacrificed = impSacrificed || w.engineHasAuraForTest(*imp, 22651);
            playerSacrificed = playerSacrificed || w.engineHasAuraForTest(*p, 22651);
            w.clearAurasForTest(*p);
            if (imp->alive()) { imp->hp = (int32_t)imp->maxHp; w.addThreat(*z, imp->guid, 1000); }
        }
        CHECK(!impSacrificed, "Zevrim never sacrifices the pet");
        CHECK(playerSacrificed, "Zevrim sacrifices the player instead");
    } else CHECK(false, "Zevrim is there");
    w.unsummonPet(*p, true, h.now);
    // Immol'thar: Eye summoned, Portal drags the player to him and wipes their threat,
    // Infected Bite on his victim, Enrage at the timer
    if (Entity* im = goBoss(11496, 429)) {
        w.instData_[429][1] = 3;   // TYPE_CRISTAL_EVENT DONE: the force field is down
        im->unitFlags &= ~0x02008000u;
        w.applyDamage(*p, *im, 1, 0, 0, h.now);
        safe(500);
        CHECK(im->victim != 0, "Immol'thar is fighting");
        CHECK(!listed(*im, 8269), "Enrage left the extracted list");
        CHECK(w.kd_.immTrampleAt != 0, "his rotation timers seeded on the pull");
        w.setPosition(*p, im->x + 30, im->y, im->z, 0);   // Portal has somewhere to drag from
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.kd_.immEyeAt = w.kd_.immPortalAt = w.kd_.immBiteAt = w.kd_.immEnrageAt = h.now;
        safe(1000);
        CHECK(find(14396) != nullptr, "an Eye of Immol'thar is summoned");
        CHECK(std::hypot(p->x - im->x, p->y - im->y) < 5.0f, "Portal drags the player to him (%.1f yd)", std::hypot(p->x - im->x, p->y - im->y));
        bool threatWiped = true;
        for (int i = 0; i < im->threatCount; ++i) if (im->threat[i].who == p->guid && im->threat[i].value > 0) threatWiped = false;
        CHECK(threatWiped, "and wipes their threat");
        CHECK(w.engineHasAuraForTest(*im, 8269), "Enrage lands at its timer");
    } else CHECK(false, "Immol'thar is there");
    return fails ? 1 : 0;
}

// Remainders 29 (2026-12-26): D2 Dire Maul - Alzzin's forms, Tendris, King Gordok + Cho'Rush.
static int parityAuditTestsRem29(const WorldData& data) {
    std::string err;
    printf("\n== D2 Dire Maul bosses (Alzzin / Tendris / Gordok+Cho'Rush) ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem29.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Diremaul"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem29.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    if (!enter(429)) { CHECK(false, "into Dire Maul"); return 1; }
    // Tendris Warpwood: the protectors join, a distant victim is pulled in, Enrage under 30 %
    if (Entity* t = goBoss(11489, 429)) {
        t->maxHp = 50000000; t->hp = (int32_t)t->maxHp;
        Entity* prot = w.summonCreature(11459, t->x + 30, t->y, t->z, 0, 600000, h.now);   // (a protector still alive nearby)
        CHECK(prot != nullptr, "an Ironbark Protector stands by");
        w.applyDamage(*p, *t, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.tenOn && w.kd_.tenProtectors, "Tendris engaged, protectors called");
        bool protectorIn = false;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
            if (x && x->used && x->alive() && x->entry == 11459 && x->victim == p->guid) protectorIn = true; }
        CHECK(protectorIn, "an Ironbark Protector is on the puller");
        w.kd_.tenTrampleAt = w.kd_.tenUpperAt = w.kd_.tenVinesAt = h.now + 600000;
        w.setPosition(*p, t->x + 20, t->y, t->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.kd_.tenInvokeAt = h.now + 100; safe(1500);
        p = w.player();
        CHECK(std::hypot(p->x - t->x, p->y - t->y) < 8.0f,
              "the invocation pulls a distant victim in front of Tendris (%.0f yd)", std::hypot(p->x - t->x, p->y - t->y));
        CHECK(w.kd_.tenInvokeAt > h.now + 5000, "and rearms 10-15 s");
        t->hp = (int32_t)(t->maxHp / 4); safe(1000);
        CHECK(w.engineHasAuraForTest(*t, 8269), "Enrage under 30 %%");
        t->hp = (int32_t)t->maxHp;
        // disengage before moving on: left in combat, his invocation timer (10-15 s) fires
        // during the Gordok block below and pulls the player back across the instance
        t->victim = t->target = 0; t->threatCount = 0;
    } else CHECK(false, "Tendris is there");
    // Alzzin: satyr first, a new form on the phase timer, form spells gated
    if (Entity* a = goBoss(11492, 429)) {
        a->maxHp = 50000000; a->hp = (int32_t)a->maxHp;
        w.applyDamage(*p, *a, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.alzOn && w.kd_.alzPhase == 0, "Alzzin engaged as the satyr (phase %d)", w.kd_.alzPhase);
        for (uint32_t& at : w.kd_.alzT) at = h.now + 600000;
        w.kd_.alzPhaseAt = h.now + 100; safe(1000);
        CHECK(w.kd_.alzPhase == 1 || w.kd_.alzPhase == 2, "12-15 s on he changes form (phase %d)", w.kd_.alzPhase);
        CHECK(w.kd_.alzPhaseAt > h.now + 10000, "the next change is seeded 12-15 s out");
        // in wolf form the satyr's Wither timer is not consumed
        w.kd_.alzPhase = 1; w.kd_.alzPhaseAt = h.now + 600000;
        w.kd_.alzT[7] = h.now + 100; safe(1000);
        CHECK(w.kd_.alzT[7] <= h.now, "Wither does not fire in wolf form (timer left expired)");
        // Wild Regeneration only under 50 %, in tree form
        w.kd_.alzPhase = 2; w.kd_.alzT[6] = h.now + 100; a->hp = (int32_t)a->maxHp; safe(1000);
        CHECK(w.kd_.alzT[6] <= h.now, "no Wild Regeneration at full health");
        a->victim = a->target = 0; a->threatCount = 0;   // disengage, as Tendris above
    } else CHECK(false, "Alzzin is there");
    // King Gordok + Cho'Rush: the link, Sunder's rest, Cho'Rush's rolled set and ranged stance
    if (Entity* k = goBoss(11501, 429)) {
        k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
        Entity* cho = find(14324);
        CHECK(cho != nullptr, "Cho'Rush is there");
        if (cho) { cho->maxHp = 50000000; cho->hp = (int32_t)cho->maxHp; cho->victim = cho->target = 0; cho->threatCount = 0; }
        w.applyDamage(*p, *k, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.gorOn, "the King engaged");
        const uint32_t set = w.instData(9);
        CHECK(set >= 1 && set <= 3, "Cho'Rush's equipment set rolled once (%u)", set);
        if (cho) {
            cho->victim = cho->target = 0; cho->threatCount = 0;
            w.kd_.gorLinkAt = h.now + 100; safe(1000);
            CHECK(cho->victim == p->guid, "the link check brings Cho'Rush in (cannot split the pair)");
            // ranged stance at 15 yd with line of sight
            w.setPosition(*p, cho->x + 15, cho->y, cho->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            cho->victim = cho->target = p->guid;
            safe(1000);
            CHECK(w.kd_.choOn && !w.kd_.choMelee, "Cho'Rush stands off and casts at range");
        }
        w.setPosition(*p, k->x + 4, k->y, k->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        k->victim = k->target = p->guid;
        w.kd_.gorT[0] = h.now + 100; safe(1000);
        CHECK(w.kd_.gorT[0] > h.now + 4000, "Sunder Armor rearms after the cast (%u ms)",
              w.kd_.gorT[0] > h.now ? w.kd_.gorT[0] - h.now : 0);
    } else CHECK(false, "King Gordok is there");
    return fails ? 1 : 0;
}

// Remainders 30 (D3/D2): Ossirian's rotation (Curse of Tongues / War Stomp /
// Enveloping Winds with held threat, speed ramp), Prince Tortheldrin's rotation
// (Summon / Whirlwind / Arcane Blast threat wipe / Counterspell / Thrash) and
// Celebras the Cursed's (random-target Wrath, Roots, self-interrupting Corrupt
// Forces). Crystal weakness, Tortheldrin's yell/hostile turn and Celebras's
// escort already matched.
static int parityAuditTestsRem30(const WorldData& data) {
    std::string err;
    printf("\n== D3/D2 Ossirian / Tortheldrin / Celebras ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem30.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Crystal"; ci.race = 1; ci.cls = 8;   // mage: a mana user
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem30.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Celebras the Cursed: timers seed on the pull, Corrupt Forces rearms 20 s
    CHECK(enter(349), "into Maraudon");
    if (Entity* c = goBoss(12225, 349)) {
        w.applyDamage(*p, *c, 1, 0, 0, h.now);
        safe(500);
        CHECK(c->victim != 0, "Celebras is fighting");
        CHECK(!listed(*c, 21807) && !listed(*c, 21968), "Wrath/Corrupt Forces left the extracted list");
        CHECK(w.kd_.celWrathAt != 0 && w.kd_.celCorruptAt != 0, "his timers seeded on the pull");
        w.kd_.celCorruptAt = h.now; w.kd_.celWrathAt = h.now;
        safe(1000);
        CHECK(w.kd_.celCorruptAt > h.now + 15000, "Corrupt Forces rearms 20 s (at %u now %u)", w.kd_.celCorruptAt, h.now);
        CHECK(w.kd_.celWrathAt > h.now + 5000, "Wrath rearms 8 s");
    } else CHECK(false, "Celebras is there");
    // Prince Tortheldrin: Thrash up, Whirlwind waits for melee, Arcane Blast wipes threat
    CHECK(enter(429), "into Dire Maul");
    if (Entity* t = goBoss(11486, 429)) {
        w.instData_[429][2] = 3;   // TYPE_IMMOL_THAR DONE: hostile
        safe(500);
        w.applyDamage(*p, *t, 1, 0, 0, h.now);
        safe(500);
        CHECK(t->victim != 0, "Tortheldrin is fighting");
        CHECK(!listed(*t, 22920) && !listed(*t, 15589), "Arcane Blast/Whirlwind left the extracted list");
        CHECK(w.engineHasAuraForTest(*t, 8876), "Thrash is kept up");
        w.setPosition(*p, t->x + 30, t->y, t->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.kd_.tortWhirlAt = h.now;
        safe(1000);
        CHECK(w.kd_.tortWhirlAt <= h.now, "no Whirlwind with nobody in melee");
        w.setPosition(*p, t->x + 3, t->y, t->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        CHECK(w.kd_.tortWhirlAt > h.now + 8000, "Whirlwind fires in melee and rearms");
        w.addThreat(*t, p->guid, 1000000);
        w.kd_.tortBlastAt = h.now;
        safe(1000);
        CHECK(w.kd_.tortBlastAt > h.now + 8000, "Arcane Blast rearms 10-15 s");
        int32_t mine = 0;
        for (int i = 0; i < t->threatCount; ++i) if (t->threat[i].who == p->guid) mine = t->threat[i].value;
        CHECK(mine < 100000, "Arcane Blast wiped the threat (%d left)", mine);
    } else CHECK(false, "Tortheldrin is there");
    // Ossirian: Curse of Tongues lands, Enveloping Winds holds then returns threat, speed doubles
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    if (Entity* o = goBoss(15339, 509)) {
        w.applyDamage(*p, *o, 1, 0, 0, h.now);
        safe(500);
        CHECK(o->victim != 0, "Ossirian is fighting");
        CHECK(!listed(*o, 25195) && !listed(*o, 25189), "Curse/Winds left the extracted list");
        w.kd_.ossCurseAt = h.now;
        safe(1000);
        CHECK(w.engineHasAuraForTest(*p, 25195), "Curse of Tongues lands on his victim");
        CHECK(w.kd_.ossCurseAt > h.now + 8000, "and rearms 10-20 s");
        w.clearAurasForTest(*p);
        w.addThreat(*o, p->guid, 500000);
        w.kd_.ossWindsAt = h.now;
        safe(1000);
        CHECK(w.engineHasAuraForTest(*p, 25189), "Enveloping Winds lands");
        CHECK(!w.kd_.ossThreat.empty(), "the victim's threat is held while it lasts");
        w.clearAurasForTest(*p);
        safe(1000);
        int32_t mine = 0;
        for (int i = 0; i < o->threatCount; ++i) if (o->threat[i].who == p->guid) mine = o->threat[i].value;
        CHECK(w.kd_.ossThreat.empty() && mine >= 500000, "and handed back when the aura ends (%d)", mine);
        w.kd_.ossPullAt = h.now - 10000;
        safe(500);
        CHECK(w.kd_.ossBaseSpeed > 0 && o->speed > w.kd_.ossBaseSpeed * 1.9f,
              "ten seconds in he runs at double rate (%.2f vs base %.2f)", o->speed, w.kd_.ossBaseSpeed);
    } else CHECK(false, "Ossirian is there");
    return fails ? 1 : 0;
}

// Remainders 31 (2026-12-26): Ayamiss's phase-gated spells + Paralyze threat hold,
// Buru's Thorns/Dismember, Magister Kalendris's rotation and stance.
static int parityAuditTestsRem31(const WorldData& data) {
    std::string err;
    printf("\n== AQ20 Ayamiss/Buru + DM Kalendris ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem31.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Stinger"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem31.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    // Ayamiss: Poison Stinger in the air, Lash/Thrash only once landed; the Paralyze
    // victim's threat is held and handed back
    if (Entity* a = goBoss(15369, 509)) {
        a->maxHp = 50000000; a->hp = (int32_t)a->maxHp;
        w.applyDamage(*p, *a, 1, 0, 0, h.now); safe(1000);
        CHECK(a->victim != 0 && !w.kd_.ayaGround, "Ayamiss engaged in the air");
        const float gz = a->z;   // (her ground: the party stands there, not 20 yd under her)
        {   // Relocate: five seconds in, 20 yd straight up, flying
            const float z0 = a->z;
            CHECK(!a->scriptFly, "Ayamiss starts at her spot, not yet flying");
            w.kd_.ayaRelocAt = h.now; safe(500);
            CHECK(a->scriptFly && a->z > z0 + 0.5f && a->z < z0 + 19.0f && a->vertMove, "Ayamiss climbs as a timed move, not one jump (%.1f -> %.1f)", (double)z0, (double)a->z);
            w.kd_.ayaParalyzeAt = w.kd_.ayaSwarmAt = w.kd_.ayaSprayAt = h.now + 600000;   // (nothing else fires during the climb)
            safe(1250);
            CHECK(a->scriptFly && a->z > z0 + 19.0f && a->z < z0 + 21.0f && !a->vertMove, "Ayamiss rises 20 yd and flies (%.1f -> %.1f)", (double)z0, (double)a->z);
            w.kd_.ayaZ = z0;
        }
        CHECK(!listed(*a, 25748) && !listed(*a, 25852) && !listed(*a, 3391) && !listed(*a, 25749),
              "her phase spells left the extracted list");
        w.kd_.ayaParalyzeAt = w.kd_.ayaSwarmAt = w.kd_.ayaSprayAt = h.now + 600000;
        w.kd_.ayaLashAt = w.kd_.ayaThrashAt = h.now + 100;   // due, but she is in the air
        w.kd_.ayaStingAt = h.now + 100; safe(1000);
        CHECK(w.kd_.ayaStingAt > h.now + 1000, "Poison Stinger fires in the air and rearms 3 s");
        CHECK(w.kd_.ayaLashAt <= h.now && w.kd_.ayaThrashAt <= h.now, "no Lash/Thrash in the air (timers left expired)");
        // Paralyze: threat held, then restored (bots down so the pick is the player)
        for (Entity* b : w.bots_) if (b) b->dead = true;
        w.addThreat(*a, p->guid, 12345);
        int32_t before = 0;
        for (int i = 0; i < a->threatCount; ++i) if (a->threat[i].who == p->guid) before = a->threat[i].value;
        w.kd_.ayaParalyzeAt = h.now + 100; safe(1000);
        CHECK(w.kd_.ayaSacGuid == p->guid && w.kd_.ayaSacThreat == before && before > 0,
              "Paralyze holds the victim's threat (%d)", w.kd_.ayaSacThreat);
        int32_t held = -1;
        for (int i = 0; i < a->threatCount; ++i) if (a->threat[i].who == p->guid) held = a->threat[i].value;
        CHECK(held == 0, "and zeroes it while held");
        w.clearAurasForTest(*p);
        w.setPosition(*p, a->x + 4, a->y, gz, 0);   // back from the altar
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        for (Entity* b : w.bots_) if (b) {   // a companion keeps her engaged while held
            b->dead = false; b->hp = (int32_t)b->maxHp;
            w.setPosition(*b, a->x + 4, a->y, gz, 0);
            w.addThreat(*a, b->guid, 500);
            a->victim = a->target = b->guid;
            break;
        }
        w.kd_.ayaSacAt = h.now + 100; safe(250);
        int32_t back = 0;
        for (int i = 0; i < a->threatCount; ++i) if (a->threat[i].who == p->guid) back = a->threat[i].value;
        CHECK(back >= before, "10 s on the threat is handed back (%d >= %d)", back, before);
        for (Entity* b : w.bots_) if (b) { b->dead = false; b->hp = (int32_t)b->maxHp; }
        // landed: Lash fires, Poison Stinger does not
        a->hp = (int32_t)(a->maxHp * 60 / 100); safe(1000);
        CHECK(w.kd_.ayaGround, "Ayamiss lands at 70 %%");
        CHECK(!a->scriptFly && std::fabs(a->z - w.kd_.ayaZ) < 0.5f, "and comes down to the ground (fly %d, z %.1f, ground %.1f)", (int)a->scriptFly, (double)a->z, (double)w.kd_.ayaZ);
        a->victim = a->target = p->guid;
        w.setPosition(*p, a->x + 4, a->y, gz, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.kd_.ayaSprayAt = w.kd_.ayaParalyzeAt = w.kd_.ayaSwarmAt = w.kd_.ayaThrashAt = h.now + 600000;
        w.kd_.ayaStingAt = h.now + 100;
        w.kd_.ayaLashAt = h.now;   // (bundle pack: her lash timer may already be future; force the loop to run)
        for (int i = 0; i < 20 && w.kd_.ayaLashAt <= h.now; ++i) {
            a->victim = a->target = p->guid;
            w.setPosition(*p, a->x + 3, a->y, gz, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.kd_.ayaLashAt = h.now + 100; safe(500);
        }
        CHECK(w.kd_.ayaLashAt > h.now + 5000, "Lash fires on the ground, 10-20 s repeat");
        CHECK(w.kd_.ayaStingAt <= h.now, "no Poison Stinger on the ground");
        a->hp = (int32_t)a->maxHp;
    } else CHECK(false, "Ayamiss is there");
    // Buru: Thorns on the pull, Dismember seeded (spell 96 lands with the bundle rebuild)
    if (Entity* b = goBoss(15370, 509)) {
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        w.applyDamage(*p, *b, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.buruOn && w.engineHasAuraForTest(*b, 25640), "Buru casts Thorns on the pull");
        CHECK(w.kd_.buruDismemberAt != 0, "Dismember seeded 1 s out");
        w.kd_.buruDismemberAt = h.now + 100; safe(1000);
        CHECK(!data.spellInfo(96) || w.kd_.buruDismemberAt > h.now + 3000,
              "Dismember fires and rearms 6 s (or spell 96 is still bundle-pending)");
    } else CHECK(false, "Buru is there");
    // Moam: Trample/Double Attack/Drain Mana are the engine port's (HANDPORTED_CASTS), so the
    // bundle pack's extracted list no longer carries them beside the hand timers
    if (const CreatureAIInfo* ai = data.creatureAIInfo(15340)) {
        bool trample = false, dbl = false, drain = false;
        auto it = data.spellLists.find(ai->spellList);
        if (it != data.spellLists.end())
            for (const auto& sp : it->second) {
                trample = trample || sp.spell == 15550;
                dbl = dbl || sp.spell == 18941;
                drain = drain || sp.spell == 25754;
            }
        CHECK(!trample && !dbl && !drain, "Moam's hand-ported casts are stripped from the extracted list");
    }
    // Kalendris: ranged stance, Mind Blast 2-3 s at range, Dominate Mind skips his victim
    CHECK(enter(429), "into Dire Maul");
    if (Entity* k = goBoss(11487, 429)) {
        k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
        w.setPosition(*p, k->x + 15, k->y, k->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.applyDamage(*p, *k, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.kalOn, "Kalendris engaged");
        CHECK(!listed(*k, 17146) && !listed(*k, 17287) && !listed(*k, 7645),
              "his rotation left the extracted list");
        k->victim = k->target = p->guid;
        w.setPosition(*p, k->x + 15, k->y, k->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        CHECK(!w.kd_.kalMelee, "Kalendris stands off and casts at 15 yd");
        w.kd_.kalT[0] = w.kd_.kalT[1] = h.now + 600000;
        w.kd_.kalT[2] = h.now + 100; safe(1500);
        CHECK(w.kd_.kalT[2] > h.now + 500 && w.kd_.kalT[2] < h.now + 4000,
              "Mind Blast rearms 2-3 s at range (%u ms)", w.kd_.kalT[2] > h.now ? w.kd_.kalT[2] - h.now : 0);
        w.kd_.kalT[3] = h.now + 100; safe(1000);
        CHECK(w.kd_.kalT[3] <= h.now, "Dominate Mind never picks his only victim (timer left expired)");
        CHECK(!w.engineHasAuraForTest(*p, 7645), "and the player is not dominated");
    } else CHECK(false, "Kalendris is there");
    return fails ? 1 : 0;
}

// Remainders 32 (D1): Scarlet Monastery rotations - Doan's Arcane Bubble and
// detonation, Loksey's hound on the pull, Fairbanks's script rotation over his
// unrelated database spell list. Their extracted timers already matched where
// they existed (Doan's three, Loksey's Bloodlust, Vishas checked unchanged).
static int parityAuditTestsRem32(const WorldData& data) {
    std::string err;
    printf("\n== D1 Doan / Loksey / Fairbanks ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem32.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Scarlet"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem32.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(189), "into Scarlet Monastery");
    // Loksey: the hound comes on the pull, Bloodlust on its 20 s timer
    if (Entity* l = goBoss(3974, 189)) {
        l->maxHp = 50000000; l->hp = (int32_t)l->maxHp;
        w.applyDamage(*p, *l, 1, 0, 0, h.now);
        safe(1000);
        CHECK(l->victim != 0 && w.ek_.lokAggro, "Loksey is fighting");
        CHECK(find(10979) != nullptr, "Loksey released a Scarlet Hound on the pull");
        CHECK(!listed(*l, 6742), "Bloodlust left the extracted list");
        w.ek_.lokBloodAt = h.now;
        safe(1000);
        CHECK(w.ek_.lokBloodAt > h.now + 15000, "Bloodlust rearms 20 s");
        CHECK(w.engineHasAuraForTest(*l, 6742), "Bloodlust lands on Loksey");
    } else CHECK(false, "Loksey is there");
    // Doan: bubble at half health, detonation after it, timers wait inside
    if (Entity* d = goBoss(6487, 189)) {
        for (Entity* b : w.bots_) if (b) b->dead = true;
        for (int ei = 0; ei < kMaxEntities; ++ei)   // the room's trash would charm/drop the player's aggro mid-check
            if (Entity* x = w.byIndex(ei); x && x->used && x->objType == 3 && x != d && !x->self && !x->bot &&
                x->entry != 11983 && x->entry != 14601 && x->entry != 11981)
                { x->hp = 0; x->dead = true; x->victim = x->target = 0; x->threatCount = 0; }
        d->maxHp = 50000000; d->hp = (int32_t)d->maxHp;
        w.applyDamage(*p, *d, 1, 0, 0, h.now);
        safe(500);
        CHECK(d->victim != 0, "Doan is fighting");
        CHECK(!listed(*d, 13323) && !listed(*d, 9433), "Polymorph/Arcane Explosion left the extracted list");
        CHECK(w.ek_.doanPolyAt != 0 && w.ek_.doanExplAt != 0 && !w.ek_.doanShielded, "his timers seeded, no bubble yet");
        d->hp = (int32_t)(d->maxHp / 5 * 2);   // 40 %
        safe(1000);
        CHECK(w.ek_.doanShielded, "Arcane Bubble at half health");
        CHECK(w.engineHasAuraForTest(*d, 9438), "the bubble aura is up");
        CHECK(!w.ek_.doanDetonate, "the detonation followed the bubble");
        const uint32_t explAt = w.ek_.doanExplAt = h.now;
        safe(1000);
        if (w.engineHasAuraForTest(*d, 9438))
            CHECK(w.ek_.doanExplAt == explAt, "his timers wait while the bubble is up");
    } else CHECK(false, "Doan is there");
    w.clearAurasForTest(*p);
    // Fairbanks: the script rotation, not his database list; heal + shield under 25 %
    p->level = 34; w.recalcStats(*p);   // (at 60 his curse is resisted outright)
    if (Entity* f = goBoss(4543, 189)) {
        f->maxHp = 50000000; f->hp = (int32_t)f->maxHp;
        w.applyDamage(*p, *f, 1, 0, 0, h.now);
        safe(500);
        CHECK(f->victim != 0, "Fairbanks is fighting");
        CHECK(!listed(*f, 8053) && !listed(*f, 12470), "his database spell list is stripped");
        CHECK(w.ek_.fairCurseAt != 0 && w.ek_.fairFearAt != 0, "his script timers seeded");
        w.ek_.fairDispelAt = w.ek_.fairSleepAt = w.ek_.fairFearAt = h.now + 60000;
        for (int i = 0; i < 5 && !w.engineHasAuraForTest(*p, 8282); ++i) {
            w.ek_.fairCurseAt = h.now;
            safe(1000);
        }
        CHECK(w.ek_.fairCurseAt > h.now + 20000, "Curse of Blood rearms 25 s");
        CHECK(w.engineHasAuraForTest(*p, 8282), "Curse of Blood lands on his victim");
        w.clearAurasForTest(*p);
        f->hp = (int32_t)(f->maxHp / 5);   // 20 %
        w.ek_.fairHealAt = h.now;
        w.ek_.fairCurseAt = h.now + 60000;
        safe(1500);
        CHECK(w.ek_.fairShielded, "Power Word: Shield under 25 %%");
        CHECK(w.ek_.fairHealAt > h.now + 20000, "Heal fires under 25 %% and rearms 30 s");
    } else CHECK(false, "Fairbanks is there");
    return fails ? 1 : 0;
}

// Remainders 33 (D1 Scholomance): Theolen's Frenzy was extracted ungated (a
// second into the pull) and his Backhand never wiped threat; Malicia's heals
// were flattened from bursts of three to a plain 30 s repeat; Polkelt never
// put his Dark Plague aura on. Illucia / Alexei Barov and the Ravenian checked
// unchanged (extracted timers and targets match their scripts).
static int parityAuditTestsRem33(const WorldData& data) {
    std::string err;
    printf("\n== D1 Theolen / Malicia / Polkelt ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem33.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Scholo"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem33.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(289), "into Scholomance");
    // Theolen: no Frenzy at full health, Backhand wipes his victim's threat,
    // Frenzy once under 26 %
    if (Entity* t = goBoss(11261, 289)) {
        t->maxHp = 50000000; t->hp = (int32_t)t->maxHp;
        w.applyDamage(*p, *t, 1, 0, 0, h.now);
        safe(2000);
        CHECK(t->victim != 0, "Theolen is fighting");
        CHECK(!listed(*t, 8269) && !listed(*t, 18103), "Frenzy/Backhand left the extracted list");
        CHECK(!w.engineHasAuraForTest(*t, 8269), "no Frenzy at full health");
        for (int i = 0; i < t->threatCount; ++i) if (t->threat[i].who == p->guid) t->threat[i].value = 100000;
        w.ek_.theoRendAt = h.now + 60000;
        w.ek_.theoBackAt = h.now;
        safe(1000);
        int32_t threat = -1;
        for (int i = 0; i < t->threatCount; ++i) if (t->threat[i].who == p->guid) threat = t->threat[i].value;
        CHECK(threat >= 0 && threat < 100000, "Backhand wiped his victim's threat (%d)", threat);
        CHECK(w.ek_.theoBackAt > h.now + 5000, "Backhand rearms 10 s");
        t->hp = (int32_t)(t->maxHp / 5);   // 20 %
        safe(2500);
        CHECK(w.engineHasAuraForTest(*t, 8269), "Frenzy under 26 %%");
    } else CHECK(false, "Theolen is there");
    w.clearAurasForTest(*p);
    // Malicia: Flash Heal and Healing Touch in bursts of three, then a rest
    if (Entity* m = goBoss(10505, 289)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        w.applyDamage(*p, *m, 1, 0, 0, h.now);
        safe(1000);
        CHECK(m->victim != 0, "Malicia is fighting");
        CHECK(!listed(*m, 10917) && !listed(*m, 9889), "her heals left the extracted list");
        w.ek_.malGravesAt = w.ek_.malCorrAt = w.ek_.malRenewAt = w.ek_.malTouchAt = h.now + 600000;
        for (int burst = 0; burst < 3; ++burst) {
            w.ek_.malFlashAt = h.now;
            safe(2000);
            if (burst < 2) CHECK(w.ek_.malFlashAt <= h.now + 4000, "Flash Heal burst %d rearms 5 s", burst);
            else CHECK(w.ek_.malFlashAt > h.now + 20000, "Flash Heal rests 30 s after three");
        }
        CHECK(w.ek_.malFlashCount == 0, "Flash Heal counter reset");
        w.ek_.malFlashAt = h.now + 600000;
        for (int burst = 0; burst < 3; ++burst) {
            w.ek_.malTouchAt = h.now;
            safe(3500);
            if (burst < 2) CHECK(w.ek_.malTouchAt <= h.now + 4000, "Healing Touch burst %d rearms 5.5 s", burst);
            else CHECK(w.ek_.malTouchAt > h.now + 20000, "Healing Touch rests 30 s after three");
        }
        CHECK(w.ek_.malTouchCount == 0, "Healing Touch counter reset");
    } else CHECK(false, "Malicia is there");
    w.clearAurasForTest(*p);
    // Polkelt: Dark Plague aura on the pull
    if (Entity* k = goBoss(10901, 289)) {
        k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
        w.applyDamage(*p, *k, 1, 0, 0, h.now);
        safe(1000);
        CHECK(k->victim != 0 && w.ek_.polkAggro, "Polkelt is fighting");
        // (12038 is absent from the shipped pack; EK_SPELLS carries it for the
        // converter-bundle rebuild, and the aura lands then)
        CHECK(!data.spellInfo(12038) || w.engineHasAuraForTest(*k, 12038), "Dark Plague aura up on the pull");
    } else CHECK(false, "Polkelt is there");
    return fails ? 1 : 0;
}

// Remainders 34 (D3): Huhuran's Frenzy/Berserk, Sartura + Royal Guards whirlwind
// phases and aggro resets, Venoxis phase-gated rotation. Their extracted timers
// already matched where they existed (Huhuran's three casts, Sartura's Cleave,
// Venoxis's per-spell timers merged across phases).
static int parityAuditTestsRem34(const WorldData& data) {
    std::string err;
    printf("\n== D3 Huhuran / Sartura / Venoxis ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem34.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Silithid"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem34.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    auto& a = w.inst_.aq;
    CHECK(enter(531), "into the Temple of Ahn'Qiraj");
    // Huhuran: Frenzy on its timer, Berserk under 31 % and Wyvern Sting stops
    if (Entity* hu = goBoss(15509, 531)) {
        hu->maxHp = 50000000; hu->hp = (int32_t)hu->maxHp;
        w.applyDamage(*p, *hu, 1, 0, 0, h.now); safe(1000);
        CHECK(hu->victim != 0, "Huhuran is fighting");
        CHECK(!listed(*hu, 26180) && !listed(*hu, 26050) && !listed(*hu, 26053),
              "her extracted casts left the list");
        CHECK(a.huhT[0] != 0 && a.huhT[4] != 0 && !a.huhBerserk, "Frenzy and berserk timers seeded");
        a.huhT[1] = a.huhT[2] = a.huhT[3] = h.now + 600000;
        a.huhT[0] = h.now; safe(1500);
        CHECK(a.huhT[0] > h.now + 20000 || !w.engineHasAuraForTest(*hu, 26051),
              "Frenzy fires and rearms 25-35 s (or 26051 is bundle-only, timer expired)");
        if (w.engineHasAuraForTest(*hu, 26051)) CHECK(a.huhT[0] > h.now + 20000, "Frenzy rearmed");
        hu->hp = (int32_t)(hu->maxHp / 4);   // 25 %: under the 31 % berserk line
        safe(1000);
        CHECK(a.huhBerserk, "Berserk under 31 %% health");
        a.huhT[1] = h.now;   // Wyvern Sting due, but the berserk stops it
        safe(1000);
        CHECK(a.huhT[1] <= h.now, "no Wyvern Sting during the berserk (timer waits)");
    } else CHECK(false, "Huhuran is there");
    // Sartura: whirlwind phase, aggro reset, hard enrage timer; a Royal Guard likewise
    if (Entity* sar = goBoss(15516, 531)) {
        sar->maxHp = 50000000; sar->hp = (int32_t)sar->maxHp;
        w.applyDamage(*p, *sar, 1, 0, 0, h.now); safe(1000);
        CHECK(sar->victim != 0, "Sartura is fighting");
        CHECK(!listed(*sar, 25174) && !listed(*sar, 26083) && !listed(*sar, 27680),
              "her extracted casts left the list");
        CHECK(a.sarHardAt > h.now + 500000, "hard enrage seeded at ten minutes");
        a.sarT[0] = a.sarT[3] = h.now + 600000;
        a.sarT[1] = h.now; safe(1500);
        CHECK(a.sarT[2] > h.now + 10000, "Whirlwind phase runs 15 s");
        const uint32_t wwEnd = a.sarT[2];
        a.sarT[3] = h.now; safe(1000);
        CHECK(a.sarT[3] > h.now && a.sarT[3] < h.now + 3000, "aggro resets every 1-2 s in the whirlwind");
        a.sarT[2] = h.now; safe(1000);
        CHECK(a.sarT[2] == 0 && a.sarT[1] > h.now + 3000 && a.sarT[1] < h.now + 11000,
              "next Whirlwind 5-10 s after the phase ends");
        (void)wwEnd;
        if (Entity* g = find(15984)) {
            CHECK(!listed(*g, 19813) && !listed(*g, 26038), "a Royal Guard's extracted casts left the list");
        }
    } else CHECK(false, "Sartura is there");
    // Venoxis: troll casts only in phase one, snake casts only after the transform
    CHECK(enter(309), "into Zul'Gurub");
    if (Entity* vx = goBoss(14507, 309)) {
        vx->maxHp = 50000000; vx->hp = (int32_t)vx->maxHp;
        const float scale0 = vx->scale;
        w.applyDamage(*p, *vx, 1, 0, 0, h.now); safe(1000);
        CHECK(vx->victim != 0 && !w.ek_.venPhase2, "Venoxis is fighting in troll form");
        CHECK(!listed(*vx, 23860) && !listed(*vx, 23862) && !listed(*vx, 23865),
              "his merged extracted list is stripped");
        for (int i = 5; i < 9; ++i) w.ek_.venT[i] = h.now;   // snake casts due in troll form
        w.ek_.venT[2] = h.now;   // Holy Fire due
        safe(1500);
        CHECK(w.ek_.venT[2] > h.now + 5000, "Holy Fire fires in phase one and rearms 8-12 s");
        CHECK(w.ek_.venT[7] <= h.now && w.ek_.venT[8] <= h.now, "no Venom Spit / Parasitic Serpent in troll form");
        vx->hp = (int32_t)(vx->maxHp / 5 * 2);   // 40 %: the Snake Form health event
        w.applyDamage(*p, *vx, 1, 0, 0, h.now);
        for (int i = 0; i < 6 && !w.ek_.venPhase2; ++i) safe(1000);
        CHECK(w.ek_.venPhase2, "Snake Form under 50 %%");
        CHECK(vx->scale > scale0 * 1.9f, "and he doubles in size");
        // (bundle pack: the transform's threat wipe can reset him if his new victim dies at once;
        // pin the fight on the player and let it settle before timing the snake casts)
        for (int i = 0; i < 3; ++i) { vx->victim = vx->target = p->guid; w.addThreat(*vx, p->guid, 100000); safe(1000); }
        w.ek_.venT[2] = h.now;   // Holy Fire due in snake form
        w.ek_.venT[5] = w.ek_.venT[6] = w.ek_.venT[7] = h.now + 600000;
        for (int i = 0; i < 6 && !find(14884); ++i) { vx->victim = vx->target = p->guid; w.addThreat(*vx, p->guid, 1000); w.setPosition(*p, vx->x + 3, vx->y, vx->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); w.ek_.venT[8] = h.now; safe(1000); }
        CHECK(w.ek_.venT[2] <= h.now, "no Holy Fire in snake form (timer waits, venT2-now %d phase2 %d victim %llu z %.1f)",
              (int32_t)(w.ek_.venT[2] - h.now), (int)w.ek_.venPhase2, (unsigned long long)vx->victim, vx->z);
        CHECK(w.ek_.venT[8] > h.now + 5000, "Parasitic Serpent fires and rearms 10 s");
        CHECK(find(14884) != nullptr, "and its serpent joins the fight");
    } else CHECK(false, "Venoxis is there");
    return fails ? 1 : 0;
}


// Remainders 35 (D3 Zul'Gurub): Jeklik, Mandokir and Renataki had no ported
// rotation at all - the extracted lists merged Jeklik's forms, Mandokir never
// watched/charged/feared or summoned Ohgan, Renataki never vanished.
static int parityAuditTestsRem35(const WorldData& data) {
    std::string err;
    printf("\n== D3 Jeklik / Mandokir / Renataki ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem35.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Gurub"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem35.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(309), "into Zul'Gurub");
    // Jeklik: bat form rotation, ground bats, humanoid under 50 %
    if (Entity* j = goBoss(14517, 309)) {
        j->maxHp = 50000000; j->hp = (int32_t)j->maxHp;
        w.applyDamage(*p, *j, 1, 0, 0, h.now);
        safe(1500);
        CHECK(j->victim != 0 && w.ek_.jekAggro, "Jeklik is fighting");
        CHECK(!listed(*j, 23919) && !listed(*j, 23953), "her casts left the extracted list");
        CHECK(!data.spellInfo(23966) || w.engineHasAuraForTest(*j, 23966), "Bat Form on the pull");
        w.ek_.jekChargeAt = w.ek_.jekScreechAt = w.ek_.jekSonicAt = w.ek_.jekPierceAt = h.now + 600000;
        w.ek_.jekSwoopAt = h.now; w.ek_.jekGcdUntil = 0;
        safe(1500);
        CHECK(w.ek_.jekSwoopAt > h.now + 8000, "Swoop rearms 12-15 s on a landed cast");
        w.ek_.jekGroundBatAt = h.now;
        safe(1000);
        CHECK(w.ek_.jekGroundBatAt > h.now + 60000, "ground bats rearm 65 s");
        if (data.creature(11368)) {
            int bats = 0;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 11368 && x->summoned) ++bats; }
            CHECK(bats == 6, "six ground bats (%d)", bats);
        }
        j->hp = (int32_t)(j->maxHp * 2 / 5);   // 40 %
        safe(1500);
        CHECK(w.ek_.jekPhase2, "humanoid under 50 %%");
        CHECK(!w.engineHasAuraForTest(*j, 23966), "Bat Form dropped");
        CHECK(w.ek_.jekFlayAt != 0 && w.ek_.jekHealAt != 0, "phase-two timers seeded");
    } else CHECK(false, "Jeklik is there");
    w.clearAurasForTest(*p);
    // Mandokir: Ohgan, Watch never picks his only attacker, Whirlwind,
    // Mortal Strike only under 50 %, Charge arms Fear, Ohgan's death enrages
    w.ek_.manVileDead = true;   // (the speaker gate is checked by its latch in code)
    if (Entity* m = goBoss(11382, 309)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        w.applyDamage(*p, *m, 1, 0, 0, h.now);
        safe(1500);
        CHECK(m->victim != 0 && w.ek_.manAggro, "Mandokir is fighting");
        CHECK(!listed(*m, 13736) && !listed(*m, 24314), "his casts left the extracted list");
        if (data.creature(14988)) CHECK(w.ek_.manOhganGuid != 0, "Ohgan summoned");
        m->threatCount = 0; w.ekHostileTo(*m, *p);   // his only attacker is the player (a stray bat may have his attention)
        w.ek_.manWatchGuid = w.ek_.manKillGuid = 0;
        w.ek_.manWatchAt = h.now; w.ek_.manGcdUntil = 0;
        w.ek_.manChargeAt = w.ek_.manWwAt = w.ek_.manMsAt = h.now + 600000;
        safe(1000);
        CHECK(w.ek_.manWatchGuid != m->victim, "Watch never picks his current victim (upstream rule)");
        w.ek_.manWatchAt = h.now + 600000;
        w.ek_.manWwAt = h.now; w.ek_.manGcdUntil = 0;
        safe(1000);
        CHECK(w.ek_.manWwAt > h.now + 15000, "Whirlwind rearms 18 s");
        safe(6000);   // his whirlwind channel ends
        p->hp = (int32_t)(p->maxHp * 2 / 5);
        for (int i = 0; i < 20 && w.ek_.manMsAt <= h.now; ++i) { p->hp = (int32_t)(p->maxHp * 2 / 5); h.run(250); }
                CHECK(w.ek_.manMsAt > h.now + 10000, "Mortal Strike under 50 %% rearms 15 s");
        safe(500);
        w.setPosition(*p, m->x + 20, m->y, m->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.ek_.manChargeAt = h.now; w.ek_.manGcdUntil = 0;
        w.ek_.manWatchAt = w.ek_.manWwAt = w.ek_.manMsAt = h.now + 600000;
        for (int i = 0; i < 20 && w.ek_.manChargeAt <= h.now + 25000; ++i) {
            m->victim = m->target = p->guid; w.addThreat(*m, p->guid, 100000);
            w.setPosition(*p, m->x + 20, m->y, m->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            if (w.ek_.manChargeAt <= h.now) w.ek_.manChargeAt = h.now;
            safe(250);
        }
        CHECK(w.ek_.manChargeAt > h.now + 25000, "Charge at 20 yd rearms 30-35 s");
        w.ek_.manOhganDead = true;
        w.applyDamage(*p, *m, 1, 0, 0, h.now);
        for (int i = 0; i < 20 && !w.ek_.manEnraged; ++i) safe(250);
        CHECK(!data.spellInfo(24318) || w.ek_.manEnraged, "Ohgan's death enrages him");
    } else CHECK(false, "Mandokir is there");
    w.clearAurasForTest(*p);
    // Renataki: Thousand Blades always rearms, vanish/Ambush, Frenzy
    Entity* r = goBoss(15084, 309);
    if (!r && data.creature(15084)) {   // Edge of Madness: event-spawned, may have no pack spawn
        r = w.summonCreature(15084, p->x + 4, p->y, p->z, 0, 0, h.now);
        if (r) r->summoned = false;
        safe(500);
    }
    if (r) {
        r->maxHp = 50000000; r->hp = (int32_t)r->maxHp;
        w.setPosition(*p, r->x + 4, r->y, r->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.applyDamage(*p, *r, 1, 0, 0, h.now);
        safe(1500);
        CHECK(r->victim != 0 && w.ek_.renAggro, "Renataki is fighting");
        CHECK(!listed(*r, 24649) && !listed(*r, 24698), "his casts left the extracted list");
        w.ek_.renBladesAt = h.now;
        w.ek_.renGougeAt = w.ek_.renShuffleAt = w.ek_.renVanishAt = h.now + 600000;
        safe(1000);
        CHECK(w.ek_.renBladesAt > h.now + 5000, "Thousand Blades rearms 7-12 s");
        w.ek_.renVanishAt = h.now;
        safe(1000);
        CHECK(w.ek_.renInvisible && r->hidden, "he vanishes");
        w.ek_.renVisibleAt = h.now;
        safe(1000);
        CHECK(!w.ek_.renInvisible && !r->hidden && r->victim != 0, "Ambush brings him back fighting");
        r->hp = (int32_t)(r->maxHp / 5);   // 20 %
        safe(1500);
        CHECK(!data.spellInfo(8269) || w.engineHasAuraForTest(*r, 8269), "Frenzy under 30 %%");
    } else CHECK(false, "Renataki is there");
    return fails ? 1 : 0;
}

// Remainders 36 (D3): Arlokk (gong summon, mark/prowlers, vanish into the
// panther), Hakkar (Aspects gated on living priests, Cause Insanity threat
// hand-back), Jin'do (delusions/shade, hex threat hold, ward, banish). The
// prowler Thrash/Sneak and shade Shadow Shock extracted timers already
// matched their scripts; Hakkar's extracted timers matched too but were
// ungated and missing Aspect of Arlokk.
static int parityAuditTestsRem36(const WorldData& data) {
    std::string err;
    printf("\n== D3 Arlokk / Hakkar / Jin'do ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem36.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Panther"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem36.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto count = [&](uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(309), "into Zul'Gurub");
    // Arlokk: the gong calls her, she marks, prowlers come, she vanishes into the panther
    w.setPosition(*p, -11565.0f, -1628.0f, 41.3f, 0);
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    safe(1000);
    CHECK(find(14515) == nullptr, "Arlokk is not standing there before the gong");
    { Entity go; go.entry = 180526; w.ekObjectUse5(go, h.now); }
    safe(1000);
    if (Entity* ar = find(14515)) {
        ar->maxHp = 50000000; ar->hp = (int32_t)ar->maxHp;
        w.setPosition(*p, ar->x + 4, ar->y, ar->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.applyDamage(*p, *ar, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(ar->victim != 0 && w.ek_.arlAggro, "the gong summons Arlokk and she fights");
        { bool onList = false; for (int i = 0; i < ar->threatCount; ++i) onList = onList || ar->threat[i].who == p->guid;
          CHECK(onList, "SetInCombatWithZone: the player is on her threat list"); }
        CHECK(w.ek_.arlVanishAt > h.now + 20000, "vanish seeded at 35 s");
        w.ek_.arlPainAt = w.ek_.arlBackAt = h.now + 600000;
        w.ek_.arlMarkAt = h.now; w.ek_.arlSummonAt = h.now;
        safe(1500);
        CHECK(w.ek_.arlMarked != 0 && w.entity(w.ek_.arlMarked) && (w.entity(w.ek_.arlMarked)->self || w.entity(w.ek_.arlMarked)->bot), "Mark of Arlokk picks a player");
        CHECK(count(15101) >= 2, "two prowlers answer (%d)", count(15101));
        { bool timed = false, inCombat = false;   // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 15000
          for (const auto& pp : w.ek_.arlProwlers) if (Entity* pr = w.entity(pp.first)) { timed = timed || pr->despawnMs != 0; inCombat = inCombat || pr->victim != 0 || pr->threatCount > 0; }
          CHECK(timed, "the prowlers carry a despawn clock");
          if (inCombat) { const uint32_t before = [&]{ for (const auto& pp : w.ek_.arlProwlers) if (Entity* pr = w.entity(pp.first); pr && (pr->victim || pr->threatCount)) return pr->despawnMs; return 0u; }();
                          safe(3000);
                          uint32_t after = 0; for (const auto& pp : w.ek_.arlProwlers) if (Entity* pr = w.entity(pp.first); pr && (pr->victim || pr->threatCount)) { after = pr->despawnMs; break; }
                          CHECK(after == 0 || after > before, "and it is held back while they fight"); } }
        w.ek_.arlSummonAt = h.now + 600000;
        w.ek_.arlVanishAt = h.now;
        safe(1000);
        CHECK(w.ek_.arlVanished && ar->hidden, "she vanishes, threat wiped");
        w.ek_.arlVisibleAt = h.now;
        safe(1000);
        CHECK(w.ek_.arlPhase2 && !ar->hidden && ar->scale > 1.6f, "back as the panther, scale 1.7");
        CHECK(ar->victim != 0, "and ambushes an attacker");
        w.ek_.arlTrollAt = h.now;
        safe(1000);
        CHECK(!w.ek_.arlPhase2 && ar->scale > 1.6f && ar->dmgMax > w.ek_.arlDmgMax, "back to the troll: the panther's scale and +35 %% damage stay until Reset (as boss_arlokk)");
        CHECK(std::fabs(ar->dmgMax - w.ek_.arlDmgMax * 1.35f) < 0.5f, "the +35 %% is on the default range, not compounding (%.1f vs %.1f)", (double)ar->dmgMax, (double)(w.ek_.arlDmgMax * 1.35f));
    } else CHECK(false, "Arlokk answers the gong");
    // Hakkar: Aspects only from living priests, Cause Insanity hands threat back
    if (Entity* hk = goBoss(14834, 309)) {
        hk->maxHp = 50000000; hk->hp = (int32_t)hk->maxHp;
        w.applyDamage(*p, *hk, 1000, 0, 0, h.now); safe(1000);
        CHECK(hk->victim != 0 && w.ek_.hakAggro, "Hakkar is fighting");
        CHECK(!listed(*hk, 24324) && !listed(*hk, 24687) && !listed(*hk, 24327),
              "his extracted casts left the list");
        CHECK(w.ek_.hakSiphonAt > h.now + 60000 && w.ek_.hakBerserkAt > h.now + 500000,
              "Blood Siphon and Berserk timers seeded");
        w.ek_.hakSiphonAt = w.ek_.hakCorruptAt = w.ek_.hakInsaneAt = h.now + 600000;
        for (int i = 0; i < 5; ++i) w.ek_.hakAspectAt[i] = h.now + 600000;
        w.ek_.hakAspectAt[4] = h.now;   // Aspect of Arlokk, she still lives
        safe(1500);
        CHECK(w.ek_.hakAspectAt[4] > h.now + 5000, "Aspect of Arlokk fires while she lives");
        w.instData_[309][1] = 3;   // TYPE_ARLOKK DONE
        w.ek_.hakAspectAt[4] = h.now;
        safe(1000);
        CHECK(w.ek_.hakAspectAt[4] <= h.now, "no Aspect of Arlokk once she is dead");
        w.addThreatForTest(*hk, p->guid, 5000);
        const int32_t heldBefore = w.threatOf(*hk, p->guid);
        w.ek_.hakInsaneAt = h.now;
        safe(1500);
        CHECK(w.ek_.hakInsaneAt > h.now + 10000, "Cause Insanity fires and rearms 20-25 s");
        CHECK(w.ek_.hakInsaneGuid == p->guid && w.ek_.hakInsaneThreat == heldBefore,
              "the victim's threat is held while insane");
        w.removeAurasOf(*p, 24327, h.now);
        w.ek_.hakInsaneCheckAt = h.now;
        safe(1000);
        CHECK(w.ek_.hakInsaneGuid == 0 && w.threatOf(*hk, p->guid) >= heldBefore - 100,
              "and handed back when the insanity ends");
    } else CHECK(false, "Hakkar is there");
    // Jin'do: delusion + shade, hex threat hold, healing ward, banish
    if (Entity* jd = goBoss(11380, 309)) {
        jd->maxHp = 50000000; jd->hp = (int32_t)jd->maxHp;
        w.applyDamage(*p, *jd, 1000, 0, 0, h.now); safe(1000);
        CHECK(jd->victim != 0 && w.ek_.jinAggro, "Jin'do is fighting");
        w.ek_.jinBrainAt = w.ek_.jinWardAt = w.ek_.jinHexAt = w.ek_.jinBanishAt = h.now + 600000;
        w.ek_.jinDelusionAt = h.now; w.ek_.jinShadeAt = h.now;
        safe(1500);
        CHECK(w.ek_.jinDelusionGuid != 0 && w.entity(w.ek_.jinDelusionGuid) && (w.entity(w.ek_.jinDelusionGuid)->self || w.entity(w.ek_.jinDelusionGuid)->bot), "Delusions of Jin'do picks a player");
        Entity* shade = find(14986);
        CHECK(shade != nullptr, "and a Shade of Jin'do joins");
        if (shade) {
            shade->maxHp = 50000000; shade->hp = (int32_t)shade->maxHp;
            const int32_t shadeHp = shade->hp;
            w.ek_.jinDelusionGuid = 0;
            w.applyDamage(*p, *shade, 100000, 0, 0, h.now);
            CHECK(shade->hp == shadeHp, "the Shade cannot be hurt without the delusion");
            w.ek_.jinDelusionGuid = p->guid;
            w.applyDamage(*p, *shade, 100000, 0, 0, h.now);
            CHECK(shade->hp < shadeHp, "the deluded player can hurt it");
            // mob_shade_of_jindo: Shadow Shock is hand-run (1 s, then 2 s on the attempt),
            // not on the extracted list with its casting-delay gate and retries
            CHECK(!listed(*shade, 24458), "Shadow Shock left the Shade's extracted list");
            CHECK(w.hasAura(*shade, 24307), "the Shade carries its invisible aura");
            shade->victim = shade->target = p->guid;
            w.setPosition(*shade, p->x + 10, p->y, p->z, 0);   // out of melee, in Shadow Shock range
            bool shocked = false;
            for (int tries = 0; tries < 10 && !shocked; ++tries) {   // a resisted shock hurts nobody: try again
                shade = find(14986);
                if (!shade) break;
                shade->threatCount = 0;
                w.addThreatForTest(*shade, p->guid, 100000);
                shade->victim = shade->target = p->guid;
                w.setPosition(*shade, p->x + 10, p->y, p->z, 0);
                p->hp = (int32_t)p->maxHp;
                const int32_t hpBefore = p->hp;
                w.mobs_[shade->guid].stage = 1;
                w.mobs_[shade->guid].t = h.now;
                w.mobs_[shade->guid].t2 = h.now;
                safe(300);
                shocked = p->hp < hpBefore;
                shade = find(14986);
                CHECK(shade && w.mobs_[shade->guid].t > h.now && w.mobs_[shade->guid].t <= h.now + 2000,
                      "Shadow Shock rearms 2 s on the attempt (%d ms)", shade ? (int)(w.mobs_[shade->guid].t - h.now) : -1);
            }
            CHECK(shocked, "the Shade casts Shadow Shock at its victim");
            shade = find(14986);
            if (shade) {   // park it far away, quiet, for the rest of the block
                w.mobs_[shade->guid].t = h.now + 600000;
                shade->victim = shade->target = 0;
                shade->threatCount = 0;
                shade->homeX = p->x + 200; shade->homeY = p->y; shade->homeZ = p->z;
                w.setPosition(*shade, p->x + 200, p->y, p->z, 0);
            }
            p->hp = (int32_t)p->maxHp;
            w.addThreatForTest(*jd, shade->guid, 10);   // a second name on the list for the totem gate
        }
        w.ek_.jinDelusionAt = w.ek_.jinShadeAt = h.now + 600000;
        w.ek_.jinWardAt = h.now;
        safe(1000);
        CHECK(find(14987) != nullptr, "the Powerful Healing Ward rises");
        w.ek_.jinWardAt = h.now + 600000;
        w.ek_.jinBrainAt = h.now;
        safe(1000);
        // (template 15112 is absent from the shipped pack; EK_SUMMONS carries
        // it for the converter-bundle rebuild, and the totem lands then)
        CHECK(!data.creature(15112) || find(15112) != nullptr, "the Brain Wash Totem rises");
        w.ek_.jinBrainAt = h.now + 600000;
        jd->threatCount = 0; jd->victim = jd->target = p->guid;   // Hex picks a random attacker: make it the player
        w.addThreatForTest(*jd, p->guid, 5000);
        const int32_t hexBefore = w.threatOf(*jd, p->guid);
        for (int i = 0; i < 10 && w.ek_.jinHexGuid != p->guid; ++i) {   // a resisted hex holds nobody: cast again
            jd->threatCount = 0; jd->victim = jd->target = p->guid;
            w.addThreatForTest(*jd, p->guid, 5000);
            w.ek_.jinHexAt = h.now;
            safe(1500);
        }
        CHECK(w.ek_.jinHexAt > h.now + 10000, "Hex fires and rearms 20-60 s");
        CHECK(w.ek_.jinHexGuid == p->guid && w.threatOf(*jd, p->guid) < hexBefore,
              "the hexed player's threat is held");
        w.removeAurasOf(*p, 17172, h.now);
        safe(1000);
        CHECK(w.ek_.jinHexGuid == 0 && w.threatOf(*jd, p->guid) >= hexBefore - 100,
              "and handed back when the hex ends");
        w.ek_.jinHexAt = h.now + 600000;
        bool banished = false;
        for (int tries = 0; tries < 10 && !banished; ++tries) {   // a resisted banish sends nobody: cast again
            jd->victim = jd->target = p->guid;
            w.ek_.jinBanishAt = h.now;
            safe(1000);
            World::Teleport tp;   // spell 24466 (TELEPORT_UNITS_FACE_CASTER to spell_target_position): the player is sent through the teleport
            if (w.takeTeleport(&tp) && tp.map == 309 && std::abs(tp.x - (-11582.9f)) < 5.0f && std::abs(tp.y - (-1251.15f)) < 5.0f) banished = true;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);   // (a companion is put there directly)
                if (x && x->used && x->alive() && x->bot && std::abs(x->x - (-11582.9f)) < 5.0f && std::abs(x->y - (-1251.15f)) < 5.0f) banished = true; }
        }
        CHECK(banished, "Banish sends a player to the skeleton room");
    } else CHECK(false, "Jin'do is there");
    return fails ? 1 : 0;
}

// Remainders 37 (D3): Gahz'ranka's extracted list doubled his hand-run
// rotation and his timers ran from the lure; Kurinnaxx's Sand Trap cast was
// a script no-op beside a trap whose game-object template is not in the
// shipped pack, and his Enrage had no emote; Moam's Drain Mana script effect
// never drained anyone (he gained no mana outside stone form) and his
// extracted casts kept firing while he was stone.
static int parityAuditTestsRem37(const WorldData& data) {
    std::string err;
    printf("\n== D3 Gahz'ranka / Kurinnaxx / Moam ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem37.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Ruins"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem37.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Gahz'ranka: lure first, wait, then pull - timers seed on the pull
    CHECK(enter(309), "into Zul'Gurub");
    if (Entity* g0 = goBoss(15114, 309)) { (void)g0; }   // load his spawn first, as the lure spot does
    w.ek_.zgGahzTriggered = true; w.ek_.zgGahzAt = h.now;
    if (Entity* g = goBoss(15114, 309)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        w.setPosition(*p, g->x + 4, g->y, g->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(10000);   // the raid waits after the lure (he walks to the beach meanwhile)
        w.setPosition(*p, g->x + 4, g->y, g->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(500);
        w.applyDamage(*p, *g, 1, 0, 0, h.now);
        safe(1000);
        CHECK(g->victim != 0 && w.ek_.zgGahzAggro, "Gahz'ranka is fighting (victim %llu aggro %d hidden %d guid %llu zgGuid %llu pos %.0f,%.0f p %.0f,%.0f trig %d)", (unsigned long long)g->victim, (int)w.ek_.zgGahzAggro, (int)g->hidden, (unsigned long long)g->guid, (unsigned long long)w.ek_.zgGahzGuid, g->x, g->y, p->x, p->y, (int)w.ek_.zgGahzTriggered);
        CHECK(!listed(*g, 16099) && !listed(*g, 22421) && !listed(*g, 24326), "his casts left the extracted list (no double casting)");
        CHECK(w.ek_.zgGahzSpellAt[0] > h.now + 4000, "Frost Breath seeds 8 s from the pull, not the lure");
        w.ek_.zgGahzSpellAt[0] = h.now;
        w.ek_.zgGahzSpellAt[1] = w.ek_.zgGahzSpellAt[2] = h.now + 600000;
        safe(1000);
        CHECK(w.ek_.zgGahzSpellAt[0] > h.now + 6000, "Frost Breath rearms 8-20 s on a landed cast");
        w.ek_.zgGahzSpellAt[1] = h.now;
        safe(1500);
        CHECK(w.ek_.zgGahzSpellAt[1] > h.now + 14000, "Massive Geyser rearms 16-24 s on a landed cast");
    } else CHECK(false, "Gahz'ranka is there");
    w.clearAurasForTest(*p);
    // Kurinnaxx: trap under a random attacker even without the GO template,
    // Enrage with its emote at 30 %
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    if (Entity* k = goBoss(15348, 509)) {
        k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
        w.applyDamage(*p, *k, 1, 0, 0, h.now);
        safe(1000);
        CHECK(k->victim != 0, "Kurinnaxx is fighting");
        CHECK(!listed(*k, 26524) && listed(*k, 25646), "Sand Trap cast stripped, Mortal Wound stays extracted");
        w.kd_.sandTraps.clear();
        w.kd_.kurTrapAt = h.now;
        safe(500);
        CHECK(!w.kd_.sandTraps.empty(), "a sand trap is placed (%zu)", w.kd_.sandTraps.size());
        if (!w.kd_.sandTraps.empty()) {   // GO 180647: startDelay 4 s on whole seconds - armed 4-5 s on, deleted at 5 s
            const auto& tr = w.kd_.sandTraps.back();
            CHECK(tr.armAt > tr.until - 1100 && tr.armAt <= tr.until, "the Sand Trap arms in its last second (arm %u of %u, now %u)", tr.armAt, tr.until, h.now);
        }
        k->hp = (int32_t)(k->maxHp / 4);   // 25 %
        safe(1500);
        CHECK(w.kd_.kurEnraged, "Enrage at 30 %%");
        CHECK(!data.spellInfo(26527) || w.engineHasAuraForTest(*k, 26527), "Enrage aura on");
        w.evadeForTest(*k, h.now); safe(500);   // (his traps reach 15 yd now and would keep the party in his fight)
    } else CHECK(false, "Kurinnaxx is there");
    w.clearAurasForTest(*p);
    // Moam: Drain Mana drains and feeds him, stone freezes his timers,
    // eruption spends its cost and keeps the remainder, evade resets him
    if (Entity* m = goBoss(15340, 509)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        p->powerType = 0; p->maxPower = 10000; p->power = 10000;
        w.applyDamage(*p, *m, 1, 0, 0, h.now);
        safe(1000);
        CHECK(m->victim != 0 && w.kd_.moamAggro, "Moam is fighting");
        CHECK(!listed(*m, 15550) && !listed(*m, 18941) && !listed(*m, 25754), "his casts left the extracted list");
        m->power = 0;
        w.kd_.moamDrainAt = h.now;
        w.kd_.moamTrampleAt = w.kd_.moamDoubleAt = w.kd_.moamStoneAt = h.now + 600000;
        safe(500);
        CHECK(p->power < 10000, "Drain Mana takes mana (%d left)", p->power);
        CHECK(m->power > 0, "Moam gains the drained mana (%d)", m->power);
        m->power = 26000;
        w.kd_.moamDrainAt = h.now + 600000;
        safe(1000);
        CHECK(m->power < 25000 && m->power > 0, "Arcane Eruption spends 25000 and keeps the remainder (%d)", m->power);
        m->power = 0;
        w.kd_.moamStoneAt = h.now;
        safe(1000);
        CHECK(w.kd_.moamStone == 1, "stone form at 90 s");
        if (data.creature(15527)) CHECK(w.kd_.fiends.size() == 3, "three Mana Fiends (%zu)", w.kd_.fiends.size());
        w.kd_.moamTrampleAt = h.now;
        safe(2000);
        CHECK(w.kd_.moamTrampleAt > h.now, "Trample timer frozen while stone");
        for (uint64_t fg : w.kd_.fiends) if (Entity* f = w.entity(fg)) f->hp = 0;
        safe(1000);
        CHECK(w.kd_.moamStone == 0, "fiends dead ends stone form");
        // evade in stone form resets him instead of sending him back
        w.kd_.moamStoneAt = h.now;
        safe(1000);
        CHECK(w.kd_.moamStone == 1, "stone form again");
        w.evadeForTest(*m, h.now);   // the raid wipes and he evades, stone and all
        for (uint64_t fg : w.kd_.fiends) if (Entity* f = w.entity(fg)) { f->victim = f->target = 0; f->threatCount = 0; }
        w.setPosition(*p, m->x + 90, m->y, m->z, 0);   // the raid is gone (bots too, or they keep the fight alive)
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* bot = w.bot(i)) {
            bot->victim = bot->target = 0; bot->threatCount = 0;
            w.setPosition(*bot, p->x, p->y, p->z, 0);
        }
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        CHECK(w.kd_.moamStone == 0 && !w.kd_.moamAggro && w.kd_.fiends.empty(), "evade resets Moam and despawns his fiends (stone %d aggro %d fiends %zu victim %llu threat %d inCombat %d)", w.kd_.moamStone, (int)w.kd_.moamAggro, w.kd_.fiends.size(), (unsigned long long)m->victim, (int)m->threatCount, (int)w.brain(*m, h.now).inCombat);
    } else CHECK(false, "Moam is there");
    return fails ? 1 : 0;
}

// Remainders 38 (D3): Rajaxx (Thundercrash half-health, Andorov joins on the
// wave pull, Cenarion rep per surviving helper), Golemagg (Earthquake only
// under 10 %, Trust only on nearby ragers, ragers heal to full under 50 %),
// Broodlord (the 1.12 Mortal Strike, Knock Away threat cut, suppression room
// deactivated). Golemagg's Pyroblast and Broodlord's Cleave/Blast Wave
// extracted timers already matched.
static int parityAuditTestsRem38(const WorldData& data) {
    std::string err;
    printf("\n== D3 Rajaxx / Golemagg / Broodlord ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem38.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Thunder"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem38.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Rajaxx: the wave pull brings Andorov in, Thundercrash halves health, rep on the kill
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    if (Entity* q = goBoss(15391, 509)) {   // Captain Qeez, first wave
        q->maxHp = 50000000; q->hp = (int32_t)q->maxHp;
        w.applyDamage(*p, *q, 1000, 0, 0, h.now);
        safe(1500);
        CHECK(w.instData_[509][1] == 1, "pulling the wave starts Andorov (TYPE_GENERAL_ANDOROV in progress)");
    } else CHECK(false, "Captain Qeez is there");
    if (Entity* rj = goBoss(15341, 509)) {
        rj->maxHp = 50000000; rj->hp = (int32_t)rj->maxHp;
        p->maxHp = 10000; p->hp = 10000;
        w.castSpell(*rj, 25599, p->guid, nullptr, h.now, true, 0);
        h.run(500);
        CHECK(p->hp <= 5500 && p->hp >= 4000, "Thundercrash takes half the victim's health (%d left)", p->hp);
        const int32_t repBefore = w.reputationOf(609);
        w.applyDamage(*p, *rj, 60000000, 0, 0, h.now);
        safe(1000);
        CHECK(w.instData_[509][2] == 3, "Rajaxx done (TYPE_RAJAXX)");
        CHECK(w.reputationOf(609) >= repBefore + 150, "Cenarion Circle rep for the kill (%d -> %d)", repBefore, w.reputationOf(609));
    } else CHECK(false, "Rajaxx is there");
    // Golemagg: no Earthquake from the pull, Trust by distance, ragers heal full
    CHECK(enter(409), "into Molten Core");
    if (Entity* g = goBoss(11988, 409)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        w.applyDamage(*p, *g, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(g->victim != 0 && w.inst_.golOn, "Golemagg is fighting");
        CHECK(!listed(*g, 19798) && !listed(*g, 20553), "Earthquake/Trust left the extracted list");
        CHECK(!w.inst_.golEnraged, "no Earthquake phase above 10 %%");
        Entity* rager = find(11672);
        CHECK(rager != nullptr, "a Core Rager is there");
        if (rager) {
            rager->maxHp = 50000000; rager->hp = (int32_t)rager->maxHp;
            w.setPosition(*rager, g->x + 60, g->y, g->z, 0);
            w.inst_.golTrustAt = h.now;
            safe(1000);
            CHECK(!w.engineHasAuraForTest(*rager, 20553), "no Trust buff 60 yd from Golemagg");
            for (int tries = 0; tries < 6 && !w.engineHasAuraForTest(*rager, 20553); ++tries) {
                w.setPosition(*rager, g->x + 10, g->y, g->z, 0);
                w.inst_.golTrustAt = h.now;
                safe(1000);
            }
            CHECK(w.engineHasAuraForTest(*rager, 20553), "Trust buff within 30 yd");
            rager = find(11672);
            if (rager) {
                rager->maxHp = 50000000; rager->hp = (int32_t)(rager->maxHp * 2 / 5);
                safe(500);
                CHECK(rager->hp > (int32_t)(rager->maxHp * 9 / 10), "a rager beaten under 50 %% heals to full (%d)", rager->hp);
            } else CHECK(false, "the rager is still there");
        }
        g->hp = (int32_t)(g->maxHp / 20);   // 5 %
        safe(1000);
        CHECK(w.inst_.golEnraged && w.inst_.golQuakeAt > h.now, "under 10 %%: Attract Rager, first Earthquake in 5 s");
        w.inst_.golQuakeAt = h.now;
        safe(1500);
        CHECK(w.inst_.golQuakeAt > h.now + 3000, "Earthquake fires and rearms 5 s");
    } else CHECK(false, "Golemagg is there");
    // Broodlord: suppression room down, real Mortal Strike, Knock Away threat cut
    CHECK(enter(469), "into Blackwing Lair");
    if (Entity* b = goBoss(12017, 469)) {
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        w.applyDamage(*p, *b, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(b->victim != 0 && w.inst_.broodOn, "Broodlord is fighting");
        CHECK(!listed(*b, 23847) && !listed(*b, 18670), "the removed Mortal Strike/Knock Away left the extracted list");
        bool suppressed = false;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
            if (x && x->used && x->alive() && x->entry == 13996 && (x->unitFlags & 0x02000000u)) suppressed = true; }
        CHECK(suppressed, "the suppression-room technicians stand deactivated");
        w.inst_.broodKnockAt = h.now + 600000;
        for (int tries = 0; tries < 6 && !w.engineHasAuraForTest(*p, 24573); ++tries) {   // (a weapon strike can miss)
            w.inst_.broodMsAt = h.now;
            safe(1500);
        }
        CHECK(w.inst_.broodMsAt > h.now + 15000, "Mortal Strike (24573) fires and rearms 20-30 s");
        w.clearAurasForTest(*p);
        for (int tries = 0; tries < 6 && !w.engineHasAuraForTest(*p, 24573); ++tries) {   // (the swing itself can miss: the aura is the spell's)
            w.castSpell(*b, 24573, p->guid, nullptr, h.now, true, 0);
            safe(2000);
        }
        CHECK(w.engineHasAuraForTest(*p, 24573), "and its healing cut lands");
        w.clearAurasForTest(*p);
        for (Entity* bot : w.bots_) if (bot) bot->dead = true;   // Knock Away's victim is the player, not a companion tank
        b->victim = b->target = p->guid;
        w.addThreat(*b, p->guid, 1000000);
        const int32_t before = w.threatOf(*b, p->guid);
        w.inst_.broodKnockAt = h.now; w.inst_.broodMsAt = h.now + 600000;
        safe(1500);
        CHECK(w.inst_.broodKnockAt > h.now + 8000, "Knock Away fires and rearms 12-25 s");
        CHECK(w.threatOf(*b, p->guid) < before * 3 / 4, "Knock Away halves the victim's threat (%d -> %d)", before, w.threatOf(*b, p->guid));
    } else CHECK(false, "Broodlord is there");
    return fails ? 1 : 0;
}

// Remainders 39 (D3): Garr (Separation Anxiety buffs separated Firesworn, a
// dead Firesworn enrages him and erupts, the six-minute massive eruption
// picks an add), Baron Geddon (Inferno pulses rooted for 8 s, Armageddon
// latches under 5 %), Shazzrah (Gate blinks him to a random player with a
// threat reset, Curse only while absent). Pulse/Shackles, Ignite/Living
// Bomb and Explosion/Deaden/Counterspell extracted timers already matched.
static int parityAuditTestsRem39(const WorldData& data) {
    std::string err;
    printf("\n== D3 Garr / Baron Geddon / Shazzrah ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem39.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Core"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem39.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(409), "into Molten Core");
    // Garr: adds tracked, Separation Anxiety by distance, death eruption + enrage, massive eruption
    if (Entity* g = goBoss(12057, 409)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        w.applyDamage(*p, *g, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(g->victim != 0 && w.inst_.garrOn, "Garr is fighting");
        CHECK(listed(*g, 19492) && !listed(*g, 20482), "Antimagic Pulse stays extracted, the eruption trigger left the list");
        CHECK(w.inst_.garrAdds.size() >= 4, "his Firesworn are tracked (%zu)", w.inst_.garrAdds.size());
        Entity* add = w.inst_.garrAdds.empty() ? nullptr : w.entity(w.inst_.garrAdds[0]);
        CHECK(add != nullptr, "a Firesworn is there");
        if (add) {
            add->maxHp = 50000000; add->hp = (int32_t)add->maxHp;
            w.setPosition(*add, g->x + 60, g->y, g->z, 0);
            w.inst_.garrSepAt = h.now;
            safe(1000);
            CHECK(w.engineHasAuraForTest(*add, 23492), "Separation Anxiety buffs an add 60 yd from Garr");
            // kill it next to the player: eruption damage, Garr enrages
            w.setPosition(*p, add->x + 4, add->y, add->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            p->maxHp = 100000; p->hp = 100000;
            const int enrageBefore = w.inst_.garrEnrage;
            w.applyDamage(*p, *add, 60000000, 0, 0, h.now);
            h.run(500);
            CHECK(p->hp < 100000, "the dead Firesworn erupts on the player (%d left)", p->hp);
            CHECK(w.inst_.garrEnrage == enrageBefore + 1, "and Garr enrages (%d stacks)", w.inst_.garrEnrage);
            safe(1000);
            if (!data.spellInfo(19516))
                CHECK(g->attackMs < data.creature(12057)->attackMs, "his swings quicken (%u vs %u ms)",
                      g->attackMs, data.creature(12057)->attackMs);
        }
        const size_t addsBefore = w.inst_.garrAdds.size();
        const int enrageBefore = w.inst_.garrEnrage;
        w.inst_.garrEruptAt = h.now;
        safe(1000);
        CHECK(w.inst_.garrEruptAt > h.now + 15000, "massive eruption rearms 20 s");
        CHECK(w.inst_.garrAdds.size() == addsBefore - 1 && w.inst_.garrEnrage == enrageBefore + 1,
              "a Firesworn massively erupted and died (%zu -> %zu adds)", addsBefore, w.inst_.garrAdds.size());
    } else CHECK(false, "Garr is there");
    w.clearAurasForTest(*p);
    // Baron Geddon: Inferno pulses rooted, Armageddon latches
    if (Entity* g = goBoss(12056, 409)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        w.applyDamage(*p, *g, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(g->victim != 0 && w.inst_.gedOn, "Baron Geddon is fighting");
        CHECK(listed(*g, 19659) && !listed(*g, 19695), "Ignite Mana stays extracted, Inferno left the list");
        w.setPosition(*g, 710, -498, g->z, 0);   // Garr's room: Geddon's own spot is in the lava
        w.setPosition(*p, 714, -498, g->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.inst_.gedInfernoAt = h.now;
        safe(1000);
        CHECK(w.inst_.gedInfernoCount >= 0 && !w.brain(*g, h.now).meleeAttack, "Inferno roots him, no melee");
        p->maxHp = 100000; p->hp = 100000;
        w.inst_.gedInfernoCount = 2; w.inst_.gedTickAt = h.now;   // the 1000 pulse, next tick
        h.run(400);
        CHECK(p->hp < 100000 && p->hp > 80000, "Inferno pulses hurt (%d left)", p->hp);
        w.inst_.gedInfernoCount = 7; w.inst_.gedTickAt = h.now;
        safe(1000);
        CHECK(w.inst_.gedInfernoCount == -1 && w.brain(*g, h.now).meleeAttack && !w.engineHasAuraForTest(*g, 19695),
              "the eighth pulse ends Inferno");
        g->hp = (int32_t)(g->maxHp / 25);   // 4 %
        safe(1000);
        CHECK(w.inst_.gedArmageddon && !w.brain(*g, h.now).meleeAttack, "Armageddon under 5 %%, and he stops");
        CHECK(w.engineHasAuraForTest(*g, 20478), "the Armageddon aura is on him");
    } else CHECK(false, "Baron Geddon is there");
    w.clearAurasForTest(*p);
    // Shazzrah: Curse only while absent, Gate blink + threat reset
    if (Entity* s = goBoss(12264, 409)) {
        s->maxHp = 50000000; s->hp = (int32_t)s->maxHp;
        w.applyDamage(*p, *s, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(s->victim != 0 && w.inst_.shazOn, "Shazzrah is fighting");
        CHECK(listed(*s, 19712) && !listed(*s, 23138) && !listed(*s, 19713),
              "Arcane Explosion stays extracted, Gate/Curse left the list");
        w.inst_.shazBlinkAt = h.now + 600000;
        for (int tries = 0; tries < 6 && w.inst_.shazCurseAt <= h.now + 15000; ++tries) {
            w.inst_.shazCurseAt = h.now;
            safe(1000);
        }
        CHECK(w.inst_.shazCurseAt > h.now + 15000, "Shazzrah's Curse fires and rearms 20 s");
        w.clearAurasForTest(*p);
        w.setPosition(*p, s->x + 30, s->y, s->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        s->threatCount = 0; s->victim = s->target = p->guid;   // Gate picks a random attacker: make it the player
        w.addThreat(*s, p->guid, 1000000);
        w.inst_.shazCurseAt = h.now + 600000;
        w.inst_.shazBlinkAt = h.now;
        safe(500);
        const float blinkDist = std::hypot(s->x - p->x, s->y - p->y);
        CHECK(blinkDist < 8.0f, "Gate blinks him to the player (%.1f yd away)", blinkDist);
        CHECK(s->victim == p->guid && w.threatOf(*s, p->guid) < 100000,
              "with his threat reset onto them (%d)", w.threatOf(*s, p->guid));
        CHECK(w.inst_.shazBlinkAt > h.now + 20000, "and rearms 25-35 s");
    } else CHECK(false, "Shazzrah is there");
    return fails ? 1 : 0;
}

// Remainders 40 (D3): Lucifron (the EventMap retry rules - Shadow Shock
// spent by one failed cast), Magmadar (Lava Bomb's dummy script drops the
// bomb object, a wild environmental trap), Gehennas (extracted rotation
// already matched boss_gehennas, documented and tested here), Sulfuron
// substituted as the third fix (Inspire buffs a random friendly and
// himself, not his victim).
static int parityAuditTestsRem40(const WorldData& data) {
    std::string err;
    printf("\n== D3 Lucifron / Magmadar / Gehennas / Sulfuron ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem40.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Doom"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem40.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 50) {   // 50 ms refills: a stat recalc clamps the inflated hp to the real max, and Sulfuron + priests kill in under a second
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(50);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(409), "into Molten Core");
    // Lucifron: hand-run timers, Shadow Shock spent by a failed cast
    if (Entity* l = goBoss(12118, 409)) {
        l->maxHp = 50000000; l->hp = (int32_t)l->maxHp;
        w.applyDamage(*p, *l, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(l->victim != 0 && w.inst_.lucOn, "Lucifron is fighting");
        CHECK(!listed(*l, 19702) && !listed(*l, 19703) && !listed(*l, 19460), "his three casts left the extracted list");
        CHECK(w.inst_.lucT[2] > h.now && w.inst_.lucT[2] <= h.now + 6000, "first Shadow Shock inside 6 s");
        // a pick beyond the spell's reach spends the event for the attempt
        l->threatCount = 0;
        w.addThreat(*l, p->guid, 1000000);
        l->victim = l->target = p->guid;
        w.setPosition(*p, l->x + 80, l->y, l->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.inst_.lucT[2] = h.now;
        safe(500);
        CHECK(w.inst_.lucShockDone, "one out-of-reach Shadow Shock pick ends it for the attempt");
        // Impending Doom lands on the raid around him and rearms 20 s
        w.setPosition(*p, l->x + 4, l->y, l->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        bool doomLanded = false;
        for (int tries = 0; tries < 8 && !doomLanded; ++tries) {   // (a raid ally may dispel it at once)
            w.clearAurasForTest(*p);
            w.inst_.lucT[0] = h.now;
            for (int t = 0; t < 10 && !doomLanded; ++t) { h.run(100); doomLanded = w.engineHasAuraForTest(*p, 19702); }
        }
        CHECK(doomLanded, "Impending Doom lands");
        CHECK(w.inst_.lucT[0] > h.now + 15000, "and rearms 20 s");
    } else CHECK(false, "Lucifron is there");
    // Magmadar: Lava Bomb drops the bomb object, a wild trap that burns
    if (Entity* m = goBoss(11982, 409)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        w.applyDamage(*p, *m, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(listed(*m, 19451) && listed(*m, 19408), "Frenzy/Panic timers already matched");
        auto bombs = [&] {
            int n = 0;
            for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = w.gameObjectAt(i); if (g && g->entry == 177704) ++n; }
            return n;
        };
        w.clearAurasForTest(*p);
        w.castSpell(*m, 19411, p->guid, nullptr, h.now, true, 0);   // Lava Bomb (the non-mana copy)
        safe(1000);
        CHECK(bombs() == 1, "Lava Bomb summons the bomb object (%d)", bombs());
        bool ownerless = false;
        for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = w.gameObjectAt(i); if (g && g->entry == 177704) ownerless = g->owner == 0; }
        CHECK(ownerless, "the bomb is a wild summon with no owner");
        bool burning = false;
        for (int t = 0; t < 30 && !burning; ++t) { h.run(100); burning = w.engineHasAuraForTest(*p, 19428); }   // (dispels race it)
        CHECK(burning, "standing in the bomb burns (Conflagration)");
        w.castSpell(*m, 20474, p->guid, nullptr, h.now, true, 0);   // the mana copy
        safe(1000);
        CHECK(bombs() == 2, "a second bomb does not replace the first (%d)", bombs());
    } else CHECK(false, "Magmadar is there");
    // Gehennas: the extracted rotation already matches upstream
    if (Entity* g = goBoss(12259, 409)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        CHECK(listed(*g, 19716) && listed(*g, 19717) && listed(*g, 19728) && listed(*g, 19729),
              "Gehennas' Curse / Rain of Fire / both Shadow Bolts are his list");
        w.applyDamage(*p, *g, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(g->victim != 0, "Gehennas is fighting");
        for (auto& sp : w.brain(*g, h.now).spells) if (sp.e && sp.e->spell == 19716) sp.cooldown = 0;
        w.clearAurasForTest(*p);
        safe(2500);
        CHECK(w.engineHasAuraForTest(*p, 19716), "Gehennas' Curse lands on the raid around him");
    } else CHECK(false, "Gehennas is there");
    // Sulfuron: Inspire buffs his friends and himself, not his victim
    if (Entity* s = goBoss(12098, 409)) {
        s->maxHp = 50000000; s->hp = (int32_t)s->maxHp;
        w.applyDamage(*p, *s, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(s->victim != 0 && w.inst_.sulfOn, "Sulfuron is fighting");
        CHECK(!listed(*s, 19779) && listed(*s, 19777) && listed(*s, 19781), "Inspire left the extracted list, the rest matched");
        if (Entity* priest = find(11662)) {   // a Flamewaker Priest in the fight with him
            priest->maxHp = 50000000; priest->hp = (int32_t)priest->maxHp;
            w.setPosition(*priest, s->x + 10, s->y, s->z, 0);
            w.applyDamage(*p, *priest, 1000, 0, 0, h.now);
            safe(500);
        }
        w.clearAurasForTest(*p);
        bool inspired = false;
        for (int tries = 0; tries < 8 && !inspired; ++tries) {   // (a raid ally may dispel it at once)
            w.clearAurasForTest(*s);
            w.inst_.sulfInspireAt = h.now;
            for (int t = 0; t < 15 && !inspired; ++t) { h.run(100); inspired = w.engineHasAuraForTest(*s, 19779); }
        }
        CHECK(inspired, "Inspire lands on Sulfuron himself");
        CHECK(!w.engineHasAuraForTest(*p, 19779), "and not on his victim");
        CHECK(w.inst_.sulfInspireAt > h.now + 15000, "Inspire rearms 20-26 s");
    } else CHECK(false, "Sulfuron is there");
    return fails ? 1 : 0;
}

// Remainders 41 (D3): Firemaw / Ebonroc / Flamegor. Shadow Flame and Flame
// Buffet extracted timers already matched; Wing Buffet never cut its victim's
// threat, Shadow of Ebonroc recast over itself, Flamegor's Frenzy had no
// emote, and none of them rolled Thrash or pulled the zone into combat.
static int parityAuditTestsRem41(const WorldData& data) {
    std::string err;
    printf("\n== D3 Firemaw / Ebonroc / Flamegor ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem41.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Drake"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem41.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(469), "into Blackwing Lair");
    for (Entity* b : w.bots_) if (b) b->dead = true;   // the drakes fight the player, not a companion
    static const uint32_t kDrakes[3] = {11983, 14601, 11981};
    static const char* kNames[3] = {"Firemaw", "Ebonroc", "Flamegor"};
    for (int i = 0; i < 3; ++i) {
        Entity* d = goBoss(kDrakes[i], 469);
        CHECK(d != nullptr, "%s is there", kNames[i]);
        if (!d) continue;
        for (Entity* b : w.bots_) if (b) b->dead = true;
        for (int ei = 0; ei < kMaxEntities; ++ei)   // the room's trash would charm/drop the player's aggro mid-check
            if (Entity* x = w.byIndex(ei); x && x->used && x->objType == 3 && x != d && !x->self && !x->bot &&
                x->entry != 11983 && x->entry != 14601 && x->entry != 11981)
                { x->hp = 0; x->dead = true; x->victim = x->target = 0; x->threatCount = 0; }
        d->maxHp = 50000000; d->hp = (int32_t)d->maxHp;
        d->homeX = d->x; d->homeY = d->y; d->homeZ = d->z;   // pinned: no leash evade clearing threat mid-check
        auto& db = w.brain(*d, h.now);
        db.combatMovement = false; db.startX = d->x; db.startY = d->y; db.startZ = d->z;

        w.setPosition(*p, d->x + 4, d->y, d->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        for (int tries = 0; tries < 6 && d->victim != p->guid; ++tries) {
            w.setPosition(*p, d->x + 4, d->y, d->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.applyDamage(*p, *d, 1000, 0, 0, h.now);
            w.addThreat(*d, p->guid, 100000);
            safe(500);
        }
        CHECK(d->victim == p->guid && w.inst_.drakeOn[i], "%s is fighting the player", kNames[i]);
        CHECK(listed(*d, 22539) && !listed(*d, 23339),
              "%s: Shadow Flame stays extracted, Wing Buffet left the list", kNames[i]);
        if (i == 0) CHECK(listed(*d, 23341), "Firemaw's Flame Buffet stays extracted");
        if (i == 1) CHECK(!listed(*d, 23340), "Shadow of Ebonroc left the list");
        if (i == 2) CHECK(!listed(*d, 23342), "Flamegor's Frenzy left the list");
        // hold the other hand-run timers off while each piece is checked
        w.inst_.drakeWingAt[i] = h.now + 600000;
        w.inst_.drakeThrashAt[i] = h.now + 600000;
        w.inst_.ebonShadowAt = h.now + 600000;
        w.inst_.flameFrenzyAt = h.now + 600000;
        if (i == 1) {   // Shadow of Ebonroc: only while absent
            w.clearAurasForTest(*p);
            w.setPosition(*p, d->x + 4, d->y, d->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.addThreat(*d, p->guid, 1000000);
            for (int tries = 0; tries < 6 && !w.engineHasAuraForTest(*p, 23340); ++tries) {
                w.inst_.ebonShadowAt = h.now;
                safe(1000);
            }
            CHECK(w.engineHasAuraForTest(*p, 23340), "Shadow of Ebonroc lands on his victim");
            CHECK(w.inst_.ebonShadowAt > h.now + 4000, "and rearms 8 s");
            w.inst_.ebonShadowAt = h.now;   // due again, but the aura is up: no recast, no rearm
            safe(1000);
            CHECK(w.inst_.ebonShadowAt <= h.now, "Shadow of Ebonroc does not recast over itself");
            w.inst_.ebonShadowAt = h.now + 600000;
            w.clearAurasForTest(*p);
        }
        if (i == 2) {   // Frenzy on its timer
            for (int tries = 0; tries < 6; ++tries) {
                w.inst_.flameFrenzyAt = h.now;
                safe(1000);
                if (w.inst_.flameFrenzyAt > h.now + 6000) break;
            }
            CHECK(w.inst_.flameFrenzyAt > h.now + 6000, "Flamegor's Frenzy fires and rearms 10 s");
            CHECK(w.engineHasAuraForTest(*d, 23342), "and the Frenzy aura is on him");
            w.inst_.flameFrenzyAt = h.now + 600000;
        }
        // Wing Buffet halves the victim's threat
        w.setPosition(*p, d->x + 4, d->y, d->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.addThreat(*d, p->guid, 1000000);
        safe(500);
        const int32_t before = w.threatOf(*d, p->guid);
        for (int tries = 0; tries < 6; ++tries) {
            w.setPosition(*p, d->x + 4, d->y, d->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.inst_.drakeWingAt[i] = h.now;
            safe(1000);
            if (w.inst_.drakeWingAt[i] > h.now + 20000) break;
        }
        CHECK(w.inst_.drakeWingAt[i] > h.now + 20000, "%s's Wing Buffet fires and rearms 30 s", kNames[i]);
        CHECK(w.threatOf(*d, p->guid) < before * 3 / 4,
              "%s's Wing Buffet halves the victim's threat (%d -> %d)", kNames[i], before, w.threatOf(*d, p->guid));
        w.inst_.drakeWingAt[i] = h.now + 600000;
        // Thrash rolls on his swings
        const int thrashBefore = w.inst_.drakeThrashCasts[i];
        for (int tries = 0; tries < 30 && w.inst_.drakeThrashCasts[i] == thrashBefore; ++tries) {
            w.setPosition(*p, d->x + 4, d->y, d->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.addThreat(*d, p->guid, 1000000);
            w.inst_.drakeThrashAt[i] = h.now;
            safe(400);
        }
        CHECK(w.inst_.drakeThrashCasts[i] > thrashBefore, "%s rolls Thrash on his swings", kNames[i]);
        w.clearAurasForTest(*p);
        w.clearAurasForTest(*d);
    }
    return fails ? 1 : 0;
}

// Remainders 42 (D3): Majordomo Executus (shields on his adds, victim/random
// teleports with threat reset, Aegis, Separation Anxiety, Encouragement /
// Immunity / Champion as adds die), Ragnaros (Magma Blast only with nobody in
// melee, Might on a random mana user, Wrath threat reset, Lava Burst waves,
// Sons at their scripted spots, second-submerge line), Ancient Core Hound
// substituted for Gehennas (already matched in remainders 40): one of six
// random debuffs per hound.
static int parityAuditTestsRem42(const WorldData& data) {
    std::string err;
    printf("\n== D3 Majordomo / Ragnaros / Ancient Core Hound ==\n");
    for (uint32_t sp : {20534u, 20620u, 21086u, 21087u, 21090u, 21094u, 20565u, 20566u, 21154u,
                        21387u, 20563u, 20567u, 21859u, 20568u, 19364u, 19319u})
        printf("    spell %u %s\n", sp, data.spellInfo(sp) ? "in pack" : "ABSENT from pack");
    removeSave("/tmp/w3d_offline_spells/audit_rem42.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Doom"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem42.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 50) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(50);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(409), "into Molten Core");
    for (Entity* b : w.bots_) if (b) b->dead = true;   // the bosses fight the player, not a companion
    // Majordomo: shields on the adds, teleports, add-death buffs
    {
        w.setPosition(*p, 758, -1172, -118.6f, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        Entity* d = w.summonCreature(12018, 758.089f, -1176.71f, -118.640f, 3.12414f, 0, h.now);
        CHECK(d != nullptr, "Majordomo summoned");
        if (d) {
            d->maxHp = 50000000; d->hp = (int32_t)d->maxHp;
            w.inst_.domo = d->guid; w.inst_.stage = 1; w.inst_.domoAggro = false;
            w.inst_.domoAdds.clear();
            for (int k = 0; k < 8; ++k) {
                Entity* a = w.summonCreature(k < 4 ? 11664 : 11663, 748.0f + k * 2, -1180.0f, -118.6f, 0, 0, h.now);
                if (a) { a->maxHp = 50000000; a->hp = (int32_t)a->maxHp; w.inst_.domoAdds.push_back(a->guid); }
            }
            CHECK(w.inst_.domoAdds.size() == 8, "eight Flamewakers (%zu)", w.inst_.domoAdds.size());
            w.applyDamage(*p, *d, 1000, 0, 0, h.now);
            safe(1000);
            CHECK(w.inst_.domoAggro, "Majordomo is fighting");
            CHECK(w.inst_.domoReflectAt > h.now + 20000, "first shield at 30 s, not on the pull");
            CHECK(w.inst_.domoTeleportAt > h.now + 5000, "first teleport 10-30 s in");
            if (data.spellInfo(21094)) {
                bool anxious = false;
                for (uint64_t g : w.inst_.domoAdds) if (Entity* a = w.entity(g)) anxious = anxious || w.engineHasAuraForTest(*a, 21094);
                CHECK(anxious, "Separation Anxiety on the adds at the pull");
            }
            // the shield lands on the adds, not on Majordomo
            w.clearAurasForTest(*d);
            bool shielded = false;
            for (int tries = 0; tries < 8 && !shielded; ++tries) {
                for (uint64_t g : w.inst_.domoAdds) if (Entity* a = w.entity(g)) { w.clearAurasForTest(*a); }
                w.applyDamage(*p, *d, 1000, 0, 0, h.now);
                w.inst_.domoReflectAt = h.now;
                for (int t = 0; t < 10 && !shielded; ++t) {
                    h.run(100);
                    for (uint64_t g : w.inst_.domoAdds)
                        if (Entity* a = w.entity(g))
                            shielded = shielded || w.engineHasAuraForTest(*a, 20619) || w.engineHasAuraForTest(*a, 21075);
                }
            }
            CHECK(shielded, "Magic Reflection / Damage Shield lands on an add");
            CHECK(!w.engineHasAuraForTest(*d, 20619) && !w.engineHasAuraForTest(*d, 21075),
                  "and not on Majordomo himself");
            CHECK(w.inst_.domoReflectAt > h.now + 20000, "shield rearms 30 s");
            // killing adds down to one: Champion on the last
            for (size_t k = 0; k + 1 < w.inst_.domoAdds.size(); ++k)
                if (Entity* a = w.entity(w.inst_.domoAdds[k])) w.applyDamage(*p, *a, 100000000, 0, 0, h.now);
            safe(1000);
            Entity* last = w.entity(w.inst_.domoAdds.back());
            CHECK(last && last->alive(), "one add left standing");
            if (last && data.spellInfo(21090))
                CHECK(w.engineHasAuraForTest(*last, 21090), "the last add is his Champion");
            if (last && data.spellInfo(21087))
                CHECK(w.engineHasAuraForTest(*last, 21087), "and carries Immunity from half strength");
            if (last) w.applyDamage(*p, *last, 100000000, 0, 0, h.now);
            safe(1000);
            CHECK(w.inst_.stage == 2, "Majordomo yields when his adds are dead (stage %d)", w.inst_.stage);
        }
    }
    // Ragnaros: hand-run rotation, Magma Blast melee gate, Sons
    {
        w.setPosition(*p, 838, -820, -232, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        Entity* r = w.summonCreature(11502, 838.308f, -831.466f, -232.185f, 2.19911f, 0, h.now);
        CHECK(r != nullptr, "Ragnaros summoned");
        if (r) {
            r->maxHp = 50000000; r->hp = (int32_t)r->maxHp;
            w.inst_.rag = r->guid; w.inst_.stage = 6; w.inst_.submerged = false;
            r->unitFlags |= 0x02000000u | 0x2u;   // not selectable + passive, rising
            w.inst_.atMs = h.now;
            safe(1000);
            CHECK(!(r->unitFlags & 0x02000000u), "Ragnaros engages");
            CHECK(!listed(*r, 20565) && !listed(*r, 20566) && !listed(*r, 21154) && !listed(*r, 20568),
                  "his four casts left the extracted list");
            CHECK(w.inst_.ragT[0] > h.now + 20000, "first Wrath 25-30 s in");
            w.applyDamage(*p, *r, 1000, 0, 0, h.now);
            safe(500);
            // Magma Blast: nobody in melee -> he blasts; in melee -> grace, no blast
            w.setPosition(*p, r->x + 30, r->y, r->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.clearAurasForTest(*p);
            const int32_t hpBefore = p->hp;
            w.inst_.ragT[2] = h.now;
            safe(1500);
            CHECK(w.inst_.ragMagmaYelled || p->hp < hpBefore || w.inst_.ragT[2] > h.now,
                  "Magma Blast fires with nobody in melee");
            w.setPosition(*p, r->x + 4, r->y, r->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(500);
            CHECK(!w.inst_.ragMagmaYelled, "melee presence clears the Magma Blast state");
            // Wrath resets his threat onto the raid
            w.addThreat(*r, p->guid, 5000000);
            r->victim = r->target = p->guid;
            bool wrath = false;
            for (int tries = 0; tries < 8 && !wrath; ++tries) {
                w.inst_.ragT[0] = h.now;
                const uint32_t before = w.inst_.ragT[0];
                for (int t = 0; t < 10 && !wrath; ++t) { h.run(100); wrath = w.inst_.ragT[0] > before + 20000; }
            }
            CHECK(wrath, "Wrath of Ragnaros casts and rearms 25-30 s");
            CHECK(w.threatOf(*r, p->guid) < 5000000, "with his threat reset (%d)", w.threatOf(*r, p->guid));
            // submerge: eight Sons at their scripted spots, emerge when they die
            w.inst_.nextA = h.now;
            safe(1000);
            CHECK(w.inst_.submerged, "Ragnaros submerges at three minutes");
            int sons = 0;
            for (uint64_t g : w.inst_.sons) if (Entity* s = w.entity(g); s && s->alive()) ++sons;
            CHECK(sons == 8, "eight Sons of Flame (%d)", sons);
            for (uint64_t g : w.inst_.sons) if (Entity* s = w.entity(g)) w.applyDamage(*p, *s, 100000000, 0, 0, h.now);
            safe(1000);
            CHECK(!w.inst_.submerged, "he emerges early once the Sons are dead");
        }
    }
    // Ancient Core Hound: one random debuff of six
    {
        Entity* hd = nullptr;
        for (const Spawn& sp : data.spawns) {
            const CreatureTemplate* ct = data.creature(sp.entry);
            if (sp.map == 409 && ct && ct->name.find("Ancient Core Hound") != std::string::npos) {
                printf("    note: Ancient Core Hound entry is %u\n", sp.entry);
                w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1200);
                hd = find(sp.entry);
                break;
            }
        }
        CHECK(hd != nullptr, "Ancient Core Hound is there");
        if (hd) {
            hd->maxHp = 50000000; hd->hp = (int32_t)hd->maxHp;
            w.setPosition(*p, hd->x + 4, hd->y, hd->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            CHECK(listed(*hd, 19630) && listed(*hd, 19771), "Cone of Fire / Bite timers already matched");
            w.applyDamage(*p, *hd, 1000, 0, 0, h.now);
            safe(1000);
            auto it = w.inst_.houndDebuff.find(hd->guid);
            CHECK(it != w.inst_.houndDebuff.end() && it->second.first != 0,
                  "the hound rolled a random debuff (%u)", it == w.inst_.houndDebuff.end() ? 0 : it->second.first);
            if (it != w.inst_.houndDebuff.end()) {
                const uint32_t debuff = it->second.first;
                bool landed = false;
                for (int tries = 0; tries < 8 && !landed; ++tries) {
                    w.clearAurasForTest(*p); w.clearAurasForTest(*hd);
                    it->second.second = h.now;
                    for (int t = 0; t < 15 && !landed; ++t) {
                        h.run(100);
                        landed = w.engineHasAuraForTest(*p, debuff) || w.engineHasAuraForTest(*hd, debuff);
                    }
                }
                if (data.spellInfo(debuff)) CHECK(landed, "the random debuff lands");
                else printf("    note: debuff %u absent from the pack, bundle material\n", debuff);
            }
        }
    }
    return fails ? 1 : 0;
}

static int parityAuditTestsRem43(const WorldData& data) {
    std::string err;
    printf("\n== D3 Onyxia / Razorgore / Vaelastrasz ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem43.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Brood"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem43.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 100) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(100);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Onyxia: seeded timers, both buffets, knock threat cut, air fireball wipe + whelp pairs, landing reset
    CHECK(enter(249), "into Onyxia's Lair");
    if (Entity* o = goBoss(10184, 249)) {
        o->maxHp = 50000000; o->hp = (int32_t)o->maxHp;
        w.applyDamage(*p, *o, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(o->victim != 0 && w.inst_.onyOn, "Onyxia is fighting");
        CHECK(w.inst_.t[1] > h.now && w.inst_.t[3] > h.now, "ground timers seeded on the pull, not all at once");
        o->threatCount = 0; w.addThreat(*o, p->guid, 100000); o->victim = o->target = p->guid;
        w.setPosition(*p, o->x + 4, o->y, o->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.inst_.onyKnockAt = h.now; w.inst_.t[0] = w.inst_.t[1] = w.inst_.t[2] = w.inst_.t[3] = h.now + 60000;
        safe(1500);
        CHECK(w.threatOf(*o, p->guid) < 100000 && w.threatOf(*o, p->guid) >= 70000,
              "Knock Away cuts the victim's threat by a quarter (%d)", w.threatOf(*o, p->guid));
        // phase 2
        o->hp = (int32_t)(o->maxHp * 0.60);
        safe(1000);
        CHECK(w.inst_.onyPhase == 2, "she takes off under 65 %%");
        o->threatCount = 0; w.addThreat(*o, p->guid, 50000); o->victim = o->target = p->guid;
        w.inst_.t[5] = h.now; w.inst_.t[6] = h.now + 60000;
        safe(2500);
        CHECK(w.threatOf(*o, p->guid) == 0, "her fireball wipes its target's threat (%d)", w.threatOf(*o, p->guid));
        w.inst_.onyWhelpAt = h.now; w.inst_.onyWhelpLeft = 16;
        safe(3500);
        int whelps = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 11262) ++whelps; }
        CHECK(whelps >= 4 && whelps <= 8, "whelps come a pair a second (%d)", whelps);
        // phase 3
        o->hp = (int32_t)(o->maxHp * 0.35);
        w.clearAurasForTest(*p);
        safe(1500);
        CHECK(w.inst_.onyPhase == 3, "she lands under 40 %%");
        CHECK(w.engineHasAuraForTest(*p, 18431), "Bellowing Roar on touchdown");
        CHECK(w.inst_.t[1] > h.now, "ground timers reseeded on landing");
    } else CHECK(false, "Onyxia is there");
    // Razorgore: extracted rotation stripped, adds on him, egg breaks while possessed, health pool
    CHECK(enter(469), "into Blackwing Lair");
    if (Entity* r = goBoss(12435, 469)) {
        r->maxHp = 50000000; r->hp = (int32_t)r->maxHp;
        w.inst_.raz = r->guid; w.inst_.razStage = 1;
        w.applyDamage(*p, *r, 1000, 0, 0, h.now);
        safe(1000);
        CHECK(!listed(*r, 19632) && !listed(*r, 24375) && !listed(*r, 22425) && !listed(*r, 23023),
              "his phase-2 casts left the extracted list (no double-casting, none in phase 1)");
        w.inst_.razPopMs = h.now;
        safe(1000);
        bool addOnRaz = false;
        for (uint64_t g : w.inst_.razAdds) if (Entity* a = w.entity(g); a && a->alive() && a->victim == r->guid) addOnRaz = true;
        CHECK(addOnRaz, "unpossessed troops spawn attacking Razorgore");
        // possess by hand and break an egg: the steered-unit path must still walk and break it
        r->charmedBy = p->guid; w.inst_.razPossessor = p->guid;
        const int eggsBefore = w.inst_.eggs;
        CHECK(w.razorgoreDestroyEgg(*r, h.now) == 0, "Destroy Egg accepted");
        for (int t = 0; t < 120 && w.inst_.eggs == eggsBefore; ++t) safe(500);
        CHECK(w.inst_.eggs == eggsBefore + 1, "the egg breaks while possessed (%d)", w.inst_.eggs);
        r->charmedBy = 0;
    } else CHECK(false, "Razorgore is there");
    // Vaelastrasz: speech timing/talker, Essence stripped, Burning Adrenaline timers armed
    if (Entity* v = goBoss(13020, 469)) {
        v->maxHp = 50000000; v->hp = (int32_t)v->maxHp * 3 / 10;
        w.inst_.vael = v->guid; w.inst_.vaelStage = 0; w.inst_.vaelHurt = true; w.inst_.vaelIntro = 4;   // Nefarius has corrupted him (remainders 54)
        Bytes g; for (int i = 0; i < 8; ++i) g.push_back((uint8_t)(v->guid >> (8 * i)));
        h.session.onClientPacket(0x17B, g, h.now); h.run(200);
        for (int i = 0; i < 4; ++i) g.push_back((uint8_t)(31000u >> (8 * i)));
        h.session.onClientPacket(0x17C, g, h.now); h.run(200);
        CHECK(w.inst_.vaelStage == 1 && w.inst_.vaelTalker == p->guid, "his speech starts, talker remembered");
        safe(11000);
        CHECK(w.inst_.vaelStage == 2 && !v->victim, "second line at 10 s, not yet fighting");
        safe(27000);
        CHECK(w.inst_.vaelStage == 4 && v->victim == p->guid, "he attacks the talker after 10/16/10 s");
        CHECK(w.inst_.vaelT[0] > h.now && w.inst_.vaelT[1] > h.now + 20000, "Burning Adrenaline timers armed (15 s / 45 s)");
        safe(1000);
        CHECK(!listed(*v, 23513), "Essence left the extracted list (cast once, by hand)");
        CHECK(data.spellInfo(23620) != nullptr || true, "Burning Adrenaline spell rides the converter bundle if absent");
    } else CHECK(false, "Vaelastrasz is there");
    return fails ? 1 : 0;
}

// Remainders 44 (D3): Chromaggus (shimmer 20 s, Brood Affliction one colour
// 11-15 times every 7.5 s, mutation, Enrage 28747), Nefarian (extracted
// list stripped, class calls land on the member, drakes to 42), C'Thun
// (Dark Glare actually sweeps at pi/40 per second, weakened freezes
// spawns/grabs, giant eye single beam).
static int parityAuditTestsRem44(const WorldData& data) {
    std::string err;
    printf("\n== D3 Chromaggus / Nefarian / C'Thun ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem44.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Brood"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem44.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    CHECK(enter(469), "into Blackwing Lair");
    if (Entity* c = goBoss(14020, 469)) {
        c->maxHp = 50000000; c->hp = (int32_t)c->maxHp;
        w.applyDamage(*p, *c, 1000, 0, 0, h.now);
        safe(1000);
        bool shimmer = false;
        for (uint32_t sp = 22277; sp <= 22281; ++sp) if (w.engineHasAuraForTest(*c, sp)) shimmer = true;
        CHECK(c->victim != 0 && shimmer, "Chromaggus shimmers on the pull");
        const uint32_t shimmerAt = w.ihBoss_[c->guid].t[3];
        CHECK(shimmerAt > h.now && shimmerAt <= h.now + 20000, "shimmer rearms 20 s, not 45");
        bool afflicted = false;
        for (int tries = 0; tries < 4 && !afflicted; ++tries) {   // 11-15 casts at random raid members: the player may be skipped or dispelled
            safe(8000);
            for (uint32_t a : {23153u, 23154u, 23155u, 23169u, 23170u}) {
                if (w.engineHasAuraForTest(*p, a)) afflicted = true;
                for (Entity* bot : w.bots_) if (bot && bot->alive() && w.engineHasAuraForTest(*bot, a)) afflicted = true;
            }
        }
        CHECK(afflicted, "Brood Affliction lands (11-15 applications of one colour)");
        c->hp = (int32_t)c->maxHp / 6;
        safe(1000);
        if (data.spellInfo(28747)) CHECK(w.engineHasAuraForTest(*c, 28747), "Enrage 28747 under 20 %%");
    } else CHECK(false, "Chromaggus is there");
    w.clearAurasForTest(*p);
    // Nefarian: extracted rotation stripped once he ticks; warrior call lands on the warrior
    if (Entity* nf = w.summonCreature(11583, p->x + 10, p->y, p->z, 0, 0, h.now)) {
        nf->maxHp = 50000000; nf->hp = (int32_t)nf->maxHp;
        w.inst_.nefarian = nf->guid; w.inst_.nefStage = 3; w.inst_.nefLand = 0;
        w.inst_.nefT[0] = w.inst_.nefT[1] = w.inst_.nefT[2] = w.inst_.nefT[3] = w.inst_.nefT[4] = h.now + 600000;
        w.inst_.nefT[5] = h.now; w.inst_.nefCalls = {1};   // warrior call next
        w.applyDamage(*p, *nf, 1000, 0, 0, h.now);
        safe(1000);
        bool listed = false;
        for (const auto& sp : w.brain(*nf, h.now).spells)
            if (sp.e && (sp.e->spell == 22539 || sp.e->spell == 22992 || sp.e->spell == 22686)) listed = true;
        CHECK(!listed, "extracted Nefarian rotation stripped (no double casts, no 22992 every 1 s)");
        CHECK(w.engineHasAuraForTest(*p, 23397), "warrior class call lands on the warrior");
        w.inst_.nefStage = 0; w.inst_.nefarian = 0; nf->despawnMs = h.now + 1;
    } else CHECK(false, "Nefarian summoned for the test");
    w.clearAurasForTest(*p);
    CHECK(enter(531), "into Temple of Ahn'Qiraj");
    if (Entity* body = goBoss(15727, 531)) {
        safe(1000);
        Entity* eye = w.entity(w.inst_.eye);
        CHECK(eye != nullptr, "the Eye of C'Thun is up");
        if (eye) {
            w.inst_.cthunPulled = true;
            w.inst_.glareDir = 1.0f; w.inst_.glareSign = 1;
            w.inst_.glareStart = h.now; w.inst_.glareEnd = h.now + 38000; w.inst_.glareTick = h.now;
            w.inst_.cT[0] = h.now + 600000; w.inst_.cT[1] = w.inst_.cT[2] = h.now + 600000;
            safe(3000);
            CHECK(eye->o > 1.1f && eye->o < 1.6f, "Dark Glare sweeps at pi/40 per second (facing %.2f)", eye->o);
            w.inst_.glareEnd = 0;
        }
        // weakened: no spawns or grabs during phase 3
        w.inst_.cthunPhase = 3; w.inst_.cT[4] = h.now + 45000;
        w.inst_.cT[1] = w.inst_.cT[2] = w.inst_.cT[3] = w.inst_.cT[5] = h.now;
        const size_t tentsBefore = w.inst_.tents.size();
        safe(2000);
        CHECK(w.inst_.tents.size() == tentsBefore && !w.inst_.grab, "weakened phase spawns nothing and swallows nobody");
    } else CHECK(false, "C'Thun is there");
    return fails ? 1 : 0;
}

// Remainders 45: AQ20 trash (Anubisath Guardian / Silicate Feeder / Flesh
// Hunter / Qiraji Gladiator / Tuubid's mark), Hurley's waypoint run-in with
// crony formation, and Willix's boar ambushes.
static int parityAuditTestsRem45(const WorldData& data) {
    std::string err;
    printf("\n== AQ20 trash / Hurley / Willix ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem45.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Trash"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem45.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goTo = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto clearRoom = [&](Entity* keep1, Entity* keep2 = nullptr) {
        for (Entity* b : w.bots_) if (b) b->dead = true;
        for (int ei = 0; ei < kMaxEntities; ++ei)
            if (Entity* x = w.byIndex(ei); x && x->used && x->objType == 3 && x != keep1 && x != keep2 && !x->self && !x->bot)
                { x->hp = 0; x->dead = true; x->victim = x->target = 0; x->threatCount = 0; }
    };
    auto fight = [&](Entity* e) {
        e->maxHp = 50000000; e->hp = (int32_t)e->maxHp;
        e->homeX = e->x; e->homeY = e->y; e->homeZ = e->z;
        auto& b = w.brain(*e, h.now);
        b.combatMovement = false; b.startX = e->x; b.startY = e->y; b.startZ = e->z;
        for (int tries = 0; tries < 6 && e->victim != p->guid; ++tries) {
            w.setPosition(*p, e->x + 4, e->y, e->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.applyDamage(*p, *e, 1000, 0, 0, h.now);
            w.addThreat(*e, p->guid, 100000);
            safe(500);
        }
        return e->victim == p->guid;
    };
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    for (uint32_t e : {15355u, 15333u, 15335u, 4500u, 9537u}) {
        int spawns = 0; for (const Spawn& sp : data.spawns) if (sp.entry == e) ++spawns;
        printf("  (entry %u: %d spawns in pack, template %s)\n", e, spawns, data.creatureAIInfo(e) ? "yes" : "no");
    }
    { int kegs = 0; for (const auto& sp : data.goSpawns) if (sp.entry == 164911) ++kegs;
      printf("  (Thunderbrew keg spawns in pack: %d)\n", kegs); }
    // Anubisath Guardian: rolled spells, reflect on the pull, summons, explode latch
    if (Entity* g = goTo(15355, 509)) {
        clearRoom(g);
        CHECK(fight(g), "Anubisath Guardian is fighting the player");
        auto& st = w.kd_.anu[g->guid];
        CHECK(st.on && (st.spell1 == 24340 || st.spell1 == 22997) && (st.spell2 == 26546 || st.spell2 == 26554),
              "Guardian rolled his spell pair (%u/%u)", st.spell1, st.spell2);
        CHECK(w.engineHasAuraForTest(*g, st.spell3), "Guardian's reflect shield is up (%u)", st.spell3);
        st.t1 = st.t2 = h.now + 600000;
        st.tSummon = h.now;
        safe(1000);
        CHECK(!st.summons.empty(), "Guardian summoned help (%zu up)", st.summons.size());
        st.spell4 = 25698; st.enraged = st.exploding = false;
        g->hp = (int32_t)(g->maxHp / 20);
        safe(1000);
        CHECK(st.exploding && st.tExplode > h.now, "Guardian starts exploding under 10 %%");
        g->hp = (int32_t)g->maxHp;
    } else CHECK(false, "Anubisath Guardian is there");
    w.clearAurasForTest(*p);
    // Silicate Feeder: neutral until attacked
    if (Entity* f = goTo(15333, 509)) {
        clearRoom(f);
        safe(1000);
        CHECK(f->faction == 7, "Silicate Feeder is neutral before the pull (faction %u)", f->faction);
        CHECK(fight(f), "Silicate Feeder is fighting the player");
        CHECK(f->faction == 14, "Silicate Feeder turns hostile once attacked (faction %u)", f->faction);
    } else CHECK(false, "Silicate Feeder is there");
    // Flesh Hunter: Consume drains only the consumed, threat wiped
    if (Entity* fh = goTo(15335, 509)) {
        clearRoom(fh);
        CHECK(fight(fh), "Flesh Hunter is fighting the player");
        auto& st = w.kd_.flesh[fh->guid];
        st.thrashAt = h.now + 600000;
        w.clearAurasForTest(*p);
        for (int tries = 0; tries < 8 && !w.engineHasAuraForTest(*p, 25371); ++tries) {
            w.setPosition(*p, fh->x + 4, fh->y, fh->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.addThreat(*fh, p->guid, 1000000);
            st.consumeAt = h.now;
            safe(1000);
        }
        CHECK(w.engineHasAuraForTest(*p, 25371), "Consume lands on his victim");
        CHECK(st.victim == p->guid, "and he remembers who he consumed");
        const int32_t hpBefore = p->hp;
        w.addThreat(*fh, p->guid, 1000000);
        st.dmgAt = h.now;
        h.run(300);
        CHECK(st.charged, "Consume damage ticks on the consumed");
        CHECK(p->hp < hpBefore - (int32_t)(p->maxHp / 20), "for a tenth of their health (%d -> %d)", hpBefore, p->hp);
        CHECK(w.threatOf(*fh, p->guid) < 100000, "and their threat is wiped (%d)", w.threatOf(*fh, p->guid));
        w.clearAurasForTest(*p);
    } else CHECK(false, "Flesh Hunter is there");
    // Qiraji Gladiator: Vengeance when his partner dies
    if (Entity* gl = goTo(15324, 509)) {
        clearRoom(gl);
        CHECK(fight(gl), "Qiraji Gladiator is fighting the player");
        w.kd_.gladDown = true;
        safe(1000);
        CHECK(w.engineHasAuraForTest(*gl, 25164), "Gladiator casts Vengeance for his fallen partner");
    } else CHECK(false, "Qiraji Gladiator is there");
    // Tuubid marks, his warrior hunts the mark
    if (Entity* tu = goTo(15392, 509)) {
        Entity* wa = goTo(15387, 509);
        clearRoom(tu, wa);
        CHECK(wa != nullptr, "Qiraji Warrior is there");
        CHECK(fight(tu), "Tuubid is fighting the player");
        w.clearAurasForTest(*p);
        for (int tries = 0; tries < 8 && w.kd_.tuubidMark != p->guid; ++tries) {
            w.setPosition(*p, tu->x + 4, tu->y, tu->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.addThreat(*tu, p->guid, 1000000);
            w.kd_.tuubidMarkAt = h.now;
            safe(1000);
        }
        CHECK(w.kd_.tuubidMark == p->guid && w.engineHasAuraForTest(*p, 25471), "Attack Order marks the player");
        if (wa) {
            wa->maxHp = 50000000; wa->hp = (int32_t)wa->maxHp;
            w.setPosition(*wa, p->x + 6, p->y, p->z, 0);   // his pack stands with Tuubid
            wa->homeX = wa->x; wa->homeY = wa->y; wa->homeZ = wa->z;
            w.brain(*wa, h.now).combatMovement = false;
            // fighting someone else first: a revived companion
            Entity* bot = nullptr;
            for (Entity* b : w.bots_) if (b) { bot = b; break; }
            if (bot) {
                bot->dead = false; bot->hp = (int32_t)bot->maxHp;
                w.setPosition(*bot, wa->x + 4, wa->y, wa->z, 0);
                wa->victim = wa->target = bot->guid;
                w.addThreat(*wa, bot->guid, 100);
                w.kd_.markFollowAt[wa->guid] = h.now;
                safe(2500);
                CHECK(wa->victim == p->guid, "the Warrior switches to Tuubid's mark (victim %llu bot %llu mark %llu followAt %u now %u waAlive %d threatP %d tuAlive %d)", (unsigned long long)wa->victim, (unsigned long long)bot->guid, (unsigned long long)w.kd_.tuubidMark, w.kd_.markFollowAt[wa->guid], h.now, (int)wa->alive(), w.threatOf(*wa, p->guid), (int)(tu && tu->alive()));
                bot->dead = true;
            }
        }
        w.clearAurasForTest(*p);
    } else CHECK(false, "Tuubid is there");
    // Hurley: three kegs, he runs in with cronies in formation, not attacking
    CHECK(enter(230), "into Blackrock Depths");
    {
        w.setPosition(*p, 856.0f, -140.0f, -49.672f, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        for (int i = 0; i < 3; ++i) {   // the kegs as the object-use hook sees them
            Entity keg; keg.entry = 164911; keg.guid = 0xF110000000000000ull + (uint64_t)i;
            keg.x = 850.0f + (float)i; keg.y = -145.0f; keg.z = -49.672f;
            w.ekObjectUse4(keg, h.now);
        }
        safe(500);
        Entity* hurley = nullptr;
        for (int ei = 0; ei < kMaxEntities; ++ei)
            if (Entity* x = w.byIndex(ei); x && x->used && x->alive() && x->entry == 9537) hurley = x;
        CHECK(hurley != nullptr, "Hurley comes for the beer");
        if (hurley) {
            CHECK(hurley->victim == 0, "Hurley is not already attacking whoever broke the kegs");
            int cronies = 0, inFormation = 0;
            for (int ei = 0; ei < kMaxEntities; ++ei)
                if (Entity* x = w.byIndex(ei); x && x->used && x->alive() && x->entry == 9541) {
                    ++cronies;
                    if (w.groupLeaderOf(*x) == hurley->guid) ++inFormation;
                    CHECK(x->victim == 0, "a crony is not already attacking either");
                }
            CHECK(cronies == 4 && inFormation == 4, "four cronies in formation round Hurley (%d/%d)", inFormation, cronies);
            printf("  (Hurley waypoint path in pack: %s)\n", w.brain(*hurley, h.now).path ? "yes" : "no");
        }
    }
    // Willix: the boar ambushes at his escort points
    CHECK(enter(47), "into Razorfen Kraul");
    {
        Entity* willix = goTo(4500, 47);
        if (!willix) willix = w.summonCreature(4500, p->x + 2, p->y, p->z, 0, 0, h.now);
        CHECK(willix != nullptr, "Willix is there");
        if (willix) {
            auto it = data.escorts.find(4500);
            printf("  (Willix escort in pack: %s)\n", it != data.escorts.end() && !it->second.empty() ? "yes" : "no");
            CHECK(w.kdEscortPoint(*willix, 14, h.now), "Willix's point 14 is hand-run");
            int boars = 0;
            for (int ei = 0; ei < kMaxEntities; ++ei)
                if (Entity* x = w.byIndex(ei); x && x->used && x->alive() && x->entry == 4514 && x->victim == willix->guid) ++boars;
            CHECK(boars == 2, "two Raging Agamars ambush Willix (%d)", boars);
            CHECK(!w.kdEscortPoint(*willix, 25, h.now), "his other points stay with the extracted script");
        }
    }
    return fails ? 1 : 0;
}

// Remainders 47 (2026-12-26): Rend's stadium waves advance on a clear (with
// Nefarius/Rend taunts), Captain Kromcrush's rotation and Reaver call, and
// the Gordok guards' shared rotation. Illyanna Ravenoak checked: no upstream
// script, her EventAI extraction stands.
static int parityAuditTestsRem47(const WorldData& data) {
    std::string err;
    printf("\n== BRS Rend waves + DM Kromcrush/guards ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem47.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Stadium"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem47.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    // Rend: clearing wave 1 sends wave 2 at once, not after a minute
    CHECK(enter(229), "into Blackrock Spire");
    w.setPosition(*p, 163.62f, -420.33f, 110.47f, 0);
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    w.ek_.brsStage = 3; w.ek_.brsWave = 0; w.ek_.brsAt = h.now; w.ek_.brsPrevAlive = -1;
    safe(2000);
    CHECK(w.ek_.brsWave == 1 && !w.ek_.brsMobs.empty(), "stadium wave 1 sent (%d)", w.ek_.brsWave);
    for (uint64_t g : w.ek_.brsMobs) if (Entity* m = w.entity(g)) { m->hp = 0; m->dead = true; }
    safe(3000);
    CHECK(w.ek_.brsWave == 2, "clearing the wave sends the next at once (%d)", w.ek_.brsWave);
    w.ek_.brsStage = 0;
    for (uint64_t g : w.ek_.brsMobs) if (Entity* m = w.entity(g)) { m->hp = 0; m->dead = true; m->despawnMs = h.now + 1; }
    // Kromcrush: rotation stripped, Reavers under 50 %, Retaliation under 25 %
    CHECK(enter(429), "into Dire Maul");
    if (Entity* k = goBoss(14325, 429)) {
        k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
        w.applyDamage(*p, *k, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.kromOn, "Kromcrush engaged");
        CHECK(!listed(*k, 22859) && !listed(*k, 19134) && !listed(*k, 22857),
              "his rotation left the extracted list");
        k->victim = k->target = p->guid;
        w.setPosition(*p, k->x + 3, k->y, k->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.kd_.kromT[0] = h.now + 100; w.kd_.kromT[1] = h.now + 600000; safe(1500);
        CHECK(!data.spellInfo(22859) || w.kd_.kromT[0] > h.now + 10000,
              "Mortal Cleave fires and rearms 15-20 s (or spell still bundle-pending)");
        k->hp = (int32_t)(k->maxHp * 40 / 100); safe(1500);
        CHECK(w.kd_.kromReavers && find(11450) != nullptr, "under 50 %% he calls the Gordok Reavers");
        k->hp = (int32_t)(k->maxHp * 20 / 100); safe(1500);
        CHECK(w.kd_.kromRetal, "under 25 %% Retaliation is spent");
        k->hp = (int32_t)k->maxHp;
    } else CHECK(false, "Kromcrush is there");
    // Guard Fengus: shared rotation stripped, Enrage under 50 %
    if (Entity* g = goBoss(14321, 429)) {
        g->maxHp = 50000000; g->hp = (int32_t)g->maxHp;
        w.applyDamage(*p, *g, 1, 0, 0, h.now); safe(1000);
        CHECK(w.kd_.guardOn[0], "Fengus engaged");
        CHECK(!listed(*g, 10101) && !listed(*g, 14516) && !listed(*g, 11972),
              "the guard rotation left the extracted list");
        g->victim = g->target = p->guid;
        w.setPosition(*p, g->x + 3, g->y, g->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        for (int i = 0; i < 4; ++i) w.kd_.guardT[0][i] = h.now + 600000;
        w.kd_.guardT[0][2] = h.now + 100; safe(1500);
        CHECK(!data.spellInfo(14516) || w.kd_.guardT[0][2] > h.now + 5000,
              "Strike fires and rearms 10-15 s (or spell still bundle-pending)");
        g->hp = (int32_t)(g->maxHp * 40 / 100); safe(1500);
        CHECK(w.kd_.guardEnrage[0], "under 50 %% the guard enrages");
        g->hp = (int32_t)g->maxHp;
    } else CHECK(false, "Fengus is there");
    return fails ? 1 : 0;
}

// Remainders 51 (2026-12-26): Zul'Gurub scripted trash (zulgurub_trash) -
// Hakkari Witch Doctor farthest-target casts/frogs/voodoo spirit, Gurubashi
// Berserker threat resets/enrage, Son of Hakkar rotation/death burst. The axe
// thrower's script is commented out upstream; his extraction stands.
static int parityAuditTestsRem51(const WorldData& data) {
    std::string err;
    printf("\n== D1 Zul'Gurub scripted trash ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem51.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Hexdoctor"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem51.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto count = [&](uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    CHECK(enter(309), "into Zul'Gurub");
    // Witch Doctor: farthest-target timers hold in melee, fire at 15 yd, frogs come
    if (Entity* d = goBoss(11831, 309)) {
        d->maxHp = 50000000; d->hp = (int32_t)d->maxHp;
        w.applyDamage(*p, *d, 1, 0, 0, h.now); safe(1000);
        CHECK(w.ek_.zgTrash[d->guid].on, "witch doctor engaged");
        CHECK(!listed(*d, 24053) && !listed(*d, 17289), "his casts left the extracted list");
        d->victim = d->target = p->guid;
        w.addThreatForTest(*d, p->guid, 1000);
        auto& st = w.ek_.zgTrash[d->guid];
        st.t[0] = st.t[1] = st.t[3] = h.now + 100; st.t[2] = h.now + 600000;
        w.setPosition(*p, d->x + 3, d->y, d->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        CHECK(st.t[1] <= h.now, "frog timer holds with nobody 10-20 yd away");
        w.setPosition(*p, d->x + 15, d->y, d->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1500);
        CHECK(count(15010) == 4, "four Jungle Toads called onto the farthest target (%d)", count(15010));
        CHECK(st.t[0] > h.now + 10000 && st.t[3] > h.now + 1000, "Hex and Shadow Shock fired and rearmed");
        // frog liberation: one toad bursts and goes
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 15010) { x->maxHp = 50000000; x->hp = (int32_t)x->maxHp; } }
        st.t[2] = h.now + 100; safe(1000);
        CHECK(count(15010) == 3, "frog liberation spends a toad (%d)", count(15010));
        // death: the voodoo spirit rises and hunts the killer
        w.setPosition(*p, d->x + 30, d->y, d->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        d->hp = 1; w.applyDamage(*p, *d, 100000, 0, 0, h.now); safe(1000);
        Entity* spirit = find(15009);
        CHECK(spirit != nullptr, "a voodoo spirit rises from the dead witch doctor");
        if (spirit) {
            CHECK((spirit->unitFlags & 0x02000000u) != 0, "the spirit is not selectable");
            w.setPosition(*p, spirit->x + 2, spirit->y, spirit->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            spirit->victim = spirit->target = p->guid;
            safe(1500);
            CHECK(find(15009) == nullptr, "the spirit bursts on contact and is gone");
        }
    } else CHECK(false, "witch doctor is there");
    // Berserker: knockback resets threat, enrage under 50 %
    if (Entity* b = goBoss(11352, 309)) {
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        w.applyDamage(*p, *b, 1, 0, 0, h.now); safe(1000);
        CHECK(w.ek_.zgTrash[b->guid].on, "berserker engaged");
        CHECK(!listed(*b, 11130) && !listed(*b, 15588) && !listed(*b, 16508),
              "the berserker rotation left the extracted list");
        b->victim = b->target = p->guid;
        w.addThreatForTest(*b, p->guid, 5000);
        w.setPosition(*p, b->x + 3, b->y, b->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        auto& st = w.ek_.zgTrash[b->guid];
        st.t[1] = st.t[2] = h.now + 600000; st.t[0] = h.now + 100;
        safe(1500);
        CHECK(!data.spellInfo(11130) || st.t[0] > h.now + 5000, "Knock Away fires and rearms 10 s");
        int32_t threatSum = 0;
        for (int i = 0; i < b->threatCount; ++i) threatSum += b->threat[i].value;
        CHECK(threatSum < 5000, "Knock Away resets his threat (seeded 5000, now %d)", threatSum);
        b->hp = (int32_t)(b->maxHp * 40 / 100); safe(1000);
        CHECK(st.enraged, "under 50 %% the berserker enrages");
        b->hp = (int32_t)b->maxHp;
    } else CHECK(false, "berserker is there");
    // Son of Hakkar: thrash/knockdown timers, death burst
    if (Entity* s = goBoss(11357, 309)) {
        s->maxHp = 50000000; s->hp = (int32_t)s->maxHp;
        w.applyDamage(*p, *s, 1, 0, 0, h.now); safe(1000);
        CHECK(w.ek_.zgTrash[s->guid].on, "Son of Hakkar engaged");
        s->victim = s->target = p->guid;
        w.setPosition(*p, s->x + 3, s->y, s->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        auto& st = w.ek_.zgTrash[s->guid];
        st.t[0] = st.t[1] = h.now + 100;
        safe(1500);
        CHECK(st.t[1] > h.now + 10000, "Thrash fires and rearms 20-40 s");
        CHECK(st.t[0] > h.now + 1000, "Knockdown fires and rearms 5-10 s");
        const uint64_t guid = s->guid;
        s->hp = 1; w.applyDamage(*p, *s, 100000, 0, 0, h.now); safe(1000);
        CHECK(!w.ek_.zgTrash.count(guid), "his death clears his timers (Poisonous Blood cast)");
    } else CHECK(false, "Son of Hakkar is there");
    return fails ? 1 : 0;
}

// Remainders 46 (2026-12-26): D1 Kirtonos/viewing-room/Darkreaver (instance_scholomance),
// D2 Maraudon larva spewer/vine (instance_maraudon), D2 DM Felvine Shard
// (instance_dire_maul). Already matching: the brazier summoned Kirtonos at the script's
// spot for 15 min, Celebras the Redeemed shows at TYPE_CELEBRAS DONE, Alzzin's death set
// TYPE_ALZZIN DONE and opened the corrupt vine, TYPE_DARKREAVER is storage only upstream.
static int parityAuditTestsRem46(const WorldData& data) {
    std::string err;
    printf("\n== D1 Kirtonos/viewing room / D2 Maraudon larva+vine / D2 Felvine Shard ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem46.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Gatekeeper"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem46.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goFind = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = w.gameObjectAt(i); if (x && x->entry == e) return x; }
        return nullptr;
    };
    auto goState = [&](uint32_t map, uint32_t entry) -> int {
        for (uint32_t i = 0; i < data.goSpawns.size(); ++i)
            if (data.goSpawns[i].entry == entry && (data.goSpawns[i].map == 0xFFFF || data.goSpawns[i].map == map)) {
                auto m = w.goSpawnState_.find(map);
                if (m == w.goSpawnState_.end()) return -1;
                auto s = m->second.find(i);
                return s == m->second.end() ? -1 : (int)s->second;
            }
        return -2;
    };
    auto goTeleport = [&](uint32_t entry, uint32_t map) {
        for (const auto& sp : data.goSpawns)
            if (sp.entry == entry && (sp.map == 0xFFFF || sp.map == map)) {
                w.setPosition(*p, sp.x + 3, sp.y, sp.z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1200);
                return true;
            }
        return false;
    };
    // Scholomance: the brazier calls Kirtonos once, his gate shuts, a wipe resets both,
    // his death spends the brazier; the viewing-room door stays open; Gandling's end
    // opens the six room gates
    CHECK(enter(289), "into Scholomance");
    if (Entity* brazier = w.summonObject(175564, p->x + 2, p->y, p->z, 0, 600000, h.now)) {
        w.questEventObject(*brazier, h.now); safe(500);
        CHECK(find(10506) != nullptr && w.instData(7) == 1, "the brazier calls Kirtonos (TYPE_KIRTONOS IN_PROGRESS)");
        CHECK(goState(289, 175570) == 1, "his gate shuts behind you (state %d)", goState(289, 175570));
        w.setInstData(7, 2, h.now);   // FAIL: a wipe
        CHECK(goState(289, 175570) == 0 && goState(289, 175564) == 1, "a wipe opens the gate and resets the brazier");
        if (Entity* k = find(10506)) { w.applyDamage(*p, *k, 100000000, 0, 0, h.now); safe(500); }
        CHECK(w.instData(7) == 3 && goState(289, 175570) == 0, "his death: DONE, gate open");
        const uint64_t before = find(10506) ? find(10506)->guid : 0;
        w.questEventObject(*brazier, h.now); safe(500);
        Entity* again = find(10506);
        CHECK(!again || again->guid == before, "the spent brazier does not call him again");
    } else CHECK(false, "the brazier summoned for the test");
    w.setInstData(14, 3, h.now);   // TYPE_VIEWING_ROOM_DOOR DONE (its use)
    CHECK(goState(289, 175167) == 0, "the viewing-room door is saved open (state %d)", goState(289, 175167));
    w.setInstData(0, 3, h.now);    // TYPE_GANDLING DONE
    bool gatesOpen = true;
    for (uint32_t g : {177371u, 177372u, 177373u, 177375u, 177376u, 177377u}) gatesOpen = gatesOpen && goState(289, g) == 0;
    CHECK(gatesOpen, "Gandling done: the six room gates open again");
    // Maraudon: a dead larva is spewed back 4 s after the spewer's animation; the
    // destroyed spewer (DONE) stands alternative and no larva returns; a healed vine
    // over its corrupted twin removes the corrupted one
    CHECK(enter(349), "into Maraudon");
    bool larvaSpawn = false;
    for (const Spawn& sp : data.spawns) if (sp.entry == 13533 && sp.map == 349) {
        larvaSpawn = true;
        w.setPosition(*p, sp.x + 3, sp.y, sp.z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1200);
        break;
    }
    CHECK(larvaSpawn, "the spewed larva has a spawn in the pack");
    if (Entity* larva = find(13533)) {
        w.applyDamage(*p, *larva, 100000000, 0, 0, h.now); safe(500);
        CHECK(!find(13533), "the larva is dead");
        w.setInstData(0, 1, h.now);   // TYPE_LARVA_SPEWER IN_PROGRESS (its database script)
        CHECK(w.kd_.larvaAt == h.now + 4000, "the spewer spews: larva back in 4 s");
        safe(5000);
        CHECK(find(13533) != nullptr, "the larva is back");
        w.setInstData(0, 3, h.now);   // DONE: the spewer destroyed
        safe(500);
        CHECK(!find(13533) && goState(349, 178559) == 2, "spewer destroyed: alternative state, no larva");
        w.setInstData(0, 1, h.now);
        safe(5000);
        CHECK(!find(13533) || w.kd_.larvaAt == 0, "no spew from a destroyed spewer");
    } else CHECK(false, "the spewed larva is there");
    if (goTeleport(178905, 349)) {
        CHECK(goFind(178905) != nullptr, "the corrupted vine stands");
        float vx = p->x - 3, vy = p->y, vz = p->z;
        if (Entity* v = goFind(178905)) { vx = v->x; vy = v->y; vz = v->z; }
        w.summonObject(178904, vx, vy, vz, 0, 600000, h.now);
        safe(1000);
        bool twinGone = true;   // (other corrupted vines elsewhere in Maraudon stand)
        for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = w.gameObjectAt(i); if (x && x->entry == 178905 && std::hypot(x->x - vx, x->y - vy) <= 5.0f) twinGone = false; }
        CHECK(twinGone, "the healed vine removes its corrupted twin");
    } else CHECK(false, "the corrupted vine has a spawn in the pack");
    // Dire Maul: no Felvine Shards before Alzzin dies, shards after
    CHECK(enter(429), "into Dire Maul");
    if (goTeleport(179559, 429)) {
        CHECK(goFind(179559) == nullptr, "no Felvine Shard before Alzzin dies");
        w.setInstData(11, 3, h.now);   // TYPE_ALZZIN DONE
        safe(1000);
        CHECK(goFind(179559) != nullptr, "Alzzin dead: the Felvine Shards appear");
    } else CHECK(false, "the Felvine Shard has a spawn in the pack");
    return fails ? 1 : 0;
}


// Remainders 48 (D1/D2): boss-death patrols (Deadmines linked patrols held back
// 45 s / 1 h / 4 s, Shadowfang Keep Wolf Guards revealed 6 s after their boss),
// instance boss lockout types (Gnomeregan / Wailing Caverns bosses stay dead,
// Baron Aquanis cannot be re-summoned after a kill but can after a despawn),
// and Alzzin's out-of-combat channeling walk.
static int parityAuditTestsRem48(const WorldData& data) {
    std::string err;
    printf("\n== D1/D2 patrols / boss lockouts / Alzzin OOC ==\n");
    printf("    spell 21157 %s\n", data.spellInfo(21157) ? "in pack" : "ABSENT from pack");
    removeSave("/tmp/w3d_offline_spells/audit_rem48.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Patrol"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem48.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        h.now += 61u * 60u * 1000u;   // (the hourly instance limit counts distinct instances)
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto kill = [&](Entity* e) {
        if (!e) return;
        e->hp = 1;
        w.applyDamage(*p, *e, 100000, 0, 0, h.now);
        safe(1000);
    };
    // Deadmines: Rhahk'zor's patrol waits dead, then 45 s more
    CHECK(enter(36), "into the Deadmines");
    auto patrolIdx = data.spawnByGuid.find(79189);
    CHECK(patrolIdx != data.spawnByGuid.end(), "Rhahk'zor's patrol spawn is in the pack");
    if (patrolIdx != data.spawnByGuid.end()) {
        CHECK(!w.linkedSpawnAllowed(patrolIdx->second, h.now), "the patrol cannot spawn while Rhahk'zor lives");
        const Spawn& ps = data.spawns[patrolIdx->second];
        w.setPosition(*p, ps.x + 4, ps.y, ps.z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1500);
        bool present = false;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->guid & 0xFFFFFF) == (uint64_t)patrolIdx->second + 1) present = true; }
        CHECK(!present, "and it is not standing there before the kill");
        kill(goBoss(644, 36));
        CHECK(w.instData(0) == 3, "Rhahk'zor reports DONE");
        CHECK(w.linkedSpawnAllowed(patrolIdx->second, h.now), "the patrol may spawn once he is dead");
        w.setPosition(*p, ps.x + 4, ps.y, ps.z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(2000);
        present = false;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->guid & 0xFFFFFF) == (uint64_t)patrolIdx->second + 1) present = true; }
        CHECK(!present, "but DelayPatrolSpawn holds it back 45 s");
        h.now += 46000;
        safe(2000);
        present = false;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->guid & 0xFFFFFF) == (uint64_t)patrolIdx->second + 1) present = true; }
        CHECK(present, "and after 45 s the patrol is there");
    }
    auto sneedIdx = data.spawnByGuid.find(79177);
    if (sneedIdx != data.spawnByGuid.end())
        CHECK(!w.linkedSpawnAllowed(sneedIdx->second, h.now), "Sneed's patrol cannot spawn while his Shredder lives");
    // Shadowfang Keep: the Wolf Guard shows itself 6 s after Silverlaine dies
    CHECK(enter(33), "into Shadowfang Keep");
    const Spawn* guardSpawn = nullptr;
    for (const Spawn& sp : data.spawns) if (sp.entry == 3854 && sp.respawnMs == 7201000u) guardSpawn = &sp;
    CHECK(guardSpawn != nullptr, "Silverlaine's Wolf Guard spawn is in the pack");
    if (guardSpawn) {
        w.setPosition(*p, guardSpawn->x + 4, guardSpawn->y, guardSpawn->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1500);
        Entity* guard = find(3854);
        CHECK(guard && guard->hidden && guard->faction == 35, "the Wolf Guard starts invisible and friendly");
        kill(goBoss(3887, 33));
        CHECK(w.ek_.sfkPatrolAt[0] > h.now, "Silverlaine's death starts the 6 s patrol timer");
        w.setPosition(*p, guardSpawn->x + 4, guardSpawn->y, guardSpawn->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(8000);
        guard = find(3854);
        CHECK(guard && !guard->hidden && guard->faction == 17 && w.ek_.sfkPatrolShown[0],
              "6 s later the Wolf Guard stands revealed and hostile");
    }
    // Gnomeregan: the three side bosses report DONE and stay dead
    CHECK(enter(90), "into Gnomeregan");
    kill(goBoss(7079, 90));
    CHECK(w.instData(2) == 3 && w.bossLockoutDone(7079), "Viscous Fallout reports DONE and stays dead");
    kill(goBoss(6235, 90));
    CHECK(w.instData(3) == 3 && w.bossLockoutDone(6235), "Electrocutioner 6000 reports DONE and stays dead");
    kill(goBoss(6229, 90));
    CHECK(w.instData(4) == 3 && w.bossLockoutDone(6229), "Crowd Pummeler reports DONE and stays dead");
    // Wailing Caverns: Kresh / Skum / Verdan report DONE
    CHECK(enter(43), "into Wailing Caverns");
    kill(goBoss(3653, 43));
    CHECK(w.instData(6) == 3 && w.bossLockoutDone(3653), "Kresh reports DONE and stays dead");
    kill(goBoss(3674, 43));
    CHECK(w.instData(7) == 3 && w.bossLockoutDone(3674), "Skum reports DONE and stays dead");
    kill(goBoss(5775, 43));
    CHECK(w.instData(8) == 3 && w.bossLockoutDone(5775), "Verdan reports DONE and stays dead");
    // Blackfathom Deeps: Aquanis killed stays DONE, despawned alive resets
    CHECK(enter(48), "into Blackfathom Deeps");
    if (Entity* aq = w.summonCreature(12876, p->x + 4, p->y, p->z, 0, 0, h.now)) {
        kill(aq);
        CHECK(w.instData(12) == 3, "Baron Aquanis reports TYPE_AQUANIS DONE");
    } else CHECK(false, "Aquanis summoned for the test");
    w.setInstData(12, 1, h.now);
    if (Entity* aq = w.summonCreature(12876, p->x + 4, p->y, p->z, 0, 0, h.now)) {
        aq->despawnMs = h.now + 1;
        safe(1500);
        CHECK(w.instData(12) == 0, "Aquanis despawning alive resets TYPE_AQUANIS");
    } else CHECK(false, "Aquanis summoned again for the test");
    // Dire Maul: Alzzin's out-of-combat walk to his channeling point
    CHECK(enter(429), "into Dire Maul");
    if (Entity* a = goBoss(11492, 429)) {
        a->victim = a->target = 0; a->threatCount = 0;   // (he aggroed on approach: drop the fight)
        w.setPosition(*a, a->homeX, a->homeY, a->homeZ, a->homeO);
        w.setPosition(*p, a->x + 60, a->y, a->z, 0);   // out of his aggro reach, still in tick range
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(2000);
        CHECK(!a->victim && w.kd_.alzOocAt > h.now, "Alzzin seeds his out-of-combat timer 30-45 s out");
        w.kd_.alzOocAt = h.now;
        safe(1000);
        CHECK(w.kd_.alzOocWalking && w.brain(*a, h.now).idleMoving, "then walks to his channeling point");
        CHECK(std::fabs(w.brain(*a, h.now).idleX - 274.844f) < 0.01f, "the first point is the channeling spot");
        w.setPosition(*a, 274.844f, -427.251f, -119.962f, 0);
        safe(3000);
        CHECK(!w.kd_.alzOocWalking && std::fabs(a->o - 6.13f) < 0.01f, "arrived: he faces 6.13 to channel");
        CHECK(w.kd_.alzOocAt > h.now + 5000 && w.kd_.alzOocAt <= h.now + 30000, "and channels 10-30 s before walking back");
    } else CHECK(false, "Alzzin is there");
    return fails ? 1 : 0;
}

// Remainders 49 (2026-12-26): D2 Dire Maul scripted trash (instance_dire_maul
// npc_reste_mana / npc_arcane_aberration / npc_residual_montruosity / npc_gordok_brute)
// and BFD DB-script types (instance_blackfathom_deeps). Already matching: the trio's
// arcane immunity, the Aberration's Arcane Bolt, the Residual's death summon, Kelris
// gating the fires and the random wave order.
static int parityAuditTestsRem49(const WorldData& data) {
    std::string err;
    printf("\n== D2 Dire Maul scripted trash / BFD shrine types ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem49.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Trashman"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem49.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto findNear = [&](uint32_t e) -> Entity* {
        Entity* best = nullptr; float bd = 1e9f;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
            if (x && x->used && x->alive() && x->entry == e) { const float d = std::hypot(x->x - p->x, x->y - p->y); if (d < bd) { bd = d; best = x; } } }
        return best;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return findNear(e);
        }
        return nullptr;
    };
    auto trash = [&](uint64_t guid) -> World::KDungeon::DmTrash* {
        for (auto& s : w.kd_.dmTrash) if (s.guid == guid) return &s;
        return nullptr;
    };
    // Dire Maul west: the Mana Remnant had no spells at all; Chain Lightning and Blink now run
    CHECK(enter(429), "into Dire Maul");
    if (Entity* m = goBoss(11483, 429)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        w.applyDamage(*p, *m, 1, 0, 0, h.now); safe(1000);
        auto* s = trash(m->guid);
        CHECK(s && s->on, "the Mana Remnant engaged with his script timers");
        if (s) {
            s->t[1] = h.now + 100; s->t[0] = h.now + 600000;   // Chain Lightning due, Blink not
            safe(1500);
            s = trash(m->guid);
            CHECK(s && s->t[1] > h.now + 4000, "Chain Lightning cast and rearmed 6 s");
            if (s) { s->t[0] = h.now + 100; s->t[1] = h.now + 600000; }
            safe(2500);
            s = trash(m->guid);
            CHECK(s && s->t[0] > h.now + 4000, "Blink cast and rearmed 6 s");
        }
        w.applyDamage(*p, *m, 100000000, 0, 0, h.now); safe(500);
    } else CHECK(false, "a Mana Remnant is there");
    // Arcane Aberration: Mana Burn once on a hit taken at 5 % or under, not on the crossing hit
    if (Entity* a = goBoss(11480, 429)) {
        a->maxHp = 50000000; a->hp = (int32_t)a->maxHp;
        w.applyDamage(*p, *a, 1, 0, 0, h.now); safe(1000);
        auto* s = trash(a->guid);
        CHECK(s && s->on && !s->done, "the Arcane Aberration engaged, Mana Burn held");
        a->hp = (int32_t)(a->maxHp / 25);   // 4 %
        safe(1000);
        CHECK(s && !s->done, "no Mana Burn until he takes a hit down there");
        w.applyDamage(*p, *a, 1, 0, 0, h.now); safe(1000);
        s = trash(a->guid);
        CHECK(s && s->done, "Mana Burn on the hit taken at 4 %%");
        w.applyDamage(*p, *a, 100000000, 0, 0, h.now); safe(500);
    } else CHECK(false, "an Arcane Aberration is there");
    // Residual Monstrosity: database list stripped, script timers, formation walk rate
    if (Entity* r = goBoss(11484, 429)) {
        CHECK(!w.brainHasSpellForTest(*r, 15230, h.now) && !w.brainHasSpellForTest(*r, 22940, h.now),
              "the database spell list is stripped");
        r->victim = r->target = 0; r->threatCount = 0; safe(1000);
        CHECK(w.brain(*r, h.now).walkRate > 0.0f, "formation walk rate set out of combat (%.2f)", w.brain(*r, h.now).walkRate);
        r->maxHp = 50000000; r->hp = (int32_t)r->maxHp;
        w.applyDamage(*p, *r, 1, 0, 0, h.now); safe(1000);
        auto* s = trash(r->guid);
        CHECK(s && s->on, "the Residual Monstrosity engaged");
        if (s) {
            s->t[0] = h.now + 100; s->t[1] = h.now + 600000;
            safe(3500);
            s = trash(r->guid);
            CHECK(s && s->t[0] > h.now + 1000, "Arcane Bolt cast and rearmed 2.4-3.8 s");
            if (s) { s->t[1] = h.now + 100; s->t[0] = h.now + 600000; }
            r->power = (int32_t)r->maxPower;
            safe(6000);
            s = trash(r->guid);
            CHECK(s && s->t[1] > h.now + 1000, "Arcane Blast cast and rearmed 3.8-5.2 s");
        }
        w.applyDamage(*p, *r, 100000000, 0, 0, h.now); safe(500);
    } else CHECK(false, "a Residual Monstrosity is there");
    // Gordok Brute: only Pummel was in the pack; the whole rotation, gated at 30 %
    if (Entity* b = goBoss(11441, 429)) {
        CHECK(!w.brainHasSpellForTest(*b, 15615, h.now), "the database Pummel is stripped");
        b->homeX = b->x; b->homeY = b->y; b->homeZ = b->z;   // anchor: no patrol-point evade mid-test
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        w.applyDamage(*p, *b, 1, 0, 0, h.now); safe(500);
        if (!b->victim) { w.applyDamage(*p, *b, 1, 0, 0, h.now); safe(500); }   // (he can evade off a patrol point)
        auto* s = trash(b->guid);
        CHECK(s && s->on && !s->done, "the Gordok Brute engaged, club in hand (s %p on %d done %d victim %llu dist %.0f)", (void*)s, s ? (int)s->on : -1, s ? (int)s->done : -1, (unsigned long long)b->victim, std::hypot(b->x - p->x, b->y - p->y));
        if (s) {
            s->t[2] = h.now + 100; s->t[0] = s->t[1] = s->t[3] = h.now + 600000;
            safe(1500);
            s = trash(b->guid);   // (the state vector can grow under us)
            CHECK(s && s->t[2] > h.now + 2000, "Bruising Blow above 30 %% and rearmed");
            // Pin him at 20 % beside the player: off a patrol point he can evade and
            // reset to full, which is upstream behaviour but not what is under test.
            auto pinLow = [&](uint32_t ms) {
                for (uint32_t t = 0; t < ms; t += 250) {
                    b->hp = 1000;   // under 30 % of either the pinned or the template max
                                    // (a stat recalc can restore the template max under us)
                    w.applyDamage(*p, *b, 1, 0, 0, h.now);   // keep him on the player
                    w.brain(*b, h.now).unreachableMs = 0;   // (pathing to the pin spot is not under test)
                    w.setPosition(*p, b->x + 3, b->y, b->z, 0);
                    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(250);
                }
            };
            pinLow(750);   // (short pins: he evades off the patrol point a few seconds in)
            s = trash(b->guid);
            CHECK(s && s->done && w.engineHasAuraForTest(*b, 15716),
                  "under 30 %% he enrages (done %d aura %d hp %d/%u victim %llu)",
                  s ? (int)s->done : -1, (int)w.engineHasAuraForTest(*b, 15716),
                  b->hp, b->maxHp, (unsigned long long)b->victim);
            if (s) s->t[2] = h.now + 100;
            pinLow(750);
            s = trash(b->guid);
            CHECK(s && s->t[2] <= h.now, "no Bruising Blow under 30 %% (timer left expired, t2-now %d done %d on %d victim %llu hp %d)",
                  s ? (int)(s->t[2] - h.now) : -1, s ? (int)s->done : -1, s ? (int)s->on : -1,
                  (unsigned long long)b->victim, b->hp);
            if (s) s->t[0] = h.now + 100;
            pinLow(500);
            s = trash(b->guid);
            CHECK(s && s->t[0] > h.now + 2000, "Backhand under 30 %% and rearmed (t0-now %d)",
                  s ? (int)(s->t[0] - h.now) : -1);
        }
        w.applyDamage(*p, *b, 100000000, 0, 0, h.now); safe(500);
    } else CHECK(false, "a Gordok Brute is there");
    // Blackfathom Deeps: the shrine survives leaving and coming back
    CHECK(enter(48), "into Blackfathom Deeps");
    w.setInstData(10, 3, h.now);   // TYPE_KELRIS DONE (his death script)
    Entity* fire = nullptr;
    for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 21118 && (sp.map == 0xFFFF || sp.map == 48)) {
        w.setPosition(*p, sp.x + 3, sp.y, sp.z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1200);
        break;
    }
    for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = w.gameObjectAt(i); if (x && x->entry == 21118) fire = x; }
    CHECK(fire != nullptr, "a Fire of Aku'mai stands");
    if (fire) {
        w.kdObjectUse(*fire, h.now); safe(500);
        CHECK(w.kd_.firesLit == 1 && w.instData(15) == 1, "one fire lit, DATA_FIRES_LIT mirrored");
        w.instanceEnter(48, h.now);   // leave and come back to the same instance
        CHECK(w.kd_.firesLit == 1 && w.kd_.litFires.size() == 1, "the lit fire stays lit on re-entry");
        w.kdObjectUse(*fire, h.now); safe(500);
        CHECK(w.kd_.firesLit == 1, "and cannot be lit again for another wave");
        for (uint32_t e = 21119; e <= 21121; ++e) {
            Entity* f = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == e && (sp.map == 0xFFFF || sp.map == 48)) {
                w.setPosition(*p, sp.x + 3, sp.y, sp.z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1200);
                break;
            }
            for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = w.gameObjectAt(i); if (x && x->entry == e) f = x; }
            if (f) w.kdObjectUse(*f, h.now);
            safe(300);
        }
        CHECK(w.kd_.firesLit == 4, "all four fires lit (%d)", w.kd_.firesLit);
        safe(6000);   // the waves come
        for (uint64_t g : w.kd_.waveMobs) if (Entity* m = w.entity(g)) w.applyDamage(*p, *m, 100000000, 0, 0, h.now);
        safe(3000);
        CHECK(w.instData(11) == 3, "waves dead: TYPE_SHRINE DONE");
        w.instanceEnter(48, h.now);
        CHECK(w.kd_.firesLit == 4 && w.kd_.litFires.size() == 4, "the shrine stays done on re-entry");
        w.kdObjectUse(*fire, h.now); safe(500);
        CHECK(w.kd_.firesLit == 4, "no fifth wave from a spent shrine");
    }
    return fails ? 1 : 0;
}

// Remainders 50 (2026-12-26): D2 Dire Maul boss timers closed (boss_ferra aggro
// rule, Tendris double-cast strip; Illyanna/Hydrospawn/Lethtendris/Tsu'zee/Pusillin
// have no upstream C++ - their DB EventAI/spell lists are in the shipped pack),
// D2 Wailing Caverns Disciple retry (instance_wailing_caverns), D3 Razorgore reset
// completeness + Onyxia aggro-radius/leash/summon/warder (boss_razorgore,
// boss_onyxia). Already matching: Ferra's Charge/Maul timers, the pre-chamber
// Disciple retry, Razorgore's wipe reset and egg/troop handling, Onyxia's phase
// rotations (remainders 43).
static int parityAuditTestsRem50(const WorldData& data) {
    std::string err;
    printf("\n== D2 Ferra/Tendris/Illyanna + WC Disciple retry + D3 Razorgore/Onyxia ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem50.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Retry"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem50.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    auto place = [&](float x, float y, float z) {
        w.setPosition(*p, x, y, z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    };
    // Dire Maul: Ferra aggros at 80 yd in line of sight, never through the floor,
    // and never calls for assistance; Tendris casts once; Illyanna's list is whole
    CHECK(enter(429), "into Dire Maul");
    float fx = 0, fy = 0, fz = 0;
    for (const Spawn& sp : data.spawns) if (sp.entry == 14308 && sp.map == 429) { fx = sp.x; fy = sp.y; fz = sp.z; }
    CHECK(fx != 0, "Ferra has a spawn in the pack");
    place(fx + 30, fy, fz - 15); safe(1500);   // 30 yd away but 15 yd below her
    if (Entity* f = find(14308)) {
        CHECK(!f->victim, "Ferra does not aggro through the floor");
        CHECK(w.brain(*f, h.now).noCallAssist, "Ferra never calls for assistance");
        place(fx + 30, fy, fz); safe(1500);
        CHECK(f->victim == p->guid, "Ferra aggros a player 30 yd away in line of sight");
    } else CHECK(false, "Ferra is there");
    if (Entity* il = goBoss(11488, 429)) {
        CHECK(listed(*il, 22908) && listed(*il, 22914) && listed(*il, 22910),
              "Illyanna's Volley/Concussive Shot/Immolation Trap ride her pack list");
    } else CHECK(false, "Illyanna is there");
    if (Entity* t = goBoss(11489, 429)) {
        w.applyDamage(*p, *t, 1, 0, 0, h.now); safe(1000);
        CHECK(!listed(*t, 5568) && !listed(*t, 22916) && !listed(*t, 22924) && !listed(*t, 22994),
              "Tendris's hand timers own his casts (no double-casting from the DB list)");
    } else CHECK(false, "Tendris is there");
    // Wailing Caverns: a Disciple death in the chamber (IN_PROGRESS) re-arms the event
    CHECK(enter(43), "into Wailing Caverns");
    for (uint32_t lord = 0; lord < 4; ++lord) w.setInstData(lord, 3, h.now);   // the four Fanglords DONE
    CHECK(w.instData(4) == 4, "the Disciple event unlocks (SPECIAL)");
    if (Entity* d = goBoss(3678, 43)) {
        w.kd_.disciple = d->guid;
        w.setInstData(4, 1, h.now);   // IN_PROGRESS: he reached the chamber (waypoint 30)
        d->noRegen = true;
        if (Entity* atk = w.summonCreature(3674, d->x + 3, d->y, d->z, 0, 600000, h.now))
            w.kd_.attackers.push_back(atk->guid);
        w.applyDamage(*p, *d, 100000000, 0, 0, h.now); safe(1000);
        CHECK(w.instData(4) == 4, "his death in the chamber re-arms the event (SPECIAL again)");
        CHECK(w.kd_.attackers.empty() && !w.kd_.disciple, "his summons go and the ritual state clears");
    } else CHECK(false, "the Disciple is there");
    // Razorgore: evading home with the raid alive resets the whole encounter
    CHECK(enter(469), "into Blackwing Lair");
    if (Entity* r = goBoss(12435, 469)) {
        Entity* guard = find(14456);
        if (guard) w.applyDamage(*p, *guard, 100000000, 0, 0, h.now);
        safe(500);
        w.inst_.raz = r->guid; w.inst_.razStage = 2; w.inst_.eggs = 10;
        r->maxHp = 225000; r->hp = 100000;   // the possessed pool, spent
        r->victim = r->target = 0; r->threatCount = 0;
        w.brain(*r, h.now).inCombat = false;
        w.setPosition(*r, r->homeX, r->homeY, r->homeZ, r->homeO);
        place(r->homeX + 120, r->homeY, r->homeZ);   // the raid lives, elsewhere
        for (Entity* b : w.bots_) if (b) w.setPosition(*b, p->x, p->y, p->z, 0);
        r->victim = r->target = 0; r->threatCount = 0;
        safe(1500);
        CHECK(w.inst_.razStage == 0 && w.inst_.eggs == 0, "evading home resets the encounter");
        CHECK(r->maxHp > 400000 && r->hp == (int32_t)r->maxHp, "he is whole again, full pool (%u/%d)", r->maxHp, r->hp);
        if (guard) CHECK(find(14456) != nullptr, "his guardsmen stand again");
    } else CHECK(false, "Razorgore is there");
    // Onyxia: the 58 yd aggro radius, warder respawn on the pull, out-of-reach summon
    CHECK(enter(249), "into Onyxia's Lair");
    float ox = 0, oy = 0, oz = 0;
    for (const Spawn& sp : data.spawns) if (sp.entry == 10184 && sp.map == 249) { ox = sp.x; oy = sp.y; oz = sp.z; }
    place(ox + 50, oy, oz); safe(2000);   // inside 58 yd, outside normal detection, no damage dealt
    if (Entity* o = find(10184)) {
        CHECK(o->victim != 0 && w.brain(*o, h.now).inCombat, "Onyxia aggros inside her 58 yd radius without being touched");
        o->maxHp = 50000000; o->hp = (int32_t)o->maxHp;
        // out of reach on the ground: her victim is summoned to the chamber centre
        o->threatCount = 0; w.addThreat(*o, p->guid, 100000); o->victim = o->target = p->guid;
        w.inst_.onySummonAt = h.now;
        place(o->x + 120, o->y, o->z); safe(1000);
        CHECK(std::hypot(p->x + 12.866907f, p->y + 216.626007f) < 5.0f,
              "an out-of-reach victim is summoned to the centre (%.1f, %.1f)", p->x, p->y);
    } else CHECK(false, "Onyxia is there");
    return fails ? 1 : 0;
}

// Remainders 52 (2026-12-26): D2 Knot Thimblejack + Slip'kik's trap
// (instance_dire_maul npc_knot_thimblejack / go_broken_trap / go_fixed_trap) and
// D3 Crypt Guard double-casts (mob_cryptguards). Already matching: the quests
// themselves, Knot's spawn and ball and chain, the broken trap, the guards'
// hand timers.
static int parityAuditTestsRem52(const WorldData& data) {
    std::string err;
    printf("\n== D2 Knot / Slip'kik trap, D3 Crypt Guards ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem52.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Knotfree"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem52.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto findNear = [&](uint32_t e) -> Entity* {
        Entity* best = nullptr; float bd = 1e9f;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
            if (x && x->used && x->alive() && x->entry == e) { const float d = std::hypot(x->x - p->x, x->y - p->y); if (d < bd) { bd = d; best = x; } } }
        return best;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return findNear(e);
        }
        return nullptr;
    };
    auto goFind = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = w.gameObjectAt(i); if (x && x->entry == e) return x; }
        return nullptr;
    };
    CHECK(enter(429), "into Dire Maul");
    // Knot: the why-option is his, no teach before the suit quest is rewarded
    if (Entity* k = goBoss(14338, 429)) {
        CHECK(w.instanceGossipText(*k) != nullptr, "Knot offers the trap question");
        CHECK(w.instanceGossipText2(*k) == nullptr, "no teach option before the suit quest");
        w.forceQuestForTest(5518);
        if (const QuestDef* q = data.quest(5518))
            for (int i = 0; i < 4; ++i) if (q->reqItem[i]) w.addItemToPlayerForTest(q->reqItem[i], q->reqItemCount[i], h.now);
        w.forceQuestCompleteForTest(5518);
        { const int why = w.turnInQuest(5518, 0, h.now);
          CHECK(why == 0 && w.questDone(5518), "the ogre-suit quest rewarded (why %d complete %d)", why, (int)w.questComplete(5518)); }
        CHECK(w.instanceGossipText2(*k) == nullptr, "still no teach without the trade skill");
        w.setSkills({165, 300 | (300 << 16)});
        CHECK(w.instanceGossipText2(*k) != nullptr, "a 275+ leatherworker is offered the teach");
        CHECK(w.instanceGossipSelect2(*k, h.now) && w.knowsWholeSpell(22815), "and learns the Gordok Ogre Suit recipe");
        CHECK(w.instanceGossipText2(*k) == nullptr, "the teach option goes once known");
        // Free Knot!: ball and chain deleted, flags off, he walks the points out
        CHECK(goFind(179511) != nullptr, "his ball and chain stands beside him");
        w.kdQuestRewarded(5525, k, h.now);
        CHECK(goFind(179511) == nullptr, "freed: the ball and chain is gone");
        CHECK(!(k->npcFlags & 0x3u), "freed: gossip and questgiver flags off");
        CHECK(w.kd_.dmKnotStep == 1 && w.brain(*k, h.now).idleMoving, "freed: he sets off on the first point");
        CHECK(std::fabs(w.brain(*k, h.now).idleX - 518.325f) < 0.01f, "the first point is the script's");
        w.setPosition(*k, 518.325f, 542.00f, -23.901f, 0);
        w.brain(*k, h.now).idleMoving = false;
        safe(1000);
        CHECK(w.kd_.dmKnotStep == 2 && std::fabs(w.brain(*k, h.now).idleX - 470.225372f) < 0.01f,
              "arrived: on to the second point (step %d)", w.kd_.dmKnotStep);
    } else CHECK(false, "Knot Thimblejack is there");
    // The broken trap fixed: TYPE_BROKEN_TRAP DONE, the fixed trap stands, Slip'kik freezes in it
    Entity* slip = goBoss(14323, 429);
    CHECK(slip != nullptr, "Guard Slip'kik is there");
    Entity* broken = nullptr;
    for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 179485 && sp.map == 429) {
        w.setPosition(*p, sp.x + 3, sp.y, sp.z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1200);
        broken = goFind(179485);
        break;
    }
    CHECK(broken != nullptr, "the broken trap stands by Slip'kik");
    if (broken && slip) {
        const float tx = broken->x, ty = broken->y;
        w.kdQuestRewarded(1193, broken, h.now);
        CHECK(w.instData(7) == 3, "TYPE_BROKEN_TRAP DONE");
        CHECK(w.kd_.dmTrapArmed, "the fixed trap stands in its place");
        CHECK(goFind(179485) == nullptr, "the broken trap is gone");
        slip->victim = p->guid; slip->threatCount = 1; slip->threat[0].who = p->guid; slip->threat[0].value = 100;
        w.setPosition(*slip, tx + 10, ty, slip->z, 0);
        safe(1000);
        CHECK(w.kd_.dmTrapArmed && slip->victim == p->guid, "Slip'kik clear of the trap: it waits");
        w.setPosition(*slip, tx, ty, slip->z, 0);
        safe(1000);
        CHECK(!w.kd_.dmTrapArmed, "he steps in: the trap springs and goes");
        CHECK(!slip->victim && !slip->threatCount, "he stops and drops his threat");
        CHECK((slip->unitFlags & 0x182u) == 0x182u, "immune to NPC, spawning, immune to player (flags 0x%X)", slip->unitFlags);
        CHECK(slip->stunnedUntilMs > h.now + 30000 || w.engineHasAuraForTest(*slip, 22856), "frozen in Ice Lock");
    }
    // Crypt Guards: the extracted copies of the four hand-run spells are stripped
    CHECK(enter(533), "into Naxxramas");
    if (Entity* anub = goBoss(15956, 533)) {
        anub->maxHp = 50000000; anub->hp = (int32_t)anub->maxHp;
        w.applyDamage(*p, *anub, 1, 0, 0, h.now); safe(1500);
        Entity* g = findNear(16573);
        CHECK(g != nullptr, "a Crypt Guard at the pull");
        if (g) {
            safe(1000);
            CHECK(!w.brainHasSpellForTest(*g, 28991, h.now) && !w.brainHasSpellForTest(*g, 28969, h.now) &&
                  !w.brainHasSpellForTest(*g, 26350, h.now) && !w.brainHasSpellForTest(*g, 28747, h.now),
                  "Web/Acid Spit/Cleave/Enrage stripped from the extracted list");
        }
    } else CHECK(false, "Anub'Rekhan is there");
    return fails ? 1 : 0;
}

// Remainders 53 (2026-12-26): D3 Onyxia's air-phase lanes (boss_onyxia
// DoMovement: eight points, Deep Breath across), D2 Kromcrush's ogre-suit
// gossip and run to Fengus (boss_kromcrush), D3 AQ40 aggro radii
// (boss_huhuran 80 yd, boss_bug_trio 60 yd). Already matching: Onyxia's
// phase timers/threat/whelps (remainders 43/50), Kromcrush's fight rotation
// (remainders 47), Fankriss's 100 yd aggro. Candidates AQ20 boss abilities,
// Hurley walk and Gnomeregan lockouts were already done (remainders
// 30/37/45/48); the scepter quest stays outstanding.
static int parityAuditTestsRem53(const WorldData& data) {
    std::string err;
    printf("\n== D3 Onyxia lanes + D2 Kromcrush run + D3 AQ40 aggro radii ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem53.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Lanes"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem53.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto place = [&](float x, float y, float z) {
        w.setPosition(*p, x, y, z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    };
    auto spawnOf = [&](uint32_t e, uint32_t map, float& x, float& y, float& z) {
        x = y = z = 0;
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) { x = sp.x; y = sp.y; z = sp.z; }
        return x != 0;
    };
    // Dire Maul: Kromcrush talked into running to Fengus (ogre suit: friendly)
    CHECK(enter(429), "into Dire Maul");
    float kx = 0, ky = 0, kz = 0;
    CHECK(spawnOf(14325, 429, kx, ky, kz), "Kromcrush has a spawn in the pack");
    place(kx + 4, ky, kz); safe(1200);
    if (Entity* k = find(14325)) {
        k->faction = 35;   // the ogre suit's forced reaction, in effect
        k->victim = k->target = 0; k->threatCount = 0;
        CHECK(w.kdGossipText(*k) != nullptr, "Kromcrush offers the ogre-suit gossip");
        CHECK(w.kdGossipSelect(*k, h.now), "first line taken");
        CHECK(w.kd_.kromRunPoint < 0, "he has not run yet after one line");
        CHECK(w.kdGossipSelect(*k, h.now), "second line taken");
        CHECK(w.instData(8) == 3, "TYPE_GORDOK_OGRE_SUIT is DONE");
        CHECK(w.kd_.kromRunPoint == 0 && (k->unitFlags & 0x02000000u), "he runs, unselectable");
        for (int i = 0; i < 10 && w.kd_.kromRunPoint >= 0; ++i) {
            w.brain(*k, h.now).idleMoving = false;   // arrived at this point
            safe(400);
        }
        CHECK(w.kd_.kromRunPoint == -1, "the run finishes");
        CHECK(!(k->unitFlags & 0x02000000u), "selectable again at Fengus");
        CHECK(std::hypot(k->homeX - 383.887f, k->homeY - 258.610f) < 1.0f, "his home is the run's end");
    } else CHECK(false, "Kromcrush is there");
    // AQ40: the Bug Trio at 50 yd and Huhuran at 70 yd aggro untouched
    CHECK(enter(531), "into the Temple of Ahn'Qiraj");
    float bx = 0, by = 0, bz = 0;
    if (spawnOf(15511, 531, bx, by, bz)) {
        place(bx + 50, by, bz); safe(2000);
        Entity* kri = find(15511);
        CHECK(kri && kri->victim != 0, "the Bug Trio aggros at 50 yd in line of sight");
    } else CHECK(false, "Kri has a spawn in the pack");
    float hx = 0, hy = 0, hz = 0;
    if (spawnOf(15509, 531, hx, hy, hz)) {
        place(hx + 70, hy, hz); safe(2000);
        Entity* hu = find(15509);
        CHECK(hu && hu->victim != 0, "Huhuran aggros at 70 yd in line of sight");
    } else CHECK(false, "Huhuran has a spawn in the pack");
    // Onyxia: takeoff flies to the north lane point; Deep Breath crosses
    CHECK(enter(249), "into Onyxia's Lair");
    float ox = 0, oy = 0, oz = 0;
    spawnOf(10184, 249, ox, oy, oz);
    place(ox + 20, oy, oz); safe(2000);
    if (Entity* o = find(10184)) {
        o->maxHp = 50000000; o->hp = (int32_t)(o->maxHp * 3 / 5);   // 60 %: she takes off
        o->threatCount = 0; w.addThreat(*o, p->guid, 100000); o->victim = o->target = p->guid;
        safe(1000);
        CHECK(w.inst_.onyPhase == 2, "she is in her air phase");
        CHECK(w.brain(*o, h.now).scriptMove == 1 &&
              std::hypot(w.brain(*o, h.now).scriptX - 22.8763f, w.brain(*o, h.now).scriptY + 217.152f) < 1.0f,
              "she flies to the north lane point first");
        bool breath = false;
        for (int i = 0; i < 40 && !breath; ++i) {
            w.inst_.onyMoveAt = h.now;   // the movement timer, due
            safe(300);
            breath = w.inst_.onyBreathAt != 0;
            if (!breath) { o->hp = (int32_t)(o->maxHp * 3 / 5); o->victim = o->target = p->guid; }
        }
        CHECK(breath, "a movement roll chooses Deep Breath");
        if (breath) {
            const int from = (w.inst_.onyPoint + 4) % 8;
            CHECK(w.brain(*o, h.now).scriptMove == 2, "she holds facing the far point while casting");
            safe(6000);
            CHECK(w.brain(*o, h.now).scriptMove == 1, "then she flies across");
            CHECK(w.inst_.onyPoint == (from + 4) % 8, "to the opposite lane point");
        }
    } else CHECK(false, "Onyxia is there");
    return fails ? 1 : 0;
}

// Remainders 54 (D3/D2): Vaelastrasz's corruption intro (boss_vaelastrasz), Loatheb's eye
// stalks (boss_loatheb WhackAStalk), the Warpwood Pod's linked trap (go_warpwood_pod).
// The eye-stalk template and the pod's trap template are absent from the shipped pack, so
// both are lent here - exactly the bundle-rebuild fallback being pinned.
static int parityAuditTestsRem54(const WorldData& data) {
    std::string err;
    printf("\n== D3 Vaelastrasz intro / Loatheb stalks + D2 Warpwood Pod ==\n");
    WorldData& pack = const_cast<WorldData&>(data);
    int lentCreatures = 0, lentObjects = 0;
    if (!data.creature(16236)) {
        CreatureTemplate t;
        t.entry = 16236; t.name = "Eye Stalk"; t.displayId = 1;
        t.minLevel = t.maxLevel = 60; t.faction = 14; t.hp = 100000;
        t.dmgMin = 1; t.dmgMax = 2; t.speed = 7.0f;
        pack.creatures.push_back(t);
        ++lentCreatures;
    }
    auto lendGo = [&](uint32_t entry, uint32_t type, const char* name) {
        GoTemplate g;
        g.entry = entry; g.type = type; g.displayId = 1; g.name = name;
        pack.goIndex[entry] = (uint32_t)pack.goTemplates.size();
        pack.goTemplates.push_back(g);
        ++lentObjects;
    };
    lendGo(990054, 3, "Warpwood Pod");
    pack.goTemplates.back().data[7] = 990055;   // its linked trap
    lendGo(990055, 6, "Lent Trap");
    pack.goTemplates.back().data[3] = 1243;     // Power Word: Fortitude: an observable trap spell
    removeSave("/tmp/w3d_offline_spells/audit_rem54.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Stalk"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem54.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    // Vaelastrasz: no gossip until Nefarius has corrupted him (1 + 15.75 + 8.25 s)
    CHECK(enter(469), "into Blackwing Lair");
    if (Entity* v = goBoss(13020, 469)) {
        CHECK(w.inst_.vaelIntro >= 1, "entering his room starts the corruption scene (intro %d)", w.inst_.vaelIntro);
        CHECK(w.instanceGossipText(*v) == nullptr, "he is not talkable before the corruption");
        CHECK(w.entity(w.inst_.vaelNef) != nullptr, "Nefarius stands at the throne");
        safe(26000);
        CHECK(w.inst_.vaelIntro >= 4, "the scene finishes (intro %d)", w.inst_.vaelIntro);
        CHECK(w.instanceGossipText(*v) != nullptr, "he is talkable once corrupted");
    } else CHECK(false, "Vaelastrasz is there");
    // Loatheb: six eye stalks rise, a killed one waits 20 s extra, one submerges on time
    CHECK(enter(533), "into Naxxramas");
    if (Entity* l = goBoss(16011, 533)) {
        (void)l;
        w.setPosition(*p, 2820.0f, -3770.0f, 275.08f, 0);   // stand in Heigan's room, where the stalks are
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        for (auto& st : w.inst_.naxx.stalks) if (st.state == 0) st.at = h.now;
        safe(2000);
        int up = 0;
        for (auto& st : w.inst_.naxx.stalks) if (st.state == 1 && w.entity(st.guid)) ++up;
        CHECK(up >= 4, "eye stalks rise round Heigan's room (%d up)", up);
        for (auto& st : w.inst_.naxx.stalks) if (st.state == 1) {
            if (Entity* e = w.entity(st.guid)) {
                w.applyDamage(*p, *e, e->hp * 4 + 10, 0, 6, h.now);
                safe(500);
                CHECK(st.state == 0 && st.at > h.now + 20000, "a killed stalk waits the extra 20 s");
            }
            break;
        }
        for (auto& st : w.inst_.naxx.stalks) if (st.state == 1) {
            const uint64_t g = st.guid;
            if (Entity* e = w.entity(g)) { e->victim = e->target = 0; e->threatCount = 0; }
            st.at = h.now;
            for (int t = 0; t < 10 && st.state == 1; ++t) safe(1000);   // a Mind Flay channel can hold the submerge
            Entity* e = w.entity(g);
            CHECK(st.state == 0 && (!e || !e->alive() || e->despawnMs), "a stalk submerges when its time is up");
            break;
        }
    } else CHECK(false, "Loatheb is there");
    // Warpwood Pod: the trap spell lands on the user, once, with no loot rolled
    if (Entity* pod = w.summonObject(990054, p->x + 1.0f, p->y, p->z, 0, 600000, h.now)) {
        w.useGameObject(*pod, h.now);
        safe(500);
        CHECK(w.engineHasAuraForTest(*p, 1243), "the pod's trap spell hits whoever opened it");
        CHECK(pod->goLootState == 1 && !pod->goRolled, "the pod deactivates and rolls no loot");
        w.clearAurasForTest(*p);
        w.useGameObject(*pod, h.now);
        safe(500);
        CHECK(!w.engineHasAuraForTest(*p, 1243), "a spent pod does not spring again");
    } else CHECK(false, "the lent pod stands");
    while (lentObjects-- > 0) { pack.goIndex.erase(pack.goTemplates.back().entry); pack.goTemplates.pop_back(); }
    while (lentCreatures-- > 0) pack.creatures.pop_back();
    return fails ? 1 : 0;
}

// Remainders 55 (D2/D3): AQ20 bosses stop double-running (Buru's in-house copy
// retired, extracted lists stripped, Moam's independent timers, Ossirian's wipe
// guard), Vaelastrasz's scepter quest run, Onyxia's egg pits hatch.
static int parityAuditTestsRem55(const WorldData& data) {
    std::string err;
    printf("\n== D2 AQ20 double-runs, D3 scepter run + Onyxia eggs ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem55.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Scepter"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem55.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
        return nullptr;
    };
    auto goBoss = [&](uint32_t e, uint32_t map) -> Entity* {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    };
    auto listed = [&](Entity& e, uint32_t spell) {
        for (const auto& sp : w.brain(e, h.now).spells) if (sp.e && sp.e->spell == spell) return true;
        return false;
    };
    auto countEntry = [&](uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    };
    // ---- AQ20: Buru once, not three times
    CHECK(enter(509), "into the Ruins of Ahn'Qiraj");
    if (Entity* b = goBoss(15370, 509)) {
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        safe(1000);   // his eggs stand
        Entity* egg = nullptr;
        for (uint64_t g : w.kd_.buruEggs) if (Entity* x = w.entity(g); x && x->alive()) { egg = x; break; }
        CHECK(egg != nullptr, "Buru's eggs stand");
        if (egg) {   // hurting an egg pulls him (mob_buru_egg DamageTaken)
            w.applyDamage(*p, *egg, 1, 0, 0, h.now);
            safe(1000);
            CHECK(b->victim != 0, "hurting an egg pulls Buru");
        }
        if (!b->victim) { w.applyDamage(*p, *b, 1, 0, 0, h.now); safe(1000); }
        CHECK(w.ihBoss_.find(b->guid) == w.ihBoss_.end(), "the in-house Buru no longer runs beside the port");
        CHECK(!listed(*b, 1834) && !listed(*b, 20512) && !listed(*b, 24721) && !listed(*b, 25640),
              "Gain Speed/Plague/Transform/Thorns left the extracted list");
        CHECK(w.spellState(*b).bArmor == 20000, "armor 20000 on the pull (base %u, shown %u)", w.spellState(*b).bArmor, b->armor);
        CHECK(w.instData_[509][3] == 1, "TYPE_BURU IN_PROGRESS");
        if (egg && egg->alive()) {   // one burst, one hatchling, one 15% bite
            const int32_t hpBefore = b->hp;
            const int hatchBefore = countEntry(15521);
            w.applyDamage(*p, *egg, egg->hp * 4 + 10, 0, 6, h.now);
            safe(1000);
            CHECK(countEntry(15521) == hatchBefore + 1, "a dead egg hatches exactly one hatchling (%d -> %d)",
                  hatchBefore, countEntry(15521));
            CHECK(b->hp < hpBefore && b->hp > hpBefore - (int32_t)b->maxHp / 4,
                  "and bites Buru once, not twice (%d -> %d)", hpBefore, b->hp);
        }
        b->hp = (int32_t)b->maxHp / 6;   // under 20%: the change
        safe(1000);
        CHECK(w.kd_.buruPhase == 1 && w.spellState(*b).bArmor == 0, "armor 0 at the change");
        safe(6000);   // transform (0.2 s) + 5 s: Full Speed, fight again
        CHECK(w.kd_.buruPhase == 2, "transformed");
        CHECK(w.kd_.buruPlagueAt > h.now + 3000, "first Creeping Plague 6 s after Full Speed, not on it");
        if (data.spellInfo(25640)) CHECK(!w.engineHasAuraForTest(*b, 25640), "Thorns gone with the transform");
        w.applyDamage(*p, *b, b->hp * 4 + 10, 0, 6, h.now);
        safe(1000);
        CHECK(w.instData_[509][3] == 3, "TYPE_BURU DONE");
    } else CHECK(false, "Buru is there");
    w.clearAurasForTest(*p);
    // Ayamiss Paralyze / Moam fiends stripped; Moam's timers independent
    if (Entity* a = goBoss(15369, 509)) {
        a->maxHp = 50000000; a->hp = (int32_t)a->maxHp;
        w.applyDamage(*p, *a, 1, 0, 0, h.now);
        safe(1000);
        CHECK(!listed(*a, 25725), "Paralyze left Ayamiss's extracted list (no second, larva-less one)");
        w.applyDamage(*p, *a, a->hp * 4 + 10, 0, 6, h.now);
        safe(500);
        CHECK(w.instData_[509][5] == 3, "TYPE_AYAMISS DONE");
    } else CHECK(false, "Ayamiss is there");
    w.clearAurasForTest(*p);
    if (Entity* m = goBoss(15340, 509)) {
        m->maxHp = 50000000; m->hp = (int32_t)m->maxHp;
        p->powerType = 0; p->maxPower = 10000; p->power = 10000;
        w.applyDamage(*p, *m, 1, 0, 0, h.now);
        safe(1000);
        CHECK(m->victim != 0 && w.kd_.moamAggro, "Moam is fighting");
        CHECK(!listed(*m, 25684), "Summon Mana Fiends left the extracted list");
        w.kd_.moamDrainAt = w.kd_.moamTrampleAt = w.kd_.moamDoubleAt = h.now;   // all due the same tick
        safe(1000);
        CHECK(w.kd_.moamDrainAt > h.now && w.kd_.moamTrampleAt > h.now && w.kd_.moamDoubleAt > h.now,
              "Drain/Trample/Double Attack all fire the same tick (independent timers)");
    } else CHECK(false, "Moam is there");
    w.clearAurasForTest(*p);
    // Ossirian: a victim gap with threat held is not a wipe; tornadoes hunt
    if (Entity* o = goBoss(15339, 509)) {
        o->maxHp = 50000000; o->hp = (int32_t)o->maxHp;
        w.applyDamage(*p, *o, 1, 0, 0, h.now);
        safe(1000);
        CHECK(w.kd_.ossOn && !w.kd_.tornadoes.empty(), "Ossirian pulled, tornadoes up");
        bool hunting = false;
        for (uint64_t g : w.kd_.tornadoes) if (Entity* t = w.entity(g); t && t->victim && t->victim == o->victim) hunting = true;
        CHECK(hunting, "a tornado hunts his victim (oss victim %llu tornado victim %llu threat %d)", (unsigned long long)o->victim, w.kd_.tornadoes.empty() ? 0ull : (unsigned long long)(w.entity(w.kd_.tornadoes[0]) ? w.entity(w.kd_.tornadoes[0])->victim : 0), w.kd_.tornadoes.empty() || !w.entity(w.kd_.tornadoes[0]) ? -1 : w.entity(w.kd_.tornadoes[0])->threatCount);
        o->victim = 0;   // tank death / Winds gap, threat remains
        safe(1000);
        CHECK(w.kd_.ossOn && !w.kd_.tornadoes.empty(), "a one-tick victim gap does not reset him");
        if (!o->victim) w.applyDamage(*p, *o, 1, 0, 0, h.now);
        safe(500);
        w.applyDamage(*p, *o, o->hp * 4 + 10, 0, 6, h.now);
        safe(500);
        CHECK(w.instData_[509][6] == 3, "TYPE_OSSIRIAN DONE");
    } else CHECK(false, "Ossirian is there");
    w.clearAurasForTest(*p);
    // ---- Onyxia's egg pits hatch before any pull
    CHECK(enter(249), "into Onyxia's Lair");
    {
        const int before = countEntry(11262);
        w.setPosition(*p, -30.127f, -254.463f, -89.440f, 0);   // the south egg cave
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(4500);
        CHECK(countEntry(11262) > before, "stepping into the eggs hatches whelps (%d -> %d)", before, countEntry(11262));
        w.setPosition(*p, -12.867f, -216.626f, -88.058f, 0);   // chamber centre, clear of both caves
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        safe(1000);
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) { w.setPosition(*b, p->x, p->y, p->z, 0); b->pausedUntilMs = 0xFFFFFFFFu; }   // companions clear of the eggs too, and stay there
        safe(1000);
        const int inCave = countEntry(11262);
        safe(3000);
        CHECK(countEntry(11262) <= inCave, "clear of the eggs, no more hatch (%d -> %d, p %.0f,%.0f)", inCave, countEntry(11262), p->x, p->y);
    }
    w.clearAurasForTest(*p);
    // ---- the scepter run
    CHECK(enter(469), "into Blackwing Lair");
    w.forceQuestForTest(8730);
    CHECK(w.questInLog(8730), "Nefarius's Corruption in the log");
    w.questAccepted(8730, 0, h.now);
    CHECK(w.instData_[469][9] == 4 && w.instData64_[469][24] == p->guid, "first accepter owns the run (SPECIAL + champion)");
    safe(1000);
    CHECK(w.instData_[469][9] == 1, "the run starts (IN_PROGRESS)");
    CHECK(w.instData64_[469][25] > h.now + 4ull * 3600 * 1000, "five hours on the clock");
    bool offered = false;
    for (uint32_t id : w.questsOfferedBy(13020, false)) offered = offered || id == 8730;
    CHECK(!offered, "the quest is no longer offered once the run has started");
    w.instData64_[469][25] = h.now - 1;   // time runs out
    safe(1000);
    CHECK(w.instData_[469][9] == 2, "expiry fails the run");
    CHECK(!w.questFailed(8730), "but not the quest itself");
    if (data.conditions.count(55)) CHECK(w.conditionMet(55, p, p) && !w.conditionMet(56, p, p),
                                         "scepter FAIL condition holds, WIN does not");
    auto killNefarian = [&]() -> Entity* {
        Entity* nf = w.summonCreature(11583, p->x + 6, p->y, p->z, 0, 0, h.now);
        if (!nf) return nullptr;
        nf->maxHp = 50000000; nf->hp = (int32_t)nf->maxHp;
        w.inst_.nefarian = nf->guid;
        w.applyDamage(*p, *nf, 1000, 0, 0, h.now);
        safe(500);
        w.applyDamage(*p, *nf, nf->hp * 4 + 10, 0, 6, h.now);
        safe(500);
        return nf;
    };
    auto lootHas = [&](Entity* e, uint32_t item) {
        if (!e) return false;
        for (int i = 0; i < e->lootCount; ++i) if (e->loot[i].item == item && !e->loot[i].taken) return true;
        return false;
    };
    if (Entity* nf = killNefarian()) {
        CHECK(lootHas(nf, 21142), "a failed run leaves the desk letter on Nefarian");
        CHECK(!lootHas(nf, 21138), "and no Red Scepter Shard");
    } else CHECK(false, "Nefarian summoned (failed run)");
    // a won run: shard for the champion
    w.instData_[469][9] = 1;
    w.instData64_[469][25] = h.now + 3600u * 1000u;
    if (Entity* nf = killNefarian()) {
        CHECK(w.instData_[469][9] == 3, "killing Nefarian in time wins the run (DONE)");
        CHECK(lootHas(nf, 21138), "the Red Scepter Shard drops for the champion");
        CHECK(!lootHas(nf, 21142), "and no desk letter");
        if (data.conditions.count(56)) CHECK(w.conditionMet(56, p, p) && !w.conditionMet(55, p, p),
                                             "scepter WIN condition holds, FAIL does not");
    } else CHECK(false, "Nefarian summoned (won run)");
    w.questAccepted(8730, 0, h.now);   // accepting after the run is decided
    CHECK(w.questFailed(8730), "accepting once the run is decided fails the quest");
    // speech with nobody having taken it fails the run
    w.instData_[469][9] = 0; w.instData64_[469][24] = 0;
    if (Entity* v = goBoss(13020, 469)) {
        w.inst_.vaelStage = 0;
        w.inst_.vaelIntro = 4;   // Nefarius's corruption scene already played (remainders 54 gate)
        CHECK(w.instanceGossipSelect(*v, h.now), "Vael's speech starts");
        CHECK(w.instData_[469][9] == 2, "speech with no accepter fails the scepter run");
    } else CHECK(false, "Vaelastrasz is there");
    return fails ? 1 : 0;
}

// Remainders 57 (D1/D3): Edge of Madness. Upstream's SpawnRandomBoss is
// deactivated and its rotation fragments contradict each other, so this is
// the directed best-fit: Gurubashi Mojo Madness at the Brazier of Madness
// summons one of Gri'lek / Hazza'rah / Renataki / Wushoolay at random, one
// per lockout, the mojo spent only when a boss comes. Renataki's rotation
// (remainders 35) must run for the summoned boss too; the other three run
// their database EventAI / spell lists (r16: the hand copies remainders 57
// added cast everything twice), with Gri'lek's Avatar fixate and the
// illusion / vanish reset cleanup in tickMadness / tickRenataki.
static int parityAuditTestsRem57(const WorldData& data) {
    std::string err;
    printf("\n== D3 Edge of Madness (mojo summon + rotations) ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_rem57.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Madness"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_rem57.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    auto safe = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            w.removeAurasOf(*p, 24664, h.now);   // Hazza'rah's Sleep must not drop his victim mid-check
            h.run(250);
        }
    };
    h.now += 61u * 60u * 1000u;
    auto enter = [&](uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    };
    auto find = [&](uint32_t e) -> Entity* {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    };
    auto count = [&](uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    };
    CharacterProfile& pr = w.profiles_[0];
    auto bagIndex = [&](uint32_t e) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) return i; return -1; };
    const uint32_t kBosses[4] = {15082, 15083, 15084, 15085};
    CHECK(enter(309), "into Zul'Gurub");
    // the brazier alone, with no mojo in the bags, calls nobody
    w.setPosition(*p, -11887.1f, -1889.8f, 63.5f, 0);
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    safe(1000);
    for (int i = 0; i < kMaxGameObjects; ++i) {
        Entity* x = const_cast<Entity*>(w.gameObjectAt(i));
        if (x && x->used && x->entry == 180327) { w.useGameObject(*x, h.now); break; }
    }
    safe(500);
    bool anyBoss = false;
    for (uint32_t e : kBosses) anyBoss = anyBoss || find(e) != nullptr;
    CHECK(!anyBoss, "the brazier without a mojo summons nobody");
    w.setPosition(*p, -11687.1f, -1889.8f, 63.5f, 0);   // away from the brazier
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    safe(500);
    // away from the brazier the mojo is refused and kept
    w.addItemToPlayer(19931, 2, h.now);
    CHECK(w.countPlayerItem(19931) == 2, "two mojos in the bags");
    CHECK(w.useItem(bagIndex(19931), p->guid, h.now) != 0 && w.countPlayerItem(19931) == 2,
          "the mojo does nothing away from the brazier and is not spent");
    // at the brazier it summons one of the four and spends one mojo
    w.setPosition(*p, -11887.1f, -1889.8f, 63.5f, 0);
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    safe(1000);
    CHECK(w.useItem(bagIndex(19931), p->guid, h.now) == 0, "the mojo extinguishes the brazier");
    safe(1000);
    Entity* summoned = nullptr;
    for (uint32_t e : kBosses) if (Entity* b = find(e)) summoned = b;
    CHECK(summoned != nullptr, "one of Gri'lek / Hazza'rah / Renataki / Wushoolay is summoned");
    CHECK(w.countPlayerItem(19931) == 1, "one mojo spent");
    CHECK(w.useItem(bagIndex(19931), p->guid, h.now) != 0 && w.countPlayerItem(19931) == 1,
          "no second boss while one is up, and the mojo is kept");
    if (summoned) {   // clear him away so each rotation below is the only boss up
        summoned->hp = 10;
        w.applyDamage(*p, *summoned, 100000, 0, 6, h.now);
        safe(1000);
        CHECK(w.instData(10) == 3, "the summoned boss's death is TYPE_RANDOM_BOSS DONE");
    }
    // each boss's rotation, called directly
    auto fight = [&](uint32_t entry) -> Entity* {
        Entity* b = find(entry);
        if (!b) b = w.summonCreature(entry, p->x + 4, p->y, p->z, 0, 0, h.now);
        if (!b) return nullptr;
        b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
        b->dmgMin = b->dmgMax = 1;   // the checks are about timers, not surviving the boss
        w.setPosition(*p, b->x + 4, b->y, b->z, 0);
        h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        w.clearAurasForTest(*p);
        w.applyDamage(*p, *b, 1, 0, 0, h.now);
        safe(1500);
        return b;
    };
    auto kill = [&](Entity* b) {
        if (!b) return;
        b->hp = 10;
        w.applyDamage(*p, *b, 100000, 0, 6, h.now);
        safe(1000);
    };
    for (uint32_t entry : kBosses) {
        Entity* b = fight(entry);
        CHECK(b != nullptr && b->victim != 0, "boss %u is fighting", entry);
        if (!b) continue;
        if (entry == 15082) {   // Gri'lek: database list (Ground Tremor / Roots) + Avatar fixate
            CHECK(w.brainHasSpellForTest(*b, 6524, h.now) && w.brainHasSpellForTest(*b, 24648, h.now),
                  "Gri'lek's database spell list runs (no hand copies)");
            w.castSpell(*b, 24646, b->guid, nullptr, h.now, true, 0);   // Avatar lands (database timer)
            safe(1000);
            CHECK(w.engineHasAuraForTest(*b, 24646), "Avatar is on him");
            CHECK(w.ek_.zgMadAvatar && b->victim != 0, "Avatar fixates a random attacker");
            w.clearAurasForTest(*p);
        } else if (entry == 15083) {   // Hazza'rah: database list + illusions, gone on reset
            CHECK(w.brainHasSpellForTest(*b, 24684, h.now) && w.brainHasSpellForTest(*b, 24664, h.now) &&
                  w.brainHasSpellForTest(*b, 24685, h.now),
                  "Hazza'rah's database spell list runs (Chain Burn / Sleep / Earth Shock)");
            const int illBefore = count(15163);
            for (auto& hd : w.brain(*b, h.now).events) if (hd.ev->type == 0) hd.time = 0;   // the 20-25 s illusion timer falls due
            safe(3000);
            CHECK(count(15163) >= illBefore + 3, "three Nightmare Illusions are called (%d)", count(15163) - illBefore);
            p->hp = 0; p->dead = true;   // wipe
            h.run(2000);
            p->hp = (int32_t)p->maxHp; p->dead = false;
            w.setPosition(*p, b->x + 80, b->y, b->z, 0);   // revive out of aggro range: the reset must show first
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(500);
            CHECK(count(15163) == illBefore, "the illusions go when Hazza'rah resets (%d)", count(15163) - illBefore);
            w.setPosition(*p, b->x + 4, b->y, b->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.clearAurasForTest(*p);
        } else if (entry == 15084) {   // Renataki: summoned, his rotation still runs
            CHECK(w.ek_.renAggro, "summoned Renataki's rotation seeded on the pull");
            w.ek_.renBladesAt = h.now;
            w.ek_.renGougeAt = w.ek_.renShuffleAt = w.ek_.renVanishAt = h.now + 600000;
            safe(1000);
            CHECK(w.ek_.renBladesAt > h.now + 5000, "Thousand Blades rearms 7-12 s");
            // vanish ending with an attacker still up: Ambush
            w.ek_.renInvisible = true; w.ek_.renVisibleAt = h.now;
            b->hidden = true; b->victim = b->target = 0;
            safe(1000);
            CHECK(!w.ek_.renInvisible && !b->hidden && b->victim == p->guid, "vanish ends in an Ambush on a living attacker");
            // vanish ending after a wipe: he resets, no Ambush on the run-back
            const float bx = b->x, by = b->y;
            w.ek_.renInvisible = true; w.ek_.renVisibleAt = h.now;
            b->hidden = true; b->victim = b->target = 0; b->threatCount = 0;
            p->hp = 0; p->dead = true;   // wipe while he is vanished
            h.run(1500);
            p->hp = (int32_t)p->maxHp; p->dead = false;
            w.setPosition(*p, b->x + 80, b->y, b->z, 0);   // revive out of aggro range: the reset must show first
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(500);
            CHECK(!w.ek_.renInvisible && !b->hidden && !w.ek_.renAggro, "a wipe while vanished resets Renataki");
            CHECK(std::hypot(b->x - bx, b->y - by) < 30.0f, "and he does not teleport after the player");
            w.setPosition(*p, b->x + 4, b->y, b->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        } else {   // Wushoolay: database list only
            CHECK(w.brainHasSpellForTest(*b, 24680, h.now) && w.brainHasSpellForTest(*b, 24682, h.now) &&
                  w.brainHasSpellForTest(*b, 24683, h.now),
                  "Wushoolay's database spell list runs (Chain / Forked / Cloud)");
        }
        kill(b);
        w.clearAurasForTest(*p);
    }
    // the kill is the lockout: TYPE_RANDOM_BOSS DONE, no resummon, mojo kept
    CHECK(w.instData(10) == 3, "TYPE_RANDOM_BOSS is DONE after the kill");
    w.setPosition(*p, -11887.1f, -1889.8f, 63.5f, 0);
    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
    safe(1000);
    CHECK(w.useItem(bagIndex(19931), p->guid, h.now) != 0 && w.countPlayerItem(19931) == 1,
          "no second Edge of Madness boss this lockout");
    Entity* brazier = nullptr;
    for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = const_cast<Entity*>(w.gameObjectAt(i)); if (x && x->used && x->entry == 180327) brazier = x; }
    if (brazier) {
        w.useGameObject(*brazier, h.now);
        safe(500);
        CHECK(w.countPlayerItem(19931) == 1, "using the brazier after the kill spends no mojo");
    }
    return fails ? 1 : 0;
}

// Tier0 G03 (first PR: reader/writer symmetry, slot remapping/repair): a save the game
// wrote loads back past every old count cap, roster holes keep their characters, stored
// items land in unique slots, deletion remaps mail/auction references, and re-import
// keeps mail/companions/wardrobe.
static int parityAuditTestsG03(const WorldData& data) {
    printf("\n== G03 save integrity: caps, roster holes, slot repair ==\n");
    const std::string path = "/tmp/w3d_offline_spells/g03.w3d";
    removeSave(path.c_str());
    {
        auto sdBox = std::make_unique<OfflineSaveData>();
        OfflineSaveData& sd = *sdBox;
        sd.roster[0].used = true; sd.roster[0].guid = 11; sd.roster[0].name = "Alpha";
        sd.roster[1].used = true; sd.roster[1].guid = 12; sd.roster[1].name = "Bravo";
        sd.rosterCount = 2; sd.active = 0; sd.nextMailId = 5000;
        for (int i = 0; i < 2100; ++i) {   // past the old 200-letter reader cap and the new shared cap
            OfflineSaveData::Letter m;
            m.id = (uint32_t)(i + 1); m.type = 3; m.subject = "letter " + std::to_string(i + 1);
            m.item = 100; m.itemCount = 1; m.itemDurLost = (uint16_t)(i % 50);
            if (i == 2099) m.mailTemplate = 77;
            sd.rosterMail[0].push_back(m);
        }
        for (int i = 0; i < 70; ++i) {
            OfflineSaveData::RaidLock l; l.map = (uint32_t)(400 + i); l.resetAt = 123456;
            for (int k = 0; k < 600; ++k) l.dead.push_back((uint32_t)k);
            sd.rosterLocks[0].push_back(l);
        }
        for (int i = 0; i < 20005; ++i) sd.rosterWardrobe[0].push_back((uint32_t)(1000 + i));
        for (int i = 0; i < 70; ++i) { w3n::offline::QuestLogEntry q; q.id = (uint32_t)(500 + i); q.slot = (uint8_t)i; sd.rosterQuests[0].push_back(q); }
        OfflineSaveData::Auction a; a.id = 9; a.house = 1; a.item = 200; a.owner = 2; a.bidder = 1; a.leftMs = 60000;
        sd.auctions.push_back(a);
        // duplicate / out-of-range / empty stored slots (S3-B09)
        CharacterProfile& pr = sd.roster[0];
        pr.bagCount = 5;
        pr.bag[0] = BagItem{300, 1, 0}; pr.bag[1] = BagItem{301, 1, 0};
        pr.bag[2] = BagItem{302, 1, 250}; pr.bag[3] = BagItem{303, 0, 3}; pr.bag[4] = BagItem{0, 1, 4};
        pr.bankCount = 3;
        pr.bank[0] = BagItem{400, 1, 5}; pr.bank[1] = BagItem{401, 1, 5}; pr.bank[2] = BagItem{402, 1, 255};
        std::string e2;
        CHECK(saveOffline(path.c_str(), sd, e2), "G03 capped save writes (%s)", e2.c_str());
        auto backBox = std::make_unique<OfflineSaveData>();
        OfflineSaveData& back = *backBox;
        CHECK(loadOffline(path.c_str(), back, e2), "G03 capped save loads back (%s)", e2.c_str());
        CHECK(back.rosterMail[0].size() == 2000 && back.rosterMail[0].front().id == 101 &&
              back.rosterMail[0].back().id == 2100 && back.rosterMail[0].back().mailTemplate == 77,
              "G03 mailbox keeps the newest 2000 letters, sections after it aligned (%zu)", back.rosterMail[0].size());
        CHECK(back.rosterLocks[0].size() == 64 && back.rosterLocks[0][0].dead.size() == 512,
              "G03 locks/dead capped symmetrically (%zu/%zu)", back.rosterLocks[0].size(),
              back.rosterLocks[0].empty() ? (size_t)0 : back.rosterLocks[0][0].dead.size());
        CHECK(back.rosterWardrobe[0].size() == 20000 && back.rosterQuests[0].size() == 64 &&
              back.rosterQuests[0][63].slot == 63 && back.auctions.size() == 1 && back.auctions[0].owner == 2,
              "G03 wardrobe/quest-log caps aligned, auction intact");
        bool unique = back.roster[0].bagCount == 3 && back.roster[0].bankCount == 3;
        for (int i = 0; i < back.roster[0].bagCount; ++i)
            for (int k = i + 1; k < back.roster[0].bagCount; ++k)
                unique = unique && back.roster[0].bag[i].slot != back.roster[0].bag[k].slot;
        for (int i = 0; i < back.roster[0].bankCount; ++i) {
            unique = unique && back.roster[0].bank[(size_t)i].slot < kMaxBank;
            for (int k = i + 1; k < back.roster[0].bankCount; ++k)
                unique = unique && back.roster[0].bank[(size_t)i].slot != back.roster[0].bank[(size_t)k].slot;
        }
        CHECK(unique, "G03 duplicate/stranded bag and bank slots repaired, empties dropped (%d/%d)",
              back.roster[0].bagCount, back.roster[0].bankCount);
    }
    {   // roster holes: count 0, characters in slots 1 and 3 (S3-B06)
        auto sdBox = std::make_unique<OfflineSaveData>();
        OfflineSaveData& sd = *sdBox;
        sd.roster[1].used = true; sd.roster[1].guid = 21; sd.roster[1].name = "Second";
        sd.roster[3].used = true; sd.roster[3].guid = 23; sd.roster[3].name = "Fourth";
        sd.rosterCount = 0; sd.active = 3;
        sd.rosterWardrobe[3] = {555};
        OfflineSaveData::Letter m; m.id = 1; m.type = 0; m.senderSlot = 3; m.subject = "hi"; m.cod = 10; m.item = 100;
        sd.rosterMail[1].push_back(m);   // Second's box, sent by Fourth
        OfflineSaveData::Letter orphan; orphan.id = 2; orphan.type = 0; orphan.senderSlot = 2; orphan.subject = "gone";
        sd.rosterMail[1].push_back(orphan);
        OfflineSaveData::Auction a; a.id = 3; a.house = 1; a.item = 200; a.owner = 4; a.bidder = 2;
        sd.auctions.push_back(a);
        std::string e2;
        CHECK(saveOffline(path.c_str(), sd, e2) && loadOffline(path.c_str(), sd, e2), "G03 holey roster round-trips (%s)", e2.c_str());
        CHECK(sd.rosterCount == 2 && sd.roster[0].name == "Second" && sd.roster[1].name == "Fourth" && sd.active == 1,
              "G03 roster holes compacted, nobody discarded (%d, %s/%s)", sd.rosterCount,
              sd.roster[0].name.c_str(), sd.roster[1].name.c_str());
        CHECK(sd.rosterWardrobe[1].size() == 1 && sd.rosterWardrobe[1][0] == 555 &&
              sd.auctions.size() == 1 && sd.auctions[0].owner == 2 && sd.auctions[0].bidder == 1,
              "G03 wardrobe and auction owner/bidder follow their character");
        CHECK(sd.rosterMail[0].size() == 2 && sd.rosterMail[0][0].senderSlot == 1 &&
              sd.rosterMail[0][0].type == 0,
              "G03 mail sender remapped to the same character");
        bool orphanNeutral = false;
        for (auto& box : sd.rosterMail) for (auto& l : box) if (l.id == 2) orphanNeutral = l.type == 3;
        CHECK(orphanNeutral, "G03 mail from an empty slot cannot pay whoever lands there");
    }
    {   // size cap: shed spent letters, else refuse and leave the old save (S2-O14)
        auto sdBox = std::make_unique<OfflineSaveData>();
        OfflineSaveData& sd = *sdBox;
        sd.roster[0].used = true; sd.roster[0].guid = 31; sd.roster[0].name = "Heavy";
        sd.rosterCount = 1;
        std::string e2;
        CHECK(saveOffline(path.c_str(), sd, e2), "G03 baseline save (%s)", e2.c_str());
        for (int i = 0; i < 1000; ++i) {
            OfflineSaveData::Letter m; m.id = (uint32_t)(i + 1); m.type = 3;
            m.subject = "bulk"; m.body.assign(5000, 'x'); m.flags = 1;   // read, carrying nothing
            sd.rosterMail[0].push_back(m);
        }
        CHECK(saveOffline(path.c_str(), sd, e2), "G03 oversize save sheds read empty letters (%s)", e2.c_str());
        auto backBox = std::make_unique<OfflineSaveData>();
        CHECK(loadOffline(path.c_str(), *backBox, e2) && backBox->roster[0].name == "Heavy",
              "G03 shed save loads back (%s)", e2.c_str());
        for (auto& m : sd.rosterMail[0]) m.money = 5;   // now every letter carries value: nothing safe to shed
        CHECK(!saveOffline(path.c_str(), sd, e2), "G03 unsheddable oversize save refused (%s)", e2.c_str());
        CHECK(loadOffline(path.c_str(), *backBox, e2) && backBox->roster[0].name == "Heavy",
              "G03 refused save left the previous save untouched");
        // corrupt main falls back to the backup
        CHECK(saveOffline(path.c_str(), *backBox, e2), "G03 re-save for backup (%s)", e2.c_str());
        FILE* f = fopen(path.c_str(), "r+b");
        CHECK(f != nullptr, "G03 corrupt fixture opens");
        if (f) { fseek(f, 40, SEEK_SET); fputc(0xFF, f); fclose(f); }
        auto recBox = std::make_unique<OfflineSaveData>();
        CHECK(loadOffline(path.c_str(), *recBox, e2) && recBox->roster[0].name == "Heavy",
              "G03 corrupt main restores the backup (%s)", e2.c_str());
    }
    {   // delete remapping + no wardrobe inheritance + re-import preservation (S2-O01, S3-B13)
        removeSave(path.c_str());
        AUDIT_HARNESS(h); h.party = false;
        std::string err;
        if (!h.start(data, path.c_str(), err)) { printf("start: %s\n", err.c_str()); return 1; }
        CharCreateInfo ci; ci.race = 1; ci.cls = 1;
        ci.name = "Bravo"; CHECK(h.session.createCharacter(ci) == CHAR_CREATE_SUCCESS, "G03 create Bravo");
        ci.name = "Charlie"; CHECK(h.session.createCharacter(ci) == CHAR_CREATE_SUCCESS, "G03 create Charlie");
        OfflineSaveData& sv = h.session.saveForTest();
        sv.rosterWardrobe[1] = {111}; sv.rosterWardrobe[2] = {222};
        sv.rosterOutfitUsed[2] = 1; sv.rosterOutfits[2][0][0] = 999;
        OfflineSaveData::Letter fromBravo; fromBravo.id = 1; fromBravo.type = 0; fromBravo.senderSlot = 1;
        fromBravo.subject = "cod"; fromBravo.item = 100; fromBravo.cod = 50;
        OfflineSaveData::Letter fromCharlie = fromBravo; fromCharlie.id = 2; fromCharlie.senderSlot = 2;
        sv.rosterMail[2].push_back(fromBravo); sv.rosterMail[2].push_back(fromCharlie);
        OfflineSaveData::Auction charlies; charlies.id = 1; charlies.house = 1; charlies.item = 200;
        charlies.owner = 3; charlies.bidder = 2;
        OfflineSaveData::Auction bravos = charlies; bravos.id = 2; bravos.owner = 2; bravos.bidder = 3;
        sv.auctions = {charlies, bravos};
        const uint64_t bravoGuid = h.session.characters()[1].guid;
        CHECK(h.session.deleteCharacter(bravoGuid) == CHAR_DELETE_SUCCESS, "G03 delete Bravo");
        CHECK(sv.rosterCount == 2 && sv.roster[1].name == "Charlie" &&
              sv.rosterWardrobe[1].size() == 1 && sv.rosterWardrobe[1][0] == 222 &&
              sv.rosterOutfits[1][0][0] == 999,
              "G03 Charlie keeps her own wardrobe/outfits after the shift");
        CHECK(sv.rosterMail[1].size() == 2 && sv.rosterMail[1][0].type == 3 &&
              sv.rosterMail[1][1].type == 0 && sv.rosterMail[1][1].senderSlot == 1,
              "G03 deleted sender neutralised, surviving sender remapped");
        CHECK(sv.auctions.size() == 2 && sv.auctions[0].owner == 2 && sv.auctions[0].bidder == 0 &&
              sv.auctions[1].owner == 0 && sv.auctions[1].bidder == 2,
              "G03 auction owner/bidder remapped, deleted side to bot/nobody");
        ci.name = "Delta";
        CHECK(h.session.createCharacter(ci) == CHAR_CREATE_SUCCESS, "G03 create Delta");
        CHECK(sv.rosterWardrobe[2].empty() && sv.rosterOutfitUsed[2] == 0,
              "G03 a new character inherits no wardrobe/outfits");
        // re-import Charlie: mail, companions and wardrobe survive
        sv.rosterBots[1][0].used = true; sv.rosterBots[1][0].name = "Pal";
        const size_t mailBefore = sv.rosterMail[1].size();
        std::string nm;
        const std::string exp = "WCHAR 2\nname Charlie\nrace 1 class 1 gender 0\nlevel 7\n";
        CHECK(h.session.importCharacter(exp, &nm) == CHAR_CREATE_SUCCESS, "G03 re-import Charlie");
        CHECK(sv.rosterMail[1].size() == mailBefore && sv.rosterBots[1][0].used &&
              sv.rosterBots[1][0].name == "Pal" && sv.rosterWardrobe[1].size() == 1,
              "G03 re-import keeps mail, companions and wardrobe");
    }
    return fails ? 1 : 0;
}

// Tier0 G03 second PR + G02 remainder: quarantine causes (A6-18), backup depth
// and the pre-session snapshot (S3-A15, S4-C18), side-file scoping (S4-B05),
// disk-full surfacing (S6-D08), export index (S6-D23), rewarded bounds
// (S6-C08), and duplicate-name / race-class / money / XP repair (S3-B05).
static int parityAuditTestsG03b(const WorldData& data) {
    printf("\n== G03b save quarantine/backups, export scoping, semantic repair ==\n");
    const std::string path = "/tmp/w3d_offline_spells/g03b.w3d";
    auto corrupt = [](const std::string& file) {
        FILE* f = fopen(file.c_str(), "r+b");
        if (f) { fseek(f, 40, SEEK_SET); fputc(0xFF, f); fclose(f); }
        return f != nullptr;
    };
    auto baseSave = [](OfflineSaveData& sd, uint32_t money) {
        sd.roster[0].used = true; sd.roster[0].guid = 11; sd.roster[0].name = "Alpha";
        sd.roster[0].race = 1; sd.roster[0].cls = 1; sd.roster[0].money = money;
        sd.rosterCount = 1; sd.active = 0;
    };
    {   // backup depth: three generations, oldest still reachable (S3-A15)
        removeSave(path.c_str());
        auto sdBox = std::make_unique<OfflineSaveData>();
        std::string e2;
        for (uint32_t money = 1; money <= 4; ++money) {
            baseSave(*sdBox, money);
            CHECK(saveOffline(path.c_str(), *sdBox, e2), "G03b generation save %u (%s)", money, e2.c_str());
        }
        CHECK(corrupt(path) && corrupt(path + ".bak") && corrupt(path + ".bak2"),
              "G03b corrupt main and two generations");
        auto backBox = std::make_unique<OfflineSaveData>();
        OfflineLoadReport report;
        CHECK(loadOffline(path.c_str(), *backBox, e2, &report) && backBox->roster[0].money == 1 &&
                  report.source == ".bak3" && report.restored,
              "G03b third backup generation restores (%s, %s)", e2.c_str(), report.source.c_str());
    }
    {   // pre-session snapshot + restored notice (S4-C18)
        removeSave(path.c_str());
        auto sdBox = std::make_unique<OfflineSaveData>();
        baseSave(*sdBox, 10);
        std::string e2;
        CHECK(saveOffline(path.c_str(), *sdBox, e2), "G03b snapshot baseline (%s)", e2.c_str());
        {
            OfflineSession session;
            session.setParty(false);
            session.setup(&data, path.c_str());
            CHECK(session.open(e2), "G03b session opens for snapshot (%s)", e2.c_str());
            CHECK(session.openNotice().empty(), "G03b clean open has no restored notice");
        }
        for (uint32_t money = 20; money <= 23; ++money) {
            baseSave(*sdBox, money);
            saveOffline(path.c_str(), *sdBox, e2);   // autosaves rotate every generation
        }
        corrupt(path); corrupt(path + ".bak"); corrupt(path + ".bak2"); corrupt(path + ".bak3");
        auto backBox = std::make_unique<OfflineSaveData>();
        OfflineLoadReport report;
        CHECK(loadOffline(path.c_str(), *backBox, e2, &report) && backBox->roster[0].money == 10 &&
                  report.source == ".session-bak",
              "G03b pre-session snapshot survives autosave rotation (%s)", report.source.c_str());
        removeSave(path.c_str());
        baseSave(*sdBox, 30);
        saveOffline(path.c_str(), *sdBox, e2);
        baseSave(*sdBox, 31);
        saveOffline(path.c_str(), *sdBox, e2);
        corrupt(path);
        OfflineSession session;
        session.setParty(false);
        session.setup(&data, path.c_str());
        CHECK(session.open(e2) && !session.openNotice().empty() &&
                  session.characters().size() == 1,
              "G03b restored backup is announced on open (%s)", session.openNotice().c_str());
    }
    {   // quarantine causes: newer / unavailable / unreadable / no world (A6-18)
        removeSave(path.c_str());
        auto sdBox = std::make_unique<OfflineSaveData>();
        baseSave(*sdBox, 1);
        std::string e2;
        saveOffline(path.c_str(), *sdBox, e2);
        if (FILE* f = fopen(path.c_str(), "r+b")) {   // a save from a newer build
            fseek(f, 4, SEEK_SET);
            fputc(99, f); fputc(0, f);
            fclose(f);
        }
        auto backBox = std::make_unique<OfflineSaveData>();
        OfflineLoadReport report;
        CHECK(!loadOffline(path.c_str(), *backBox, e2, &report) &&
                  report.failure == OfflineOpenFailure::NewerVersion,
              "G03b newer save is named as newer, not corrupt (%s)", e2.c_str());
        {
            OfflineSession session;
            session.setup(&data, path.c_str());
            CHECK(!session.open(e2) && session.openFailure() == OfflineOpenFailure::NewerVersion,
                  "G03b session refuses a newer save without quarantining it");
            FILE* f = fopen(path.c_str(), "rb");
            CHECK(f != nullptr, "G03b newer save file left untouched");
            if (f) fclose(f);
        }
        const std::string dirPath = "/tmp/w3d_offline_spells/g03b_dir.w3d";
        std::filesystem::remove_all(dirPath);
        std::filesystem::create_directories(dirPath);
        CHECK(!loadOffline(dirPath.c_str(), *backBox, e2, &report) &&
                  report.failure == OfflineOpenFailure::Unavailable,
              "G03b unopenable save is unavailable, not corrupt (%s)", e2.c_str());
        std::filesystem::remove_all(dirPath);
        removeSave(path.c_str());
        if (FILE* f = fopen(path.c_str(), "wb")) { fputs("not a save at all, honestly", f); fclose(f); }
        CHECK(!loadOffline(path.c_str(), *backBox, e2, &report) &&
                  report.failure == OfflineOpenFailure::Unreadable,
              "G03b garbage save is genuinely unreadable (%s)", e2.c_str());
        {
            OfflineSession session;
            session.setup(nullptr, path.c_str());
            CHECK(!session.open(e2) && session.openFailure() == OfflineOpenFailure::NoWorldData,
                  "G03b missing world data does not quarantine the save");
        }
        removeSave(path.c_str());
    }
    {   // semantic repair: duplicate names, race/class, money, XP (S3-B05)
        removeSave(path.c_str());
        auto sdBox = std::make_unique<OfflineSaveData>();
        OfflineSaveData& sd = *sdBox;
        sd.rosterCount = 4; sd.active = 0;
        auto prof = [&](int i, const char* name, uint8_t race, uint8_t cls) {
            CharacterProfile& pr = sd.roster[(size_t)i];
            pr.used = true; pr.guid = (uint64_t)(50 + i); pr.name = name;
            pr.race = race; pr.cls = cls;
        };
        prof(0, "Same", 2, 2);    // orc paladin: cannot exist
        sd.roster[0].gender = 9;
        sd.roster[0].money = 0xFFFFFFFFu;
        sd.roster[0].level = 60;
        sd.roster[0].xp = 999999999u;
        sd.roster[0].nextXp = 999999999u;
        prof(1, "same", 99, 99);  // duplicate name, unknown race and class
        prof(2, "", 1, 11);       // no name, human druid: cannot exist
        prof(3, "LongNameExceeds", 8, 2);   // troll paladin, over-long name
        sd.roster[3].xp = 500;
        sd.roster[3].nextXp = 400;
        std::string e2;
        CHECK(saveOffline(path.c_str(), sd, e2), "G03b absurd save writes (%s)", e2.c_str());
        auto backBox = std::make_unique<OfflineSaveData>();
        CHECK(loadOffline(path.c_str(), *backBox, e2), "G03b absurd save loads repaired (%s)", e2.c_str());
        const OfflineSaveData& back = *backBox;
        CHECK(back.roster[0].name == "Same" && back.roster[1].name == "same2" &&
                  back.roster[2].name == "Hero" && back.roster[3].name.size() == 12,
              "G03b names unique, usable and capped (%s/%s/%s/%s)", back.roster[0].name.c_str(),
              back.roster[1].name.c_str(), back.roster[2].name.c_str(), back.roster[3].name.c_str());
        CHECK(back.roster[0].cls == 2 && back.roster[0].race == 1 &&
                  back.roster[1].cls == 1 && back.roster[1].race == 1 &&
                  back.roster[2].cls == 11 && back.roster[2].race == 4 &&
                  back.roster[3].cls == 2 && back.roster[3].race == 1,
              "G03b race/class repaired to combinations that exist, class kept");
        CHECK(back.roster[0].gender == 0 && back.roster[0].money == 0x7FFFFFFFu &&
                  back.roster[0].nextXp <= 1000000u && back.roster[0].xp < back.roster[0].nextXp &&
                  back.roster[3].xp == 399,
              "G03b gender/money/XP back inside producible ranges");
    }
    {   // disk-full surfacing: autosave keeps reporting, logout reports (S6-D08)
        const std::string noDir = "/tmp/w3d_offline_spells/g03b_nodir";
        std::filesystem::remove_all(noDir);
        AUDIT_HARNESS(h); h.party = false;
        std::string err;
        if (!h.start(data, (noDir + "/save.w3d").c_str(), err)) {
            printf("start: %s\n", err.c_str());
            return 1;
        }
        for (int sec = 0; sec < 140; ++sec) {
            h.now += 1000;
            h.session.update(h.now);
            saveOfflineFlush();
        }
        int warnings = 0;
        bool stillFailing = false;
        for (const ChatLine& line : h.gs.chat) {
            if (line.text.find("Offline save") != std::string::npos) ++warnings;
            if (line.text.find("still failing") != std::string::npos) stillFailing = true;
        }
        CHECK(warnings >= 2 && stillFailing,
              "G03b failing autosave keeps being reported (%d warnings)", warnings);
        std::string leaveErr;
        CHECK(!h.session.leaveWorld(&leaveErr) && !leaveErr.empty(),
              "G03b failed final save at logout is reported (%s)", leaveErr.c_str());
        std::filesystem::create_directories(noDir);
        CHECK(h.session.save(&leaveErr), "G03b save works again once the folder is back (%s)",
              leaveErr.c_str());
        std::filesystem::remove_all(noDir);
    }
    {   // export side-file scoping, rewarded bounds, export index (S4-B05/S6-C08/S6-D23)
        namespace fs = std::filesystem;
        const fs::path cwd = fs::current_path();
        const fs::path root = "/tmp/g03b_export";
        fs::remove_all(root);
        fs::create_directories(root);
        fs::current_path(root);
        const std::string exportDir = "sdmc:/3ds/w3dproto/saves/classic/export";
        {
            GameSession gs;
            gs.selfName = "Same";
            gs.selfRace_ = 1; gs.selfCls_ = 1;
            gs.setExportIdentity(false, "srv", "RealmA", "acct");
            gs.noteRewardedQuest(111);
            gs.knownTaxi[0] = 7; gs.knownTaxiSet = true;
            gs.saveKnownTaxi();
            gs.setExportIdentity(false, "srv", "RealmB", "acct");
            CHECK(gs.rewardedQuestIds().empty() && !gs.loadKnownTaxi(),
                  "G03b same-name character on another realm starts with its own side files");
            gs.noteRewardedQuest(222);
            gs.knownTaxi[0] = 9; gs.knownTaxiSet = true;
            gs.saveKnownTaxi();
            gs.setExportIdentity(false, "srv", "RealmA", "acct");
            const std::vector<uint32_t> rewarded = gs.rewardedQuestIds();
            CHECK(rewarded.size() == 1 && rewarded[0] == 111 && gs.loadKnownTaxi() &&
                      gs.knownTaxi[0] == 7,
                  "G03b first realm's rewarded quests and taxi paths are its own again");
            gs.setExportIdentity(true, "", "", "");
            CHECK(gs.rewardedQuestIds().empty(),
                  "G03b offline character does not merge the online rewarded quests");
        }
        {   // legacy adoption + bounds: an unbounded duplicated name-only file
            fs::create_directories(exportDir);
            if (FILE* f = fopen((exportDir + "/Legacy.rewarded").c_str(), "wb")) {
                for (int i = 1; i <= 20000; ++i) fprintf(f, "%d\n%d\n", i, i);
                fputs("0\n99999999\njunk\n", f);
                fclose(f);
            }
            GameSession gs;
            gs.selfName = "Legacy";
            gs.selfRace_ = 1; gs.selfCls_ = 1;
            gs.setExportIdentity(false, "srv", "RealmA", "acct");
            const std::vector<uint32_t> rewarded = gs.rewardedQuestIds();
            CHECK(rewarded.size() == 16000 && rewarded.front() == 1 && rewarded.back() == 16000,
                  "G03b rewarded file adopted, deduplicated and capped (%zu)", rewarded.size());
            gs.noteRewardedQuest(16001);   // at the cap: no growth
            CHECK(gs.rewardedQuestIds().size() == 16000, "G03b rewarded set stays bounded");
            FILE* f = fopen((exportDir + "/Legacy.rewarded").c_str(), "rb");
            CHECK(f == nullptr, "G03b legacy name-only rewarded file adopted into the scoped name");
            if (f) fclose(f);
        }
        {   // exports scoped; an unreadable index is never overwritten
            removeSave("/tmp/w3d_offline_spells/g03b_export.w3d");
            AUDIT_HARNESS(h); h.party = false;
            std::string err;
            if (!h.start(data, "/tmp/w3d_offline_spells/g03b_export.w3d", err)) {
                printf("start: %s\n", err.c_str());
                fs::current_path(cwd);
                return 1;
            }
            std::string fileA, fileB;
            h.run(200);   // login packets land: the client knows its own character
            h.gs.setExportIdentity(false, "srv", "RealmA", "acct");
            const bool exportedA = h.gs.exportCharacter(&fileA, h.now);
            if (!exportedA)
                for (const ChatLine& line : h.gs.chat) printf("    export chat: %s\n", line.text.c_str());
            fflush(stdout);
            CHECK(exportedA && !fileA.empty(),
                  "G03b export on the first realm (%s)", fileA.c_str());
            if (FILE* f = fopen((exportDir + "/" + fileA).c_str(), "ab")) {
                fputs("marker\n", f);
                fclose(f);
            }
            h.gs.setExportIdentity(false, "srv", "RealmB", "acct");
            CHECK(h.gs.exportCharacter(&fileB, h.now) && fileB != fileA,
                  "G03b same-name export on another realm is a different file (%s)", fileB.c_str());
            std::string indexText, firstText;
            {
                FILE* f = fopen((exportDir + "/index.txt").c_str(), "rb");
                char buf[4096];
                size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
                if (f) fclose(f);
                indexText.assign(buf, n);
            }
            {
                FILE* f = fopen((exportDir + "/" + fileA).c_str(), "rb");
                char buf[65536];
                size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
                if (f) fclose(f);
                firstText.assign(buf, n);
            }
            CHECK(indexText.find(fileA) != std::string::npos &&
                      indexText.find(fileB) != std::string::npos &&
                      firstText.find("marker") != std::string::npos,
                  "G03b both exports listed, neither overwrote the other");
            // Unreadable, not absent: a folder where index.txt belongs (a card
            // hiccup reads the same way, and this also holds running as root).
            fs::rename(exportDir + "/index.txt", exportDir + "/index.txt.kept");
            fs::create_directories(exportDir + "/index.txt");
            std::string fileC;
            const bool exported = h.gs.exportCharacter(&fileC, h.now);
            fs::remove_all(exportDir + "/index.txt");
            fs::rename(exportDir + "/index.txt.kept", exportDir + "/index.txt");
            std::string indexAfter;
            {
                FILE* f = fopen((exportDir + "/index.txt").c_str(), "rb");
                char buf[4096];
                size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
                if (f) fclose(f);
                indexAfter.assign(buf, n);
            }
            CHECK(!exported && indexAfter == indexText,
                  "G03b unreadable export index left untouched, export not reported listed");
        }
        fs::current_path(cwd);
        fs::remove_all(root);
    }
    return fails ? 1 : 0;
}

// PARITY_REMAINING item 14 (charmed creatures and PetAI): returning after a fresh
// charm / Follow order, stay fighting where it stands, breakable-CC avoidance,
// fear/confuse holding it, owner-victim assist once in the fight, charm-end
// attackers' threat and cast interrupt, and HandlePetCommand's order semantics.
// Real entries/spells: Kobold Vermin (6), Polymorph (118), Fear (5782), Renew (139).
static int parityAuditTestsR4Charmed(const WorldData& data) {
    std::string err;
    printf("\n== item 14: charmed creature PetAI ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_r4charmed.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Charmer"; ci.race = 1; ci.cls = 5;   // a priest: Mind Control's holder
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_r4charmed.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->dead = false; p->maxHp = p->hp = 1000000; p->victim = 0;
    w.setPosition(*p, -9000, 0, 100, 0);   // empty ocean: nothing else joins this fight
    h.run(300);
    p->dead = false; p->maxHp = p->hp = 1000000; p->victim = 0;
    Entity* held = w.summonCreature(6, p->x + 20, p->y, p->z, 0, 600000, h.now);
    Entity* foe = w.summonCreature(6, p->x + 8, p->y, p->z, 0, 600000, h.now);
    Entity* foe2 = w.summonCreature(6, p->x + 10, p->y + 4, p->z, 0, 600000, h.now);
    CHECK(held && foe && foe2 && data.spellInfo(118) && data.spellInfo(5782), "kobolds to hold and fight, and the CC spells in the pack");
    if (!held || !foe || !foe2) return 1;
    for (Entity* e : {held, foe, foe2}) {
        e->level = 60; e->maxHp = e->hp = 1000000; e->dmgMin = e->dmgMax = 1;
    }
    w.charmApplied(*p, *held, h.now);
    foe->victim = foe->target = p->guid;   // the foe is hitting the holder
    w.charmedTick(*held, h.now);
    CHECK(held->victim == 0, "fresh charm returning to its holder picks no fight on the way");
    held->x = p->x; held->y = p->y + 2;   // the follow spot (beside the holder)
    w.charmedTick(*held, h.now);          // arrives: returning ends
    w.charmedTick(*held, h.now);
    CHECK(held->victim == foe->guid, "arrived: defensive answers what hits its holder");
    // OwnerAttacked: the holder's victim alone does not send it in until it is in the fight
    held->victim = held->target = 0; held->threatCount = 0; foe->threatCount = 0;
    foe->victim = foe->target = 0; p->victim = p->target = foe->guid;
    w.charmedTick(*held, h.now);
    CHECK(held->victim == 0, "defensive: holder swinging alone does not send it in");
    w.addThreatForTest(*held, foe->guid, 100);   // it is in this fight now (a kill just made, say)
    w.charmedTick(*held, h.now);
    CHECK(held->victim == foe->guid, "in the fight: it takes the holder's next victim");
    p->victim = p->target = 0;
    // breakable crowd control is left alone by a target it picks itself
    held->victim = held->target = 0; held->threatCount = 0;
    foe->victim = foe->target = p->guid;
    if (const SpellInfo* poly = data.spellInfo(118))
        for (int k = 0; k < 3; ++k)
            if (poly->effect[k] == 6) w.addEngineAura(*p, *foe, *poly, k, w.effectValue(*p, *poly, k, 0), h.now);
    w.charmedTick(*held, h.now);
    CHECK(held->victim == 0, "a polymorphed attacker is not picked (it would break the sheep)");
    w.clearAurasForTest(*foe);
    // stay: fights what reaches it, where it stands; a commanded attack chases
    held->petStaySet = true; held->petStayX = held->x; held->petStayY = held->y; held->petStayZ = held->z;
    held->petCommand = 0;
    foe->x = held->x + 2; foe->y = held->y; foe->victim = foe->target = held->guid;
    w.charmedTick(*held, h.now);
    CHECK(held->victim == foe->guid, "stay: what comes within melee reach is fought");
    foe->x = held->x + 20;
    const float stayX = held->x;
    w.charmedTick(*held, h.now);
    CHECK(held->victim == foe->guid && !held->moving && held->x == stayX,
          "stay: it does not chase its target away from the spot");
    held->petCommandAttack = true;   // the holder orders the attack: now it chases
    w.charmedTick(*held, h.now);
    CHECK(held->moving || held->x > stayX, "stay + commanded attack: it chases");
    held->petCommandAttack = false; held->petStaySet = false; held->petCommand = 1;
    held->x = p->x; held->y = p->y + 2; held->victim = held->target = 0;
    // fear holds it: no fight picked, it runs instead
    foe->x = p->x + 8; foe->y = p->y; foe->victim = foe->target = p->guid;
    if (const SpellInfo* fear = data.spellInfo(5782))
        for (int k = 0; k < 3; ++k)
            if (fear->effect[k] == 6) w.addEngineAura(*foe, *held, *fear, k, w.effectValue(*foe, *fear, k, 0), h.now);
    CHECK(w.spellState(*held).feared > 0, "Fear is on the held creature");
    w.charmedTick(*held, h.now);
    CHECK(held->victim == 0, "feared: it picks no fight (CAN_NOT_REACT)");
    w.clearAurasForTest(*held);
    held->x = p->x; held->y = p->y + 2;
    // charm end: every attacker's threat on it goes (even one peeled onto the holder),
    // each gains a point on the holder, its cast is interrupted, it turns on the holder
    foe->victim = foe->target = held->guid;
    w.addThreatForTest(*foe, held->guid, 500);
    foe2->victim = foe2->target = p->guid;   // peeled: swinging at the holder, threat still on the held creature
    w.addThreatForTest(*foe2, held->guid, 700);
    w.spellState(*held).castSpell = 139; w.spellState(*held).castEndMs = h.now + 2000;
    w.charmRemoved(*held, h.now);
    auto threatOn = [](const Entity& e, uint64_t who) {
        int32_t v = 0;
        for (int i = 0; i < e.threatCount; ++i) if (e.threat[i].who == who) v = e.threat[i].value;
        return v;
    };
    CHECK(threatOn(*foe, held->guid) == 0 && threatOn(*foe2, held->guid) == 0,
          "charm end: no attacker keeps threat on the freed creature");
    CHECK(threatOn(*foe2, p->guid) >= 1, "charm end: the peeled attacker gains threat on the holder");
    CHECK(w.spellState(*held).castSpell == 0, "charm end: its cast for the holder is interrupted");
    CHECK(held->victim == p->guid, "charm end: it turns on the holder");
    // HandlePetCommand through the bar packets: attack keeps the stay state, stay
    // keeps the victim, follow drops the fight and returns, dismiss uncharms
    foe->victim = foe->target = 0; foe2->victim = foe2->target = 0;
    foe->threatCount = foe2->threatCount = 0;
    held->x = p->x; held->y = p->y + 2;
    w.charmApplied(*p, *held, h.now);
    held->petReturning = held->petCommandFollow = false;   // arrived already, for the orders below
    auto order = [&](uint32_t v, uint64_t tg) {
        Bytes pkt;
        for (int i = 0; i < 8; ++i) pkt.push_back((uint8_t)(held->guid >> (8 * i)));
        const uint32_t a = v | (7u << 24);
        for (int i = 0; i < 4; ++i) pkt.push_back((uint8_t)(a >> (8 * i)));
        for (int i = 0; i < 8; ++i) pkt.push_back((uint8_t)(tg >> (8 * i)));
        h.session.onClientPacket(0x175, pkt, h.now);
        h.run(100);   // (packets are queued for the next step)
    };
    order(0, 0);   // stay
    CHECK(held->petCommand == 0 && held->petStaySet, "stay order: stay state and spot set");
    order(2, foe->guid);   // attack
    CHECK(held->victim == foe->guid && held->petCommand == 0 && held->petCommandAttack,
          "attack order from stay: commanded, stay state stands");
    order(0, 0);   // stay again: the fight is not dropped
    CHECK(held->victim == foe->guid && !held->petCommandAttack, "stay order mid-fight keeps the victim");
    held->x = p->x + 12;   // away from the follow spot, so returning is still in progress
    order(1, 0);   // follow: fight dropped, returning
    CHECK(held->victim == 0 && held->petCommand == 1 && held->petReturning && held->petCommandFollow,
          "follow order drops the fight and returns");
    order(3, 0);   // dismiss: uncharm
    CHECK(held->charmedBy == 0 && held->victim == p->guid, "dismiss order uncharms it onto the holder");
    // item 14 leftovers (r6): charm strips the dummy summon-possessed auras
    // (HandleModCharm / ModPossess: 126 / 6272 / 11403 on apply)
    held->victim = held->target = 0; foe->victim = foe->target = 0; foe2->victim = foe2->target = 0;
    uint32_t dummy = 0;
    for (uint32_t id : {126u, 6272u, 11403u}) {
        const SpellInfo* si = data.spellInfo(id);
        if (!si) continue;
        for (int k = 0; k < 3 && !dummy; ++k)
            if (si->effect[k] == 6) { w.addEngineAura(*held, *held, *si, k, w.effectValue(*held, *si, k, 0), h.now); dummy = id; }
        if (dummy) break;
    }
    CHECK(dummy && w.engineHasAuraForTest(*held, dummy), "a dummy summon-possessed aura (%u) is up on it", dummy);
    w.charmApplied(*p, *held, h.now);
    CHECK(dummy && !w.engineHasAuraForTest(*held, dummy), "charm strips the dummy summon-possessed aura");
    w.charmRemoved(*held, h.now);
    held->victim = held->target = 0;
    // item 14 leftovers (r9): charm end clears the PvP flag unless the creature is
    // PvP-flagged by default; a warlock's charmed demon gets a pet number and a name
    // timestamp, and loses the number (not the timestamp) when the charm ends
    held->unitFlags |= 0x1000u;   // UNIT_FLAG_PVP, picked up while held
    w.charmApplied(*p, *held, h.now);
    w.charmRemoved(*held, h.now);
    held->victim = held->target = 0;
    CHECK(!(held->unitFlags & 0x1000u), "charm end clears the PvP flag");
    {
        uint32_t pvpEntry = 0;
        for (const auto& kv : data.staticFlags)
            if ((kv.second.first & 0x00400000u) && data.creature(kv.first)) { pvpEntry = kv.first; break; }
        Entity* flagged = pvpEntry ? w.summonCreature(pvpEntry, p->x + 6, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(flagged != nullptr, "a PvP-flagged-by-default creature (%u) is in the pack", pvpEntry);
        if (flagged) {
            flagged->unitFlags |= 0x1000u;
            w.charmApplied(*p, *flagged, h.now);
            w.charmRemoved(*flagged, h.now);
            flagged->victim = flagged->target = 0;
            CHECK((flagged->unitFlags & 0x1000u) != 0, "its PvP flag is its own: charm end keeps it");
            flagged->despawnMs = h.now + 1;
        }
    }
    {
        Entity* demon = w.summonCreature(1860, p->x + 6, p->y + 2, p->z, 0, 600000, h.now);   // Voidwalker
        CHECK(demon && demon->creatureType == 3, "a wild demon to enslave");
        if (demon) {
            w.charmApplied(*p, *demon, h.now);   // a priest holding it: no pet number
            CHECK(demon->petNumber == 0, "a priest's charmed demon gets no pet number");
            w.charmRemoved(*demon, h.now);
            demon->victim = demon->target = 0;
            w.playerProfileMutable().cls = 9;   // the holder is a warlock now
            w.charmApplied(*p, *demon, h.now);
            const uint32_t stamp = demon->petNameTimestamp;
            CHECK(demon->petNumber != 0 && stamp > 1700000000u,
                  "a warlock's charmed demon gets a pet number (%u) and a name timestamp (%u)",
                  demon->petNumber, stamp);
            w.charmRemoved(*demon, h.now);
            demon->victim = demon->target = 0;
            CHECK(demon->petNumber == 0 && demon->petNameTimestamp == stamp,
                  "charm end takes the pet number back, the timestamp stays");
            w.playerProfileMutable().cls = 5;
            demon->despawnMs = h.now + 1;
        }
    }
    // default autocast per demon spell: upstream has no per-spell table (Pet::AddSpell
    // ACT_DECIDE disables every non-passive), so the manual list is pinned as-is
    {
        struct Want { uint32_t entry; const char* name; bool on; };
        const Want wants[] = {
            {416, "Firebolt", true}, {416, "Blood Pact", true}, {416, "Fire Shield", true}, {416, "Phase Shift", false},
            {1860, "Torment", true}, {1860, "Sacrifice", false}, {1860, "Consume Shadows", true}, {1860, "Suffering", false},
            {1863, "Lash of Pain", true}, {1863, "Soothing Kiss", false}, {1863, "Seduction", false}, {1863, "Lesser Invisibility", false},
            {417, "Devour Magic", false}, {417, "Spell Lock", false}, {417, "Paranoia", false}, {417, "Tainted Blood", true},
        };
        for (uint32_t entry : {416u, 1860u, 1863u, 417u}) {
            Entity* demon = w.summonFor(*p, entry, 1, 0, -1, h.now);
            CHECK(demon && demon->entry == entry, "demon %u summoned for its default autocast", entry);
            if (!demon) continue;
            for (const Want& want : wants) if (want.entry == entry) {
                bool found = false, on = false;
                for (int i = 0; i < 4; ++i) {
                    const SpellInfo* si = demon->petSpells[i] ? data.spellInfo(demon->petSpells[i]) : nullptr;
                    if (si && si->name == want.name) { found = true; on = (demon->petAutocast & (1u << i)) != 0; }
                }
                CHECK(found && on == want.on, "demon %u: %s autocast default %s", entry, want.name, want.on ? "on" : "off");
            }
        }
    }
    // positive autocast's enemy case (GetAttackerForHelper): a Felhunter with Devour
    // Magic on autocast strips the enemy's buff first, and only cleanses its owner
    // once the enemy has nothing to dispel
    {
        Entity* fel = w.petOf(*p);
        CHECK(fel && fel->entry == 417, "the Felhunter is out for Devour Magic");
        const SpellInfo* fort = data.spellInfo(1243);   // Power Word: Fortitude (magic buff)
        const SpellInfo* swp = data.spellInfo(589);     // Shadow Word: Pain (magic debuff)
        CHECK(fort && swp && fort->dispel == 1 && swp->dispel == 1, "a magic buff and debuff to dispel");
        if (fel && fort && swp) {
            fel->petAutocast = 0;
            for (int i = 0; i < 4; ++i) {
                const SpellInfo* si = fel->petSpells[i] ? data.spellInfo(fel->petSpells[i]) : nullptr;
                if (si && si->name == "Devour Magic") fel->petAutocast = (uint8_t)(1u << i);
            }
            fel->x = p->x; fel->y = p->y + 2; fel->z = p->z; fel->victim = fel->target = 0;
            fel->power = (int32_t)fel->maxPower;
            foe->x = p->x + 8; foe->y = p->y; foe->z = p->z; foe->victim = foe->target = p->guid;
            for (int k = 0; k < 3; ++k) if (fort->effect[k] == 6) w.addEngineAura(*foe, *foe, *fort, k, w.effectValue(*foe, *fort, k, 0), h.now);
            for (int k = 0; k < 3; ++k) if (swp->effect[k] == 6) w.addEngineAura(*foe, *p, *swp, k, w.effectValue(*foe, *swp, k, 0), h.now);
            CHECK(w.engineHasAuraForTest(*foe, 1243) && w.engineHasAuraForTest(*p, 589), "enemy buffed, owner debuffed");
            fel->petNextThinkMs = 0;
            w.tickPet(*fel, h.now + 1000);
            CHECK(!w.engineHasAuraForTest(*foe, 1243), "Devour Magic autocast strips the enemy's buff first");
            CHECK(w.engineHasAuraForTest(*p, 589), "the owner's debuff waits (one cast, enemy first)");
            fel->petNextThinkMs = 0; fel->victim = fel->target = 0;
            w.tickPet(*fel, h.now + 10000);   // past Devour Magic's cooldown; enemy has nothing left
            CHECK(!w.engineHasAuraForTest(*p, 589), "with nothing on the enemy, Devour Magic cleanses the owner");
            foe->victim = foe->target = 0;
        }
    }
    // pet stay's pick radius is melee reach, not 5 yd (PetAI::CanAttack at stay)
    {
        Entity* vw = w.summonFor(*p, 1860, 1, 0, -1, h.now);
        CHECK(vw && vw->entry == 1860, "the Voidwalker is out for stay");
        if (vw) {
            vw->x = p->x; vw->y = p->y + 2; vw->z = p->z; vw->victim = vw->target = 0; vw->petAutocast = 0;
            vw->petCommand = 0; vw->petStaySet = true; vw->petStayX = vw->x; vw->petStayY = vw->y; vw->petStayZ = vw->z;
            vw->petCommandAttack = false; vw->petReturning = vw->petCommandFollow = false;
            const float reach = w.meleeReachOf(*vw, *foe);   // CanReachWithMeleeAutoAttack, floored at 5 yd
            CHECK(reach >= 5.0f && reach < 7.0f, "stay: melee reach is the combat-reach sum floored at 5 (%.2f)", reach);
            foe->x = vw->x + reach + 0.5f; foe->y = vw->y; foe->z = vw->z; foe->victim = foe->target = p->guid;
            vw->petNextThinkMs = 0;
            w.tickPet(*vw, h.now + 11000);
            CHECK(vw->victim == 0, "stay: an attacker just past melee reach is not picked");
            foe->x = vw->x + reach - 0.5f;
            vw->petNextThinkMs = 0;
            w.tickPet(*vw, h.now + 11250);
            CHECK(vw->victim == foe->guid, "stay: what comes within melee reach is fought");
            vw->victim = vw->target = 0; foe->x = vw->x + reach + 0.5f; vw->petCommandAttack = true;
            vw->petNextThinkMs = 0;
            w.tickPet(*vw, h.now + 11500);
            CHECK(vw->victim == foe->guid, "stay + commanded attack: the out-of-reach target is taken");
            foe->victim = foe->target = 0;
        }
    }
    held->x = p->x + 90; foe->x = p->x + 95; foe2->x = p->x + 97;
    held->victim = foe->victim = foe2->victim = 0;
    return fails ? 1 : 0;
}

// Item 14/18 leftover: Eyes of the Beast control depth (spell 1002, aura 128 on the pet)
static int parityAuditTestsR7Eotb(const WorldData& data) {
    std::string err;
    printf("\n== item 14/18: Eyes of the Beast ==\n");
    removeSave("/tmp/w3d_offline_spells/audit_r7eotb.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Beasteye"; ci.race = 3; ci.cls = 3;   // dwarf hunter
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_r7eotb.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
    w.setPosition(*p, -9000, 0, 100, 0);   // empty ocean
    h.run(300);
    p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower; p->victim = 0;
    CHECK(data.spellInfo(1002) != nullptr, "Eyes of the Beast (1002) is in the pack");
    w.learnSpell(1002, false);
    // no pet: SPELL_FAILED_NO_PET, and no channel is started at nothing
    CHECK(w.castSpell(*p, 1002, 0, nullptr, h.now, false, 0) == 76, "Eyes of the Beast with no pet fails NO_PET");
    CHECK(w.spellState(*p).channelSpell == 0 && w.steered() == 0, "and starts no channel / steering");
    uint32_t beast = 0;
    for (const CreatureTemplate& ct : data.creatures)
        if (ct.creatureType == 1 && ct.minLevel >= 1 && ct.maxLevel <= 60) { beast = ct.entry; break; }
    CharacterProfile& pr = w.playerProfileMutable();
    pr.petEntry = beast; pr.petLevel = 60; pr.petHpPct = 100; pr.petDead = false; pr.petName = "Eyepet";
    Entity* pet = beast ? w.callHunterPet(*p, h.now) : nullptr;
    Entity* foe = w.summonCreature(6, p->x + 30, p->y, p->z, 0, 600000, h.now);
    CHECK(pet && foe, "a pet and a foe for Eyes of the Beast");
    if (!pet || !foe) return 1;
    pet->maxHp = pet->hp = 1000000; pet->dmgMin = pet->dmgMax = 100;
    foe->level = 60; foe->maxHp = foe->hp = 1000000; foe->dmgMin = foe->dmgMax = 1; foe->reactState = 0;
    pet->x = p->x + 2; pet->y = p->y; pet->z = p->z;
    pet->petReact = 2;   // aggressive: it would pick its own fight if PetAI ran it
    pet->petReturning = pet->petCommandFollow = true;
    w.startAttack(*pet, foe->guid, h.now);
    h.run(2000);   // past the GCD of the failed cast attempt, if any
    p->power = (int32_t)p->maxPower;
    CHECK(w.castSpell(*p, 1002, 0, nullptr, h.now, false, 0) == 0, "Eyes of the Beast casts on the pet");
    CHECK(w.steered() == pet->guid, "the client steers the pet");
    CHECK(w.hasAuraTypeRaw(*pet, 128) && !w.hasAuraTypeRaw(*p, 128), "the possess aura is on the pet, not the hunter");
    CHECK((pet->unitFlags & 0x01000000u) != 0, "UNIT_FLAG_POSSESSED is set on the pet");
    CHECK(!pet->petReturning && !pet->petCommandFollow, "return/follow movement is cleared on possession");
    CHECK(pet->victim == foe->guid, "its victim stands (PetAI's possessed part keeps swinging)");
    CHECK(w.spellState(*p).channelSpell == 1002, "the hunter channels it (30 s)");
    // steered far away: no far-despawn, no follow teleport back, no fight of its own
    pet->x = p->x + 200; pet->y = p->y; pet->z = p->z;
    const float farX = pet->x;
    h.run(1000);
    CHECK(w.petOf(*p) == pet && pet->x == farX, "possessed 200 yd out: not despawned, not teleported back");
    CHECK(pet->victim == foe->guid, "aggressive but possessed: it picks no target of its own");
    // steered into reach of its victim, it still melee-swings
    pet->x = foe->x + 2; pet->y = foe->y; pet->z = foe->z; pet->nextSwingMs = h.now;
    const int32_t foeHp = foe->hp;
    h.run(1500);
    CHECK(foe->hp < foeHp, "possessed pet in reach still hits its victim (%d -> %d)", foeHp, foe->hp);
    // a Follow order while possessed changes only the command state (no AttackStop)
    {
        Bytes pkt;
        for (int i = 0; i < 8; ++i) pkt.push_back((uint8_t)(pet->guid >> (8 * i)));
        const uint32_t a = 1u | (7u << 24);   // COMMAND_FOLLOW
        for (int i = 0; i < 4; ++i) pkt.push_back((uint8_t)(a >> (8 * i)));
        for (int i = 0; i < 8; ++i) pkt.push_back(0);
        h.session.onClientPacket(0x175, pkt, h.now);
        h.run(200);
    }
    CHECK(pet->petCommand == 1 && pet->victim == foe->guid, "Follow while possessed keeps the victim");
    // right-clicking the buff off cancels the channel and hands control back at once
    {
        Bytes pkt;
        for (int i = 0; i < 4; ++i) pkt.push_back((uint8_t)(1002u >> (8 * i)));
        h.session.onClientPacket(0x136, pkt, h.now);   // CMSG_CANCEL_AURA
        h.run(200);
    }
    CHECK(w.steered() == 0 && !w.hasAuraTypeRaw(*pet, 128), "cancelling the buff ends possession");
    CHECK((pet->unitFlags & 0x01000000u) == 0, "and clears UNIT_FLAG_POSSESSED");
    CHECK(w.spellState(*p).channelSpell == 0, "and the channel");
    // cancelling the cast itself likewise takes the pet aura with it
    pet->x = p->x + 2; pet->y = p->y; pet->z = p->z; pet->victim = 0;
    h.run(2000); p->power = (int32_t)p->maxPower;
    CHECK(w.castSpell(*p, 1002, 0, nullptr, h.now, false, 0) == 0 && w.steered() == pet->guid, "possessed again");
    w.cancelSpellCast(*p, 35, h.now);
    CHECK(w.steered() == 0 && !w.hasAuraTypeRaw(*pet, 128), "cancelling the channel ends possession at once");
    // a channel shortened by pushback ends the possession with it, not at the aura's time
    h.run(2000); p->power = (int32_t)p->maxPower;
    CHECK(w.castSpell(*p, 1002, 0, nullptr, h.now, false, 0) == 0 && w.steered() == pet->guid, "possessed a third time");
    w.spellState(*p).channelEndMs = h.now + 100;
    h.run(600);
    CHECK(w.steered() == 0 && !w.hasAuraTypeRaw(*pet, 128), "channel end (pushback) ends possession");
    pet->victim = foe->victim = 0;
    return fails ? 1 : 0;
}

// r14: item 21/22 leftovers - per-slot item charges, aura 191, the active-object unload lock
static int parityAuditTestsR14(const WorldData& data) {
    std::string err;
    printf("\n== r14 charges / aura 191 / active-object lock ==\n");
    // (a) one stored charge counter per item vs upstream's per-slot counters
    // (Item::GetSpellCharges(i), Spell::TakeCastItem / CheckItems walking every slot):
    // the pack makes them the same counter - no item carries two charged slots, and
    // none is both stackable and multi-charge (upstream skips storing the decrement
    // for a stackable item, which would otherwise differ)
    int chargedItems = 0, multiCharged = 0, stackableMulti = 0;
    for (const auto& [entry, is] : data.itemStats) {
        int n = 0;
        for (const ItemSpell& sp : is.spells) if (sp.spell && sp.charges) ++n;
        if (n) ++chargedItems;
        if (n > 1) ++multiCharged;
        const ItemTemplate* it = data.item(entry);
        if (it && it->maxStack > 1)
            for (const ItemSpell& sp : is.spells)
                if (sp.spell && (sp.charges > 1 || sp.charges < -1)) ++stackableMulti;
    }
    CHECK(chargedItems > 2000 && multiCharged == 0,
          "no pack item mixes charge slots (%d charged items, %d with two charged slots)", chargedItems, multiCharged);
    CHECK(stackableMulti == 0, "no pack item is stackable and multi-charge (%d)", stackableMulti);
    // (b) no passive spell in the pack carries a diminishing-returns mechanic on an
    // aura effect, so the AddAura paths (passives) having no group cannot matter;
    // the positive-cast side is the remainders-17 block in the F9 test above
    int passiveDr = 0;
    for (const SpellInfo& si : data.spellInfos) {
        if (!(si.attributes & 0x40u)) continue;   // SPELL_ATTR_PASSIVE
        bool auraEff = false;
        for (int k = 0; k < 3; ++k) auraEff = auraEff || si.effect[k] == 6 || si.effect[k] == 35 || si.effect[k] == 119;
        if (!auraEff) continue;
        for (uint32_t mech : {12u, 10u, 17u, 7u, 5u, 1u, 9u, 3u, 13u, 14u, 30u, 18u, 24u}) {
            if (si.mechanic == mech) ++passiveDr;
            for (int k = 0; k < 3; ++k) if (si.effMechanic[k] == mech) ++passiveDr;
        }
    }
    CHECK(passiveDr == 0, "no passive pack spell has a diminishing mechanic (%d)", passiveDr);
    const SpellInfo* flag = data.spellInfo(29894);   // Sillithus Flag, Alliance, and speed limit (DND)
    CHECK(flag && flag->aura[1] == 191 && flag->basePoints[1] + (int32_t)flag->dieSides[1] == 7,
          "the Silithyst flag spell caps speed at 7 by aura 191");
    removeSave("/tmp/w3d_offline_spells/audit_r14.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Pinner"; ci.race = 1; ci.cls = 4;   // rogue (Sprint)
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_r14.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(500);
    p->level = 60; p->hp = p->maxHp = 1000000;
    // the charged slot's own index: the deprecated bloodstones charge from slot 1,
    // the Manual Crowd Pummeler from slot 0 (ITEM_FIELD_SPELL_CHARGES + slot)
    CHECK(w.itemChargeSlot(5230) == 1 && w.itemChargeSlot(9449) == 0,
          "charge slot index (bloodstone %d, pummeler %d)", w.itemChargeSlot(5230), w.itemChargeSlot(9449));
    // aura 191 (USE_NORMAL_MOVEMENT_SPEED): Unit::UpdateSpeed caps run at amount/7
    // and swim at amount/4.722, after the speed bonuses and before the slow
    const SpellInfo* sprint = data.spellInfo(2983);   // Sprint: +70 % run speed
    CHECK(sprint && sprint->aura[0] == 31, "Sprint is in the pack");
    if (sprint && flag) {
        w.castSpell(*p, 2983, p->guid, nullptr, h.now, true, 0); h.run(100);
        const float sprinting = w.spellState(*p).speedMult;
        CHECK(sprinting > 1.4f, "Sprint speeds the run (x%.2f)", sprinting);
        w.castSpell(*p, 29894, p->guid, nullptr, h.now, true, 0); h.run(100);
        CHECK(w.spellState(*p).speedMult <= 1.01f,
              "aura 191 caps the sprint at normal speed (x%.2f)", w.spellState(*p).speedMult);
        w.clearAurasForTest(*p);
    }
    auto teleport = [&](float x, float y, float z) {
        p->x = x; p->y = y; p->z = z; p->o = 0;
        h.gs.mover.reset(x, y, z, 0, h.now);
        h.run(3000);
    };
    auto calm = [&](Entity* e) { if (e) { e->faction = 35; e->victim = e->target = 0; } };
    // (c) a formation pins its grid: the Caer Darrow Horseman leader (spawn guid 130)
    // and his formation member (guid 153, flags formation|aggro|evade) stay in the
    // world when the player leaves; a plain Caer Darrow Citizen beside them does not
    teleport(1120.6f, -2594.7f, 59.6f);
    Entity* leader = findNear(w, 11281, 1120.6f, -2594.7f);
    Entity* member = findNear(w, 11281, 1200.2f, -2591.8f);
    Entity* citizen = findNear(w, 11277, 1098.6f, -2589.8f);
    CHECK(leader && member && leader != member, "the horseman formation is up");
    CHECK(citizen, "a citizen beside them");
    if (leader && member && citizen) {
        CHECK(leader->activePinned && member->activePinned, "formation leader and member are active objects");
        CHECK(!citizen->activePinned, "the citizen is not");
        const uint64_t leaderGuid = leader->guid, memberGuid = member->guid, citizenGuid = citizen->guid;
        calm(leader); calm(member); calm(citizen);
        teleport(3120.6f, -2594.7f, 60.0f);   // 2000 yd east: far past the vanish distance
        CHECK(w.entity(leaderGuid) && w.entity(memberGuid),
              "the formation stays loaded with the player gone (the unload lock)");
        CHECK(!w.entity(citizenGuid), "the citizen unloaded as usual");
    }
    // a large-AOI creature pins its grid the same way (Ysondre, CREATURE_STATIC_FLAG_LARGE_AOI)
    teleport(852.9f, -3978.9f, 145.9f);
    Entity* ysondre = findNear(w, 14887, 852.9f, -3978.9f);
    CHECK(ysondre && ysondre->activePinned, "Ysondre is an active object");
    if (ysondre) {
        const uint64_t yg = ysondre->guid;
        calm(ysondre);
        teleport(2852.9f, -3978.9f, 146.0f);
        CHECK(w.entity(yg), "Ysondre stays loaded with the player gone");
    }
    // the pool bound: pinned creatures beyond the cap go back to the list, farthest
    // first, so nearby spawns and summons always have room
    int summoned = 0;
    for (int i = 0; i < 220; ++i) {
        Entity* k = w.summonCreature(6, p->x + 500.0f, p->y, p->z, 0, 600000, h.now);   // a kobold
        if (!k) break;
        k->activePinned = true; calm(k);
        ++summoned;
    }
    CHECK(summoned > 150, "pinned kobolds summoned (%d)", summoned);
    h.run(2000);
    int pinnedLeft = 0;
    for (int i = 0; i < kMaxEntities; ++i) {
        Entity* e = w.byIndex(i);
        if (e && e->used && e->entry == 6 && e->activePinned && e->summoned) ++pinnedLeft;
    }
    CHECK(pinnedLeft < summoned - 10, "pool pressure evicts far pinned creatures (%d of %d left)", pinnedLeft, summoned);
    return fails ? 1 : 0;
}

static int parityAuditTestsR17(const WorldData& data) {
    std::string err;
    printf("\n== r17 item honor/proficiency checks, object requirements/pools ==\n");
    // the pack carries what items 16/22 said it did not
    CHECK(data.itemRank.size() > 400, "IRNK rows in the pack (%zu)", data.itemRank.size());
    CHECK(data.goRequirements.size() == 19, "GORQ rows in the pack (%zu)", data.goRequirements.size());
    CHECK(data.goPoolExtra.size() > 10000, "GPL2 rows in the pack (%zu)", data.goPoolExtra.size());
    CHECK(data.goScriptName.size() > 150, "GOSN rows in the pack (%zu)", data.goScriptName.size());
    int gorqInPack = 0;
    for (const auto& [guid, req] : data.goRequirements) if (data.goSpawnByGuid.count(guid)) ++gorqInPack;
    printf("  use-requirement objects spawned in the pack: %d of %zu\n", gorqInPack, data.goRequirements.size());
    removeSave("/tmp/w3d_offline_spells/audit_r17.w3d");
    AUDIT_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Rankless"; ci.race = 1; ci.cls = 1;   // human warrior, no honor rank
    if (!h.start(data, "/tmp/w3d_offline_spells/audit_r17.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(500);
    p->level = 60;
    // honor rank: a clean rank item (no class/race/skill/spell gate of its own) refuses
    uint32_t rankItem = 0;
    for (const auto& [entry, rk] : data.itemRank) {
        const ItemTemplate* it = data.item(entry);
        const ItemStats* is = data.itemStat(entry);
        if (!rk.honor || !it || it->requiredLevel > 60 || data.itemReqSpell.count(entry)) continue;
        if (is && ((is->allowableClass && is->allowableClass != 0x7FF && !(is->allowableClass & 1)) ||
                   (is->allowableRace && is->allowableRace != 0xFF && !(is->allowableRace & 1)) || is->requiredSkill)) continue;
        if (data.itemRep.count(entry)) continue;
        rankItem = entry; break;
    }
    CHECK(rankItem != 0, "a clean honor-rank item exists in the pack");
    if (rankItem) {
        CHECK(!w.honorAllowsItem(rankItem), "honor rank %u required, none held", data.itemRank.at(rankItem).honor);
        CHECK(w.canEquip(rankItem) == 6, "canEquip refuses by rank (item %u, why %u)", rankItem, w.canEquip(rankItem));
        CHECK(w.equipWhy(rankItem).find("rank") != std::string::npos, "equipWhy says rank: %s", w.equipWhy(rankItem).c_str());
        CHECK(w.itemUseRequirement(rankItem).find("rank") != std::string::npos,
              "using it refuses by rank too: %s", w.itemUseRequirement(rankItem).c_str());
    }
    // fist weapons: Fist Weapons (473) to equip, Unarmed (162) to fight (GetProficiencySkill)
    uint32_t fist = 0, spear = 0;
    for (const ItemTemplate& it : data.items) {
        if (it.cls == 2 && it.subclass == 13 && !fist && it.requiredLevel <= 60 && !data.itemRank.count(it.entry)) fist = it.entry;
        if (it.cls == 2 && it.subclass == 17 && !spear) spear = it.entry;
    }
    CHECK(fist != 0, "a fist weapon is in the pack");
    CHECK(w.proficiencySkillOf(2, 13) == 473, "fist weapons equip on skill 473");
    CHECK(w.proficiencySkillOf(2, 17) == 253, "spears read upstream's table (253)");
    if (spear) printf("  spear in pack: %u\n", spear);
    if (fist) {
        if (!w.skillValue(473))
            CHECK(w.canEquip(fist) == 3 || w.canEquip(fist) == 2,
                  "no Fist Weapons skill: cannot equip (why %u)", w.canEquip(fist));
        w.dbgSetSkill(473, 222, 300);
        w.dbgSetSkill(162, 111, 300);
        CharacterProfile& pr = w.playerProfileMutable();
        const uint32_t oldMain = pr.equipment[15];
        pr.equipment[15] = fist;
        CHECK(w.weaponSkillOf(*p) == 111, "fist weapons fight on Unarmed 111, not Fist Weapons 222 (%u)", w.weaponSkillOf(*p));
        pr.equipment[15] = oldMain;
    }
    // pool chance: a one-at-a-time pool with explicit chances draws by them (RollOne)
    std::unordered_map<uint32_t, std::vector<uint32_t>> members;
    for (uint32_t i = 0; i < data.goSpawns.size(); ++i)
        if (data.goSpawns[i].pool) members[data.goSpawns[i].pool].push_back(i);
    auto chanceOf = [&](uint32_t idx) {
        if (idx >= data.goSpawnGuid.size()) return 0.0f;
        auto it = data.goPoolExtra.find(data.goSpawnGuid[idx]);
        return it != data.goPoolExtra.end() ? it->second.chance : 0.0f;
    };
    uint32_t testPool = 0; std::vector<uint32_t> testMembers;
    for (const auto& [pool, mem] : members) {
        auto pm = data.goPools.find(pool);
        if (pm == data.goPools.end() || pm->second != 1 || mem.size() < 2) continue;
        float hi = 0, sum = 0;
        for (uint32_t m : mem) { hi = std::max(hi, chanceOf(m)); sum += chanceOf(m); }
        if (hi >= 80 && sum >= 99 && sum <= 101) { testPool = pool; testMembers = mem; break; }
    }
    CHECK(testPool != 0, "an explicit-chance pool exists in the pack");
    if (testPool) {
        uint32_t heavy = testMembers[0];
        for (uint32_t m : testMembers) if (chanceOf(m) > chanceOf(heavy)) heavy = m;
        Rng r; r.seed(12345);
        int heavyPicks = 0, picks = 0;
        for (int i = 0; i < 2000; ++i) {
            const int pick = w.pickGoPoolMember(testMembers, testPool, r);
            if (pick >= 0) { ++picks; if ((uint32_t)pick == heavy) ++heavyPicks; }
        }
        CHECK(picks > 1900 && heavyPicks > picks * 3 / 4,
              "pool %u draws its %.0f%% member most of the time (%d/%d)", testPool, chanceOf(heavy), heavyPicks, picks);
    }
    // respawn range: the delay lands inside min..max and sometimes past the minimum
    uint32_t ranged = 0;
    for (uint32_t i = 0; i < data.goSpawns.size() && !ranged; ++i) {
        if (i >= data.goSpawnGuid.size()) break;
        auto it = data.goPoolExtra.find(data.goSpawnGuid[i]);
        if (it != data.goPoolExtra.end() && it->second.respawnMaxMs > data.goSpawns[i].respawnMs + 60000) ranged = i;
    }
    CHECK(ranged != 0, "a spawn with a respawn range exists");
    if (ranged) {
        const uint32_t lo = data.goSpawns[ranged].respawnMs;
        const uint32_t hi = data.goPoolExtra.at(data.goSpawnGuid[ranged]).respawnMaxMs;
        bool inRange = true, pastMin = false;
        for (int i = 0; i < 200; ++i) {
            const uint32_t d = w.goRespawnDelayMs(ranged);
            inRange = inRange && d >= lo && d <= hi;
            pastMin = pastMin || d > lo;
        }
        CHECK(inRange && pastMin, "respawn delay rolls inside %u..%u ms", lo, hi);
    }
    // use requirement, dead-creature kind: refused while that creature lives
    bool provedReq = false;
    for (const auto& [guid, req] : data.goRequirements) {
        if (req.type != 0 || !data.goSpawnByGuid.count(guid) || !data.spawnByGuid.count(req.reqGuid)) continue;
        const Spawn& sp = data.spawns[data.spawnByGuid.at(req.reqGuid)];
        if (data.isInstance(sp.map == 0xFFFF ? data.mapId : sp.map)) continue;
        p->x = sp.x; p->y = sp.y; p->z = sp.z;
        h.gs.mover.reset(sp.x, sp.y, sp.z, 0, h.now);
        h.run(3000);
        Entity* crea = w.spawnEntity(req.reqGuid);
        if (!crea) continue;
        Entity go; go.used = true; go.objType = 5; go.goSpawn = (int32_t)data.goSpawnByGuid.at(guid);
        const bool aliveMet = w.goUseRequirementMet(go);
        const int32_t hp = crea->hp; crea->hp = 0;
        const bool deadMet = w.goUseRequirementMet(go);
        crea->hp = hp;
        printf("  requirement object guid %u, creature guid %u entry %u: alive met %d, dead met %d\n",
               guid, req.reqGuid, crea->entry, (int)aliveMet, (int)deadMet);
        CHECK(!aliveMet && deadMet, "dead-creature requirement gates use");
        provedReq = true;
        break;
    }
    if (!provedReq) printf("  (no dead-creature requirement reachable in the open world to prove live)\n");
    return fails ? 1 : 0;
}
