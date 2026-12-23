// WoWVita: the auction house market (docs/AUCTION_HOUSE_DESIGN.md), ONLY_AH=1. Included by offline_spells_test.cpp after
// its Harness / CHECK helpers. The fixture checks are `.dbg ahtest`'s (offline_ahtest.cpp); the rest drive the real
// session with the client's packets.
#pragma once
#include <memory>

static int auctionHouseTests(const WorldData& data) {
    std::string err;
    printf("\n== auction house: the .dbg ahtest checks ==\n");
    runAhSelfTest(data, "/tmp/w3d_offline_spells/ah_fixture", [](bool ok, const std::string& name) { CHECK(ok, "%s", name.c_str()); });

    printf("\n== auction house: the session ==\n");
    removeSave("/tmp/w3d_offline_spells/ah.w3d");
    auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
    CharCreateInfo ci; ci.name = "Trader"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/ah.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->money = 50000000; w.playerProfileMutable().money = p->money;
    OfflineSaveData& sv = h.session.saveForTest();
    Bytes last; uint32_t lastResultErr = 0xFFFFFFFFu;
    h.session.setSink([&](uint16_t op, const Bytes& b) {
        if (op == 0x25C) last = b;
        if (op == 0x25B && b.size() >= 12) lastResultErr = b[8] | b[9] << 8 | b[10] << 16 | (uint32_t)b[11] << 24;
        h.gs.handle(op, b, h.now);
    });
    Entity* ah = nullptr;
    for (const CreatureTemplate& ct : data.creatures)
        if ((ct.npcFlags & 0x1000) && (ct.faction == 12 || ct.faction == 11)) { ah = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (ah) break; }
    CHECK(ah, "an Alliance auctioneer");
    if (!ah) return fails;
    auto guidBytes = [](uint64_t g) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(g >> (8 * i))); return b; };
    auto put32 = [](Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i))); };
    auto u32at = [&](size_t o) { return (uint32_t)(last[o] | last[o + 1] << 8 | last[o + 2] << 16 | (uint32_t)last[o + 3] << 24); };
    auto list = [&](uint32_t from, const char* name, uint32_t cls = 0xFFFFFFFFu, uint32_t sub = 0xFFFFFFFFu, uint32_t quality = 0xFFFFFFFFu, int order = -1) {
        Bytes q = guidBytes(ah->guid);
        put32(q, from);
        for (const char* c = name; *c; ++c) q.push_back((uint8_t)*c);
        q.push_back(0); q.push_back(0); q.push_back(0);
        put32(q, 0xFFFFFFFFu); put32(q, cls); put32(q, sub); put32(q, quality);
        q.push_back(0);
        if (order >= 0) q.push_back((uint8_t)order);   // (the client's Sort button)
        last.clear();
        h.session.onClientPacket(0x258, q, h.now); h.run(100);
        return last.size() >= 4 ? u32at(0) : 0u;
    };
    constexpr size_t kRow = 4 * 7 + 8 + 4 * 4 + 8 + 4;   // one auction row (writeAuction)
    const uint32_t shown = list(0, "");
    const uint32_t total = last.size() >= 8 ? u32at(4 + shown * kRow) : 0;
    CHECK(shown == 50 && total == kAhListings, "the market lists %u generated auctions, 50 a page (%u)", total, shown);
    CHECK(sv.ahSeed && sv.ahRefreshLeftMs > 0 && sv.ahRefreshes == 0, "opening the auction house set the market up without a refresh");
    // the browse filters and the order (the client's Category / Type / Rarity / Sort buttons)
    {
        auto rows = [&](uint32_t n) {
            std::vector<std::array<uint32_t, 4>> v;   // item, count, buyout, time left
            for (uint32_t i = 0; i < n; ++i) { const size_t o = 4 + i * kRow; v.push_back({u32at(o + 4), u32at(o + 20), u32at(o + 4 * 7 + 8 + 8), u32at(o + 4 * 7 + 8 + 12)}); }
            return v;
        };
        const uint32_t nw = list(0, "", 2);
        bool weapons = nw > 0;
        for (auto& r : rows(nw)) weapons &= data.item(r[0]) && data.item(r[0])->cls == 2;
        CHECK(weapons, "Weapons: only weapons (%u)", nw);
        const uint32_t nc = list(0, "", 4, 1);
        bool cloth = true;
        for (auto& r : rows(nc)) cloth &= data.item(r[0]) && data.item(r[0])->cls == 4 && data.item(r[0])->subclass == 1;
        CHECK(cloth, "Armor > Cloth: only cloth armor (%u)", nc);
        const uint32_t nq = list(0, "", 0xFFFFFFFFu, 0xFFFFFFFFu, 3);
        bool blue = nq > 0;
        for (auto& r : rows(nq)) blue &= data.item(r[0]) && data.item(r[0])->quality >= 3;
        CHECK(blue, "Blue+: only rare or better (%u)", nq);
        const uint32_t n1 = list(0, "", 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 1);
        bool cheap = n1 == 50;
        double prev = 0;
        for (auto& r : rows(n1)) { const double u = (double)r[2] / std::max<uint32_t>(1, r[1]); cheap &= r[2] == 0 || u >= prev; if (r[2]) prev = u; }
        CHECK(cheap, "Cheapest first: unit prices only go up");
        const uint32_t n3 = list(0, "", 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 3);
        bool rare = n3 == 50;
        uint32_t pq = 9;
        for (auto& r : rows(n3)) { const uint32_t qq = data.item(r[0]) ? data.item(r[0])->quality : 0; rare &= qq <= pq; pq = qq; }
        CHECK(rare, "Rarest first: quality only goes down");
        const uint32_t n0 = list(0, ""), total0 = last.size() >= 8 ? u32at(4 + n0 * kRow) : 0;
        CHECK(n0 == 50 && total0 == kAhListings, "no order byte: the plain 1.12 list (%u)", total0);
    }
    // a buyout of a generated listing: paid, mailed, gone from the market
    const uint32_t id0 = u32at(4), item0 = u32at(8), count0 = u32at(4 + 20), buyout0 = u32at(4 + 4 * 7 + 8 + 8);
    {
        Bytes b = guidBytes(ah->guid); put32(b, id0); put32(b, buyout0);
        const uint32_t money0 = p->money;
        const size_t mails = sv.rosterMail[sv.active].size();
        h.session.onClientPacket(0x25A, b, h.now); h.run(100);
        CHECK(lastResultErr == 0 && p->money + buyout0 == money0, "a generated listing bought out for %u", buyout0);
        CHECK(sv.rosterMail[sv.active].size() == mails + 1 && sv.rosterMail[sv.active].back().item == item0 && sv.rosterMail[sv.active].back().itemCount == count0, "the item comes by mail");
        list(0, "");
        CHECK(u32at(4 + shown * kRow) == kAhListings - 1 && u32at(4) != id0, "and it is gone from the market until the refresh");
        h.session.onClientPacket(0x25A, b, h.now); h.run(100);
        CHECK(lastResultErr == 4 && p->money + buyout0 == money0, "buying it again fails");
    }
    // a bid on a generated listing: it settles at the refresh, the item to us
    list(0, "");
    const uint32_t id1 = u32at(4), item1 = u32at(8), start1 = u32at(4 + 4 * 7 + 8);
    {
        Bytes b = guidBytes(ah->guid); put32(b, id1); put32(b, start1);
        h.session.onClientPacket(0x25A, b, h.now); h.run(100);
        OfflineSaveData::Auction* a = nullptr;
        for (auto& x : sv.auctions) if (x.id == id1) a = &x;
        CHECK(lastResultErr == 0 && a && a->bidder == 1 + sv.active && a->bid == start1 && a->leftMs == sv.ahRefreshLeftMs, "a bid on a generated listing: ours until the refresh");
    }
    // our own auction: listed with no evaluation; evaluated once at the refresh
    {
        const uint32_t cheap = 2589;
        w.addItemToPlayerForTest(cheap, 20, h.now);
        int idx = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == cheap) idx = i;
        CHECK(idx >= 0, "20 Linen Cloth to sell");
        Bytes sell = guidBytes(ah->guid);
        const uint64_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
        for (int i = 0; i < 8; ++i) sell.push_back((uint8_t)(g >> (8 * i)));
        put32(sell, 1); put32(sell, 20); put32(sell, 1440);   // (1 copper a cloth: a bargain)
        h.session.onClientPacket(0x256, sell, h.now); h.run(100);
        CHECK(lastResultErr == 0 && !w.countPlayerItem(cheap), "Linen Cloth listed for 24 h");
        h.session.auctionTickForTest(60000);
        CHECK(h.session.ahMarketForTest().lastEvals.empty(), "no evaluation when it is listed");
        // a conjured item is refused
        uint32_t conjured = 0;
        for (const ItemTemplate& t : data.items) if (const ItemStats* is = data.itemStat(t.entry); is && (is->flags & 0x2u) && !is->bonding) { conjured = t.entry; break; }
        if (conjured) {
            w.addItemToPlayerForTest(conjured, 1, h.now);
            int ci = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == conjured) ci = i;
            Bytes s2 = guidBytes(ah->guid);
            const uint64_t g2 = 0x40000000u | (0x2000u + (uint32_t)ci);
            for (int i = 0; i < 8; ++i) s2.push_back((uint8_t)(g2 >> (8 * i)));
            put32(s2, 100); put32(s2, 0); put32(s2, 120);
            h.session.onClientPacket(0x256, s2, h.now); h.run(100);
            CHECK(ci >= 0 && lastResultErr == 4 && w.countPlayerItem(conjured), "a conjured item cannot be auctioned (%u)", conjured);
        }
        const size_t mails = sv.rosterMail[sv.active].size();
        const uint32_t money0 = p->money;
        h.session.auctionTickForTest(sv.ahRefreshLeftMs);
        CHECK(sv.ahRefreshes == 1 && h.session.ahMarketForTest().lastEvals.size() == 1, "the refresh evaluates our one auction once");
        bool sold = false, won = false;
        for (size_t i = mails; i < sv.rosterMail[sv.active].size(); ++i) {
            const auto& l = sv.rosterMail[sv.active][i];
            sold |= l.subject == "0:0:2" && l.money >= 20;
            won |= l.item == item1 && l.subject.rfind(std::to_string(item1) + ":0:1", 0) == 0;
        }
        CHECK(sold, "the bargain sold: the money comes by mail");
        CHECK(won, "the generated listing we bid on is won at the refresh");
        CHECK(p->money == money0, "nothing is paid out of the bags: it all comes by mail");
    }
    // crafted provenance (section 5): Bolt of Linen Cloth (2996) bought and made with Tailoring (2963)
    {
        const uint32_t bolt = 2996;
        CharacterProfile& pr = w.playerProfileMutable();
        auto total = [&](bool crafted) {
            uint32_t n = 0;
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == bolt) n += crafted ? craftedOf(pr.bag[i]) : pr.bag[i].count;
            for (int i = 0; i < pr.bankCount; ++i) if (pr.bank[(size_t)i].entry == bolt) n += crafted ? craftedOf(pr.bank[(size_t)i]) : pr.bank[(size_t)i].count;
            return n;
        };
        auto index = [&] { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == bolt) return i; return -1; };
        w.addItemToPlayerForTest(bolt, 3, h.now);
        CHECK(total(false) == 3 && total(true) == 0, "bought or looted bolts are not crafted");
        w.addItemToPlayerForTest(2589, 4, h.now);
        w.createItemForTest(2963, h.now); w.createItemForTest(2963, h.now);
        CHECK(total(false) == 5 && total(true) == 2, "two bolts made with Tailoring join the stack as crafted (%u of %u)", total(true), total(false));
        // split: ordinary units leave first, nothing is copied
        int ix = index();
        const int fromV = pr.bag[ix].slot;
        int freeV = -1; for (int v = 0; v < kBackpackSlots; ++v) if (w.indexAtVSlot(v) < 0) { freeV = v; break; }
        CHECK(freeV >= 0 && w.splitStored(fromV, freeV, 4) == 0, "split 4 off the stack of 5");
        const int split = w.indexAtVSlot(freeV);
        CHECK(split >= 0 && pr.bag[split].count == 4 && craftedOf(pr.bag[split]) == 1 && total(true) == 2, "the split part: 3 ordinary + 1 crafted; 2 crafted in all (%u)", total(true));
        CHECK(w.moveStored(freeV, fromV) == 0 && total(false) == 5 && total(true) == 2, "merged back: still 2 crafted of 5");
        // the bank and back
        ix = index();
        const int bk = w.bankFromBag(ix);
        CHECK(bk >= 0 && craftedOf(pr.bank[(size_t)bk]) == 2, "banked with its provenance");
        CHECK(w.bagFromBank(bk) >= 0 && total(true) == 2, "and back out");
        // an auction: listed with its crafted units, cancelled, returned by mail, taken back
        ix = index();
        Bytes sell = guidBytes(ah->guid);
        const uint64_t g = 0x40000000u | (0x2000u + (uint32_t)ix);
        for (int i = 0; i < 8; ++i) sell.push_back((uint8_t)(g >> (8 * i)));
        put32(sell, 99999999); put32(sell, 0); put32(sell, 480);   // (8 h: it outlasts the next refresh)
        h.session.onClientPacket(0x256, sell, h.now); h.run(100);
        OfflineSaveData::Auction* mine = nullptr;
        for (auto& a : sv.auctions) if (a.owner && a.item == bolt) mine = &a;
        CHECK(mine && mine->crafted == 2 && mine->count == 5, "listed: 2 of its 5 units crafted");
        if (mine) {
            h.session.auctionTickForTest(sv.ahRefreshLeftMs);
            const auto& ev = h.session.ahMarketForTest().lastEvals;
            bool bonus = false;
            for (const auto& e : ev) bonus |= e.bonus >= 0.10 && e.bonus <= 0.20;
            CHECK(bonus, "its evaluation carries a 10-20 %% bonus for the crafted units");
            Bytes c = guidBytes(ah->guid); put32(c, mine->id);
            h.session.onClientPacket(0x257, c, h.now); h.run(100);
            const auto& box = sv.rosterMail[sv.active];
            CHECK(!box.empty() && box.back().item == bolt && box.back().itemCrafted == 2, "cancelled: the letter keeps the provenance");
            const uint32_t mailId = box.empty() ? 0 : box.back().id;
            Bytes t; for (int i = 0; i < 8; ++i) t.push_back(0); put32(t, mailId);   // CMSG_MAIL_TAKE_ITEM: u64 mailbox, u32 mail
            h.session.onClientPacket(0x246, t, h.now); h.run(100);
            CHECK(total(false) == 5 && total(true) == 2, "taken from the mail: 2 crafted of 5 again (%u of %u)", total(true), total(false));
        }
        // a market purchase is never crafted
        bool clean = true;
        for (const auto& l : sv.rosterMail[sv.active]) if (l.subject.find(":0:1") != std::string::npos) clean &= l.itemCrafted == 0;
        CHECK(clean, "items won or bought at the auction house are not crafted");
        // the vendor still pays the template price
        ix = index();
        const uint32_t sellPrice = data.item(bolt)->sellPrice, money0 = p->money;
        const uint32_t got = w.sellBagItem(ix, 0, h.now);
        CHECK(got == sellPrice * 5 && p->money == money0 + got, "a vendor pays the usual %u for the crafted stack", got);
    }
    // the save: market and timers survive a reload
    {
        w.addItemToPlayerForTest(2589, 2, h.now);
        w.createItemForTest(2963, h.now);   // (a crafted bolt in the bags for the round trip)
        const uint64_t seed = sv.ahSeed; const uint32_t left = sv.ahRefreshLeftMs, gen = sv.ahMarkets[0].generation, refreshes = sv.ahRefreshes;
        CHECK(h.session.save(&err), "saved");
        auto h2 = std::make_unique<Harness>(); h2->party = false;
        if (h2->start(data, "/tmp/w3d_offline_spells/ah.w3d", err, -1)) {
            OfflineSaveData& s2 = h2->session.saveForTest();
            CHECK(s2.ahSeed == seed && s2.ahRefreshLeftMs == left && s2.ahMarkets[0].generation == gen && s2.ahRefreshes == refreshes, "the reloaded market: same seed, generation and time to refresh");
            uint32_t crafted = 0;
            const CharacterProfile& rp = h2->session.world().playerProfile();
            for (int i = 0; i < rp.bagCount; ++i) if (rp.bag[i].entry == 2996) crafted += craftedOf(rp.bag[i]);
            CHECK(crafted == 1, "the crafted bolt is still crafted after a reload (%u)", crafted);
        }
    }
    return fails;
}
