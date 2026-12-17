// WoWVita: regressions for the docs/PARITY_AUDIT.md rows (ONLY_AUDIT=1). Included by offline_spells_test.cpp after its
// Harness / CHECK helpers.
#pragma once
#include <memory>
#define AUDIT_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parityAuditTests(const WorldData& data) {
    std::string err;
    {   // S4: Player::GetResetTalentsCost / UpdateResetTalentsMultiplier (vMaNGOS defaults 1 / 5 / min 2 / max 10)
        printf("\n== S4 talent reset cost ==\n");
        remove("/tmp/w3d_offline_spells/audit_respec.w3d");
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
        remove("/tmp/w3d_offline_spells/audit_dur.w3d");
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
        remove("/tmp/w3d_offline_spells/audit_res.w3d");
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
    printf(fails ? "\nAUDIT TEST: %d FAILED\n" : "\nAUDIT TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
