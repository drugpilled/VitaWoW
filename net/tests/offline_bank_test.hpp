// WoWVita: the bank against vMaNGOS (ONLY_BANK=1). Included by offline_spells_test.cpp after its Harness / CHECK helpers.
// Player::CanBankItem / CanStoreItem (stacks first, special bags first), CanUseBank (the banker near), SplitItem and
// DestroyItem in the bank, bank bag slots (MUST_PURCHASE_THAT_BAG_SLOT, an empty bank bag back out, bound once slotted),
// bankers' gossip (GOSSIP_OPTION_BANKER beside quests), CONDITION_ITEM_WITH_BANK and the save.
#pragma once
#include <memory>

static int bankTests(const WorldData& data) {
    std::string err;
    printf("\n== the bank (vMaNGOS CanBankItem, CanUseBank, SplitItem, bank bags, bankers' gossip) ==\n");
    // BankBagSlotPrices.dbc comes from the converter's safelocs.txt, not the pack: the test sets prices of its own
    WorldData& wd = const_cast<WorldData&>(data);
    const auto pricesBefore = wd.bankPrices;
    if (wd.bankPrices.empty()) for (uint32_t s = 1; s <= 6; ++s) wd.bankPrices[s] = 1000u * s;
    removeSave("/tmp/w3d_offline_spells/bank2.w3d");
    auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
    CharCreateInfo ci; ci.name = "Banker"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/bank2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->money = 5000000; w.playerProfileMutable().money = p->money;
    const CharacterProfile& pr = w.playerProfile();
    int lastError = -1, showBank = 0, gossips = 0;
    std::vector<uint32_t> gossipOpts;
    std::vector<std::string> gossipTexts;
    h.session.setSink([&](uint16_t op, const Bytes& b) {
        if (op == 0x112 && !b.empty()) lastError = b[0];
        if (op == 0x1B8) ++showBank;
        if (op == 0x17D && b.size() >= 16) {   // SMSG_GOSSIP_MESSAGE: guid, text, count, then id u32, icon, coded, text
            ++gossips; gossipOpts.clear(); gossipTexts.clear();
            size_t o = 12; const uint32_t n = b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24; o += 4;
            for (uint32_t i = 0; i < n && o + 6 <= b.size(); ++i) {
                gossipOpts.push_back(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24);
                o += 6; const size_t s = o; while (o < b.size() && b[o]) ++o;
                gossipTexts.emplace_back((const char*)b.data() + s, o - s); ++o;
            }
        }
        h.gs.handle(op, b, h.now);
    });
    auto guidBytes = [](uint64_t g) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(g >> (8 * i))); return b; };
    auto bagV = [&](uint32_t entry) { for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == entry) return (int)pr.bag[i].slot; return -1; };
    auto bankStacks = [&](uint32_t entry) { int n = 0; for (int i = 0; i < pr.bankCount; ++i) n += pr.bank[(size_t)i].entry == entry; return n; };
    auto bankCountOf = [&](uint32_t entry) { uint32_t n = 0; for (int i = 0; i < pr.bankCount; ++i) if (pr.bank[(size_t)i].entry == entry) n += pr.bank[(size_t)i].count; return n; };
    auto bagStacks = [&](uint32_t entry) { int n = 0; for (int i = 0; i < pr.bagCount; ++i) n += pr.bag[i].entry == entry; return n; };
    auto autobank = [&](int v) { lastError = -1; h.session.onClientPacket(0x283, Bytes{255, (uint8_t)(23 + v)}, h.now); h.run(100); };
    auto autostore = [&](uint8_t bag, uint8_t slot) { lastError = -1; h.session.onClientPacket(0x282, Bytes{bag, slot}, h.now); h.run(100); };
    auto clearBags = [&]() { while (pr.bagCount) w.destroyItem(false, 0, 0); };
    auto clearBank = [&]() { while (pr.bankCount) w.destroyBankItem(pr.bank[0].slot, 0); };
    const uint32_t linen = 2589, herb = 2447;
    const ItemTemplate* lt = data.item(linen);
    const uint32_t stack = lt ? std::max<uint32_t>(1, lt->maxStack) : 1;
    CHECK(lt && stack >= 10, "Linen Cloth stacks (%u)", stack);

    // --- CanUseBank: without a banker near, nothing moves (EQUIP_ERR_TOO_FAR_AWAY_FROM_BANK)
    clearBags();
    w.addItemToPlayer(linen, 5, h.now);
    autobank(bagV(linen));
    CHECK(pr.bankCount == 0 && lastError == 35, "no banker: the bank refuses (error %d)", lastError);
    Entity* banker = nullptr;
    for (const CreatureTemplate& ct : data.creatures) if ((ct.npcFlags & 0x100) && !(ct.npcFlags & 0x2)) { banker = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (banker) break; }
    CHECK(banker, "a banker");
    if (!banker) { wd.bankPrices = pricesBefore; return fails; }
    h.session.onClientPacket(0x17B, guidBytes(banker->guid), h.now); h.run(100);   // CMSG_GOSSIP_HELLO
    CHECK(showBank == 1, "talking to a banker opens the bank (its one option, as the 1.12 gossip frame picks it)");

    // --- CanBankItem: stacks with room first, then one free slot
    autobank(bagV(linen));
    CHECK(pr.bankCount == 1 && bankCountOf(linen) == 5 && !w.countPlayerItem(linen), "5 Linen Cloth into the bank");
    w.addItemToPlayer(linen, 5, h.now);
    autobank(bagV(linen));
    CHECK(bankStacks(linen) == 1 && bankCountOf(linen) == 10, "5 more join the stack there (%d stacks, %u)", bankStacks(linen), bankCountOf(linen));
    w.addItemToPlayer(linen, stack, h.now);
    autobank(bagV(linen));
    CHECK(bankStacks(linen) == 2 && bankCountOf(linen) == 10 + stack, "a full stack fills it up, the rest takes a new slot (%d stacks, %u)", bankStacks(linen), bankCountOf(linen));
    // a full bank still takes what fits onto its stacks
    uint32_t single = 0;   // an item that does not stack
    for (const ItemTemplate& t : data.items) if (t.maxStack == 1 && (t.cls == 2 || t.cls == 4) && t.inventoryType && t.inventoryType != 18) { single = t.entry; break; }
    for (int v = 0; v < kBankMain && w.freeBankVSlot(0) >= 0; ++v) {
        w.addItemToPlayer(single, 1, h.now);
        autobank(bagV(single));
    }
    CHECK(w.freeBankVSlot(0) < 0, "the bank's 24 slots are full");
    int part = -1;
    for (int i = 0; i < pr.bankCount; ++i) if (pr.bank[(size_t)i].entry == linen && pr.bank[(size_t)i].count < stack) part = i;
    const uint32_t roomLeft = part >= 0 ? stack - pr.bank[(size_t)part].count : 0;
    w.addItemToPlayer(linen, roomLeft, h.now);
    autobank(bagV(linen));
    CHECK(roomLeft && lastError == -1 && !w.countPlayerItem(linen) && bankCountOf(linen) == 10 + stack + roomLeft, "a full bank: %u more still join a stack", roomLeft);
    w.addItemToPlayer(linen, 1, h.now);
    autobank(bagV(linen));
    CHECK(lastError == 51 && w.countPlayerItem(linen) == 1, "with no room at all: BANK_FULL, it stays in the bags (%d)", lastError);
    // CanStoreItem the other way: onto the bags' stack
    int bankLinen = -1;
    for (int i = 0; i < pr.bankCount; ++i) if (pr.bank[(size_t)i].entry == linen) { bankLinen = pr.bank[(size_t)i].slot; break; }
    uint8_t bb, bs;
    World::bankVToAddr(bankLinen, &bb, &bs);
    autostore(bb, bs);
    {   // (the bank's full stack: 19 join the 1 in the bags, the last one takes a slot of its own)
        bool full = false; for (int i = 0; i < pr.bagCount; ++i) full = full || (pr.bag[i].entry == linen && pr.bag[i].count == stack);
        CHECK(full && bagStacks(linen) == 2 && w.countPlayerItem(linen) == 1 + stack, "out of the bank it fills the stack in the bags first (%d stacks, %u)", bagStacks(linen), w.countPlayerItem(linen));
    }
    CHECK(w.countPlayerItem(linen, true) == w.countPlayerItem(linen) + bankCountOf(linen) && bankCountOf(linen) > 0, "counted with the bank (CONDITION_ITEM_WITH_BANK) it is all there");

    // --- SplitItem and DestroyItem in the bank
    clearBank(); clearBags();
    w.addItemToPlayer(linen, 10, h.now);
    autobank(bagV(linen));
    const int lv = pr.bankCount ? (int)pr.bank[0].slot : -1;
    lastError = -1;
    h.session.onClientPacket(0x10E, Bytes{255, (uint8_t)(39 + lv), 255, (uint8_t)(39 + 5), 4}, h.now); h.run(100);   // CMSG_SPLIT_ITEM bank -> bank
    CHECK(lastError == -1 && bankStacks(linen) == 2 && w.indexAtBankVSlot(5) >= 0 && pr.bank[(size_t)w.indexAtBankVSlot(5)].count == 4, "4 split off inside the bank");
    h.session.onClientPacket(0x10E, Bytes{255, (uint8_t)(39 + 5), 255, 23, 3}, h.now); h.run(100);   // bank -> backpack slot 0
    CHECK(w.countPlayerItem(linen) == 3 && bankCountOf(linen) == 7, "3 split from the bank into the bags");
    h.session.onClientPacket(0x10E, Bytes{255, 23, 255, (uint8_t)(39 + lv), 2}, h.now); h.run(100);   // onto the bank's stack
    CHECK(w.countPlayerItem(linen) == 1 && bankCountOf(linen) == 9 && bankStacks(linen) == 2, "2 split from the bags onto a bank stack");
    lastError = -1;
    h.session.onClientPacket(0x10E, Bytes{255, (uint8_t)(39 + 5), 255, (uint8_t)(39 + 6), 1}, h.now); h.run(100);
    CHECK(lastError == 27 && bankCountOf(linen) == 9, "a whole stack can't be split (COULDNT_SPLIT_ITEMS, %d)", lastError);
    h.session.onClientPacket(0x111, Bytes{255, (uint8_t)(39 + 5), 0}, h.now); h.run(100);   // CMSG_DESTROYITEM
    CHECK(bankCountOf(linen) == 8 && bankStacks(linen) == 1, "an item in the bank can be destroyed");

    // --- bank bag slots: buy, MUST_PURCHASE_THAT_BAG_SLOT, the special bag first, an empty bag back out, bound
    clearBank(); clearBags();
    uint32_t herbBag = 0, plainBag = 0;
    for (const ItemTemplate& t : data.items) {
        const ItemStats* st = data.itemStat(t.entry);
        if (t.inventoryType != 18 || !st || !st->containerSlots) continue;
        // a bag this warrior may actually use: CanBankItem runs CanUseItem on a bank bag slot,
        // and the first herb bag in the pack (21857) is class-restricted, so it is rightly refused
        if (!herbBag && t.cls == 1 && t.subclass == 2 && !w.canEquip(t.entry)) herbBag = t.entry;
        if (!plainBag && t.cls == 1 && t.subclass == 0 && st->bonding == 2 && !w.canEquip(t.entry)) plainBag = t.entry;
    }
    CHECK(herbBag && plainBag, "an herb bag (%u) and a bind-on-equip bag (%u)", herbBag, plainBag);
    w.addItemToPlayer(plainBag, 1, h.now);
    {
        const int v = bagV(plainBag);
        lastError = -1;
        h.session.onClientPacket(0x10C, Bytes{255, 63, 255, (uint8_t)(23 + v)}, h.now); h.run(100);   // CMSG_SWAP_ITEM into bank bag slot 1
        CHECK(lastError == 34 && !pr.bankBag[0], "a bag slot not bought: MUST_PURCHASE_THAT_BAG_SLOT (%d)", lastError);
    }
    const uint32_t money0 = p->money;
    h.session.onClientPacket(0x1B9, guidBytes(banker->guid), h.now); h.run(100);   // CMSG_BUY_BANK_SLOT
    h.session.onClientPacket(0x1B9, guidBytes(banker->guid), h.now); h.run(100);
    CHECK(pr.bankBagsBought == 2 && p->money == money0 - data.bankPrices.at(1) - data.bankPrices.at(2), "two bag slots bought at BankBagSlotPrices' prices");
    w.addItemToPlayer(herbBag, 1, h.now);
    h.session.onClientPacket(0x10C, Bytes{255, 63, 255, (uint8_t)(23 + bagV(plainBag))}, h.now); h.run(100);
    h.session.onClientPacket(0x10C, Bytes{255, 64, 255, (uint8_t)(23 + bagV(herbBag))}, h.now); h.run(100);
    CHECK(pr.bankBag[0] == plainBag && pr.bankBag[1] == herbBag, "the two bags are in the bank's bag slots");
    w.addItemToPlayer(herb, 5, h.now);
    autobank(bagV(herb));
    const int hb2 = w.indexAtBankVSlot(kBankMain + kBagStride);
    CHECK(hb2 >= 0 && pr.bank[(size_t)hb2].entry == herb, "Peacebloom goes into the herb bag before the bank's own slots");
    w.addItemToPlayer(linen, 5, h.now);
    autobank(bagV(linen));
    CHECK(w.indexAtBankVSlot(0) >= 0 && pr.bank[(size_t)w.indexAtBankVSlot(0)].entry == linen, "cloth goes into the bank's first slot");
    autostore(255, 63);
    CHECK(pr.bankBag[0] == 0 && bagV(plainBag) >= 0, "an empty bank bag comes back into the bags");
    {
        int ix = -1; for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == plainBag) ix = i;
        CHECK(ix >= 0 && w.itemBound(plainBag, pr.bag[ix].flags), "and it is soulbound: it was in a bag slot (bind on equip)");
    }
    autostore(255, 64);
    CHECK(pr.bankBag[1] == herbBag && lastError == 31, "a bank bag with something in it stays (CAN_ONLY_DO_WITH_EMPTY_BAGS, %d)", lastError);
    // the save keeps the bank, its bags and the slots bought
    std::string se;
    CHECK(h.session.save(&se), "save");
    {
        auto h2b = std::make_unique<Harness>(); Harness& h2 = *h2b; h2.party = false;
        CHECK(h2.start(data, "/tmp/w3d_offline_spells/bank2.w3d", err, -1), "log in again");
        h2.run(400);
        const CharacterProfile& p2 = h2.session.world().playerProfile();
        int herbs = 0; for (int i = 0; i < p2.bankCount; ++i) if (p2.bank[(size_t)i].entry == herb && p2.bank[(size_t)i].slot == kBankMain + kBagStride) herbs += p2.bank[(size_t)i].count;
        CHECK(p2.bankBagsBought == 2 && p2.bankBag[1] == herbBag && herbs == 5, "after a reload: 2 slots bought, the herb bag with its 5 Peacebloom");
    }

    // --- a banker that ends a quest: its quests and "I would like to check my deposit box." in one menu
    {
        uint32_t qb = 0, quest = 0;
        for (const QuestDef& q : data.quests) {
            for (uint32_t e : q.enders) { const CreatureTemplate* ct = data.creature(e); if (ct && (ct->npcFlags & 0x100)) { qb = e; quest = q.id; break; } }
            if (qb) break;
        }
        CHECK(qb, "a banker that ends a quest (%u, quest %u)", qb, quest);
        if (qb) {
            w.forceQuestForTest(quest);
            Entity* b2 = w.summonCreature(qb, p->x + 2, p->y + 1, p->z, 0, 0, h.now);
            CHECK(b2, "summoned");
            if (b2) {
                const int shown = showBank;
                h.session.onClientPacket(0x17B, guidBytes(b2->guid), h.now); h.run(100);
                // database gossip menus send option ids 10000+index (the legacy menu sent 11):
                // find the deposit-box option by its text and select the id the menu gave it
                uint32_t bankOpt = 0;
                for (size_t i = 0; i < gossipTexts.size(); ++i)
                    if (gossipTexts[i].find("deposit box") != std::string::npos) bankOpt = gossipOpts[i];
                CHECK(gossips && bankOpt && showBank == shown, "the gossip menu has the bank option beside the quest (id %u)", bankOpt);
                Bytes sel = guidBytes(b2->guid); for (int i = 0; i < 4; ++i) sel.push_back((uint8_t)(bankOpt >> (8 * i)));
                h.session.onClientPacket(0x17C, sel, h.now); h.run(100);   // CMSG_GOSSIP_SELECT_OPTION
                CHECK(showBank == shown + 1, "and it opens the bank");
            }
        }
    }
    wd.bankPrices = pricesBefore;
    return fails;
}
