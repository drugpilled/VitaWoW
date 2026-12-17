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
    printf(fails ? "\nAUDIT TEST: %d FAILED\n" : "\nAUDIT TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
