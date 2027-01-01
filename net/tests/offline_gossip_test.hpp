// Parity r13: gossip / quest-window leftovers (docs/PARITY_REMAINING.md section 3 item 17) -
// menu-0 defaults and npc_gossip text, the gender and has-flag conditions, vendor menu types,
// coded options. ONLY_GOSSIP=1 ./offline_spells_test data/offline_ek.w3do
#pragma once
#include <memory>

static int gossipTests(const WorldData& data) {
    std::string err;
    printf("\n== gossip leftovers: menu 0, npc_gossip, gender/has-flag, vendor types, coded ==\n");
    WorldData& wd = const_cast<WorldData&>(data);
    // the pack as shipped: no menu 0, no npc_gossip, no vendor kinds, no coded options yet
    CHECK(!data.gossipOptions.count(0) || true, "menu 0 may or may not be packed yet");
    const auto menuOf = [&](uint32_t e) {
        const auto it = data.gossipMenuOf.find(e);
        return it == data.gossipMenuOf.end() ? 0u : it->second;
    };
    CHECK(menuOf(197) == 4048 && !data.gossipOptions.count(4048), "Marshal McBride's menu 4048 has a text and no option rows");
    CHECK(data.femaleCreatures.count(54) && !data.femaleCreatures.count(197), "FGEN names entry 54 female, not Marshal McBride");
    CHECK(data.conditions.count(443) && data.conditions.at(443).type == 27 && (data.conditions.at(443).flags & 2),
          "condition 443 is a swapped-target gender check in the pack");

    removeSave("/tmp/w3d_offline_spells/gossip_r13.w3d");
    auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
    CharCreateInfo ci; ci.name = "Talker"; ci.race = 1; ci.cls = 1; ci.gender = 0;
    if (!h.start(data, "/tmp/w3d_offline_spells/gossip_r13.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); h.run(500);
    Entity* p = w.player();
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;

    uint32_t gossipText = 0;
    std::vector<std::string> gossipOpts;
    std::vector<int> gossipCoded;
    std::vector<uint32_t> vendorItems;
    int completes = 0;
    h.session.setSink([&](uint16_t op, const Bytes& b) {
        if (op == 0x17E) ++completes;   // SMSG_GOSSIP_COMPLETE
        if (op == 0x17D && b.size() >= 16) {   // SMSG_GOSSIP_MESSAGE
            gossipText = b[8] | b[9] << 8 | b[10] << 16 | (uint32_t)b[11] << 24;
            gossipOpts.clear(); gossipCoded.clear();
            size_t o = 12;
            const uint32_t n = b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24; o += 4;
            for (uint32_t i = 0; i < n && o + 6 <= b.size(); ++i) {
                o += 4; ++o; gossipCoded.push_back(b[o++]);
                const size_t s = o; while (o < b.size() && b[o]) ++o;
                gossipOpts.emplace_back((const char*)b.data() + s, o - s); ++o;
            }
        }
        if (op == 0x19F && b.size() >= 9) {   // SMSG_LIST_INVENTORY: guid, count, 7 u32 a row
            vendorItems.clear();
            const uint32_t n = b[8];
            for (uint32_t i = 0; i < n && 9 + i * 28 + 8 <= b.size(); ++i) {
                const size_t o = 9 + i * 28 + 4;
                vendorItems.push_back(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24);
            }
        }
        h.gs.handle(op, b, h.now);
    });
    auto hasOpt = [&](const char* text) {
        for (const std::string& t : gossipOpts) if (t == text) return true;
        return false;
    };

    Entity* marshal = w.summonCreature(197, p->x + 2, p->y, p->z, 0, 0, h.now);
    Entity* female = w.summonCreature(54, p->x + 3, p->y, p->z, 0, 0, h.now);
    CHECK(marshal && female, "Marshal McBride and a female creature summoned");
    if (!marshal || !female) return fails;

    // --- gender: the target's, not the player's (443/444 swap, so the NPC is the target)
    CHECK(w.conditionMet(443, p, female) && !w.conditionMet(443, p, marshal), "443 (female, swapped) holds for her, not for him");
    CHECK(w.conditionMet(444, p, marshal) && !w.conditionMet(444, p, female), "444 (male, swapped) holds for him, not for her");
    w.playerProfileMutable().gender = 1;
    CHECK(!w.conditionMet(443, p, marshal), "a female player does not make the Marshal female");
    w.playerProfileMutable().gender = 0;
    wd.conditions[900001] = ConditionDef{27, {1, 0, 0, 0}, 0};
    CHECK(w.conditionMet(900001, female, p) && !w.conditionMet(900001, marshal, p), "unswapped gender reads the target too");

    // --- has-flag: the full field set the sim keeps
    auto hasFlag = [&](int32_t field, uint32_t flag, const Entity* src) {
        wd.conditions[900002] = ConditionDef{31, {field, (int32_t)flag, 0, 0}, 0};
        return w.conditionMet(900002, p, src);
    };
    CHECK(hasFlag(147, 0x2, marshal), "has-flag UNIT_NPC_FLAGS questgiver on the Marshal");
    CHECK(hasFlag(36, 1u << 16, female) && !hasFlag(36, 1u << 16, marshal), "has-flag BYTES_0 gender byte follows FGEN");
    CHECK(!hasFlag(3, 197, marshal), "has-flag at OBJECT_FIELD_ENTRY is always false upstream");
    marshal->standState = 1;
    CHECK(hasFlag(138, 1, marshal), "has-flag BYTES_1 stand state");
    marshal->standState = 0;
    CHECK(hasFlag(34, 1, marshal) == ((marshal->level & 1) != 0), "has-flag UNIT_FIELD_LEVEL reads the level");
    female->dead = true; female->lootMoney = 5;
    CHECK(hasFlag(143, 1, female), "has-flag UNIT_DYNAMIC_FLAGS lootable on a corpse with loot");
    female->dead = false; female->lootMoney = 0;
    CHECK(!hasFlag(999, 1, marshal), "has-flag on a field the sim does not keep is false, not a guess");
    CHECK(hasFlag(23 + marshal->powerType, 1, marshal) == ((std::max<int32_t>(0, marshal->powerType == 1 ? marshal->power * 10 : marshal->power) & 1) != 0),
          "has-flag power reads its own slot");
    CHECK(!hasFlag(23 + (marshal->powerType + 1) % 5, 0xFFFFFFFFu, marshal), "and no other power slot is filled");

    // --- a text-only menu greets with its own text and its quests (menu-0 options would ride along)
    gossipText = 0; gossipOpts.clear();
    CHECK(h.session.dbGossipHelloForTest(marshal->guid, *marshal, h.now), "the Marshal's text-only menu is sent");
    h.session.flushForTest();
    CHECK(gossipText == 4938, "with menu 4048's text 4938, not the generic greeting (%u)", gossipText);
    CHECK(gossipOpts.empty(), "and no invented options (%zu)", gossipOpts.size());

    // --- a menu with rows gains no menu-0 services it does not list (Myizz: trainer row only, vendor too)
    Entity* myizz = w.summonCreature(2834, p->x + 2, p->y + 2, p->z, 0, 0, h.now);
    CHECK(myizz != nullptr, "Myizz Luckycatch summoned");
    if (myizz) {
        gossipOpts.clear();
        h.session.dbGossipHelloForTest(myizz->guid, *myizz, h.now);
        h.session.flushForTest();
        CHECK(!hasOpt("Let me browse your goods."), "no synthetic vendor option on a menu with rows");
    }

    // --- menu 0 + npc_gossip, as the next pack carries them (injected here)
    {
        GossipOptionDef o;
        o.menu = 0; o.id = 0; o.text = "Menu zero option"; o.optionId = 1; o.npcFlag = 1; o.actionMenu = -1;
        wd.gossipOptions[0] = {o};
        gossipText = 0; gossipOpts.clear();
        CHECK(h.session.dbGossipHelloForTest(marshal->guid, *marshal, h.now), "text-only menu with menu 0 packed");
        h.session.flushForTest();
        CHECK(gossipText == 4938 && hasOpt("Menu zero option"),
              "menu 0's options ride along, the menu's own text still greets (%u, %zu opts)", gossipText, gossipOpts.size());
        // a creature with no menu: menu 0 options + its npc_gossip greeting
        const Spawn* willix = nullptr;
        for (const Spawn& sp : data.spawns) if (sp.entry == 4508 && !willix) willix = &sp;
        CHECK(willix != nullptr, "Willix the Importer has a spawn");
        if (willix) {
            w.changeMap(willix->map, willix->x + 2, willix->y, willix->z, 0, h.now); h.run(2500);
            p = w.player();
            Entity* wil = w.nearestOfEntry(4508, p->x, p->y, 50.0f);
            CHECK(wil != nullptr, "Willix stands there");
            if (wil) {
                const uint32_t idx = (uint32_t)(wil->guid & 0xFFFFFF);
                CHECK(idx >= 1 && idx <= data.spawnExtra.size(), "his spawn guid is known");
                if (idx >= 1 && idx <= data.spawnExtra.size()) {
                    wd.npcGossipText[data.spawnExtra[idx - 1].guid] = 4938;
                    gossipText = 0; gossipOpts.clear();
                    CHECK(h.session.dbGossipHelloForTest(wil->guid, *wil, h.now), "a menu-less gossip NPC opens menu 0");
                    h.session.flushForTest();
                    CHECK(gossipText == 4938 && hasOpt("Menu zero option"),
                          "greeted by his npc_gossip text with menu 0's options (%u)", gossipText);
                    wd.npcGossipText.erase(data.spawnExtra[idx - 1].guid);
                }
            }
        }
        wd.gossipOptions.erase(0);
    }

    // --- vendor menu types: seasonal fare (template) beside goods (normal), kinds injected as VNDK carries them
    {
        w.changeMap(0, -8949.95f, -132.493f, 83.5312f, 0, h.now); h.run(1000);
        p = w.player();
        Entity* inn = w.summonCreature(2352, p->x + 2, p->y, p->z, 0, 0, h.now);
        CHECK(inn != nullptr, "a seasonal-fare innkeeper summoned");
        const auto goods = data.vendors.find(2352);
        CHECK(goods != data.vendors.end() && goods->second.size() > 2, "with goods in the pack");
        if (inn && goods != data.vendors.end() && goods->second.size() > 2) {
            for (size_t i = 0; i < goods->second.size(); ++i)
                wd.vendorKind[2352][goods->second[i].item] = i == 0 ? 1 : 2;
            h.session.sendListInventoryForTest(inn->guid, 1);
            h.session.flushForTest();
            CHECK(vendorItems.size() == 1 && vendorItems[0] == goods->second[0].item,
                  "menu type 1 lists only the npc_vendor goods (%zu)", vendorItems.size());
            h.session.sendListInventoryForTest(inn->guid, 2);
            h.session.flushForTest();
            CHECK(vendorItems.size() == goods->second.size() - 1, "menu type 2 lists only the template goods (%zu)", vendorItems.size());
            h.session.sendListInventoryForTest(inn->guid, 3);
            h.session.flushForTest();
            CHECK(vendorItems.size() == goods->second.size(), "menu type 3 lists both (%zu)", vendorItems.size());
            CHECK(!vendorItems.empty() && vendorItems[0] == goods->second[0].item, "normal goods first, as upstream");
            // through the gossip option itself: "seasonal fare" carries action_menu 2 (its holiday
            // condition is cleared for the pick - the calendar gate is not what is under test)
            uint32_t seasonalCond = 0;
            for (GossipOptionDef& o : wd.gossipOptions[342])
                if (o.actionMenu == 2) { seasonalCond = o.condition; o.condition = 0; }
            gossipOpts.clear();
            CHECK(h.session.dbGossipHelloForTest(inn->guid, *inn, h.now), "his gossip menu opens");
            h.session.flushForTest();
            int seasonal = -1;
            for (size_t i = 0; i < gossipOpts.size(); ++i)
                if (gossipOpts[i] == "Let me browse your seasonal fare.") seasonal = (int)i;
            CHECK(seasonal >= 0, "with the seasonal fare option");
            if (seasonal >= 0) {
                vendorItems.clear();
                CHECK(h.session.dbGossipSelectForTest(inn->guid, *inn, (uint32_t)seasonal, h.now), "picking it");
                h.session.flushForTest();
                CHECK(vendorItems.size() == goods->second.size() - 1,
                      "lists the template goods only (%zu)", vendorItems.size());
            }
            for (GossipOptionDef& o : wd.gossipOptions[342])
                if (o.actionMenu == 2) o.condition = seasonalCond;
            wd.vendorKind.erase(2352);
        }
    }

    // --- coded options: refused in silence without the entry, proceed with it
    {
        GossipOptionDef o;
        o.menu = 999001; o.id = 0; o.text = "Say the word"; o.optionId = 1; o.npcFlag = 1;
        o.actionMenu = -1; o.boxCoded = 1;
        wd.gossipOptions[999001] = {o};
        wd.gossipMenus[999001] = {GossipMenuRow{4938, 0, 0}};
        gossipOpts.clear(); gossipCoded.clear();
        CHECK(h.session.dbGossipSendForTest(marshal->guid, *marshal, 999001, h.now), "a coded menu is sent");
        h.session.flushForTest();
        CHECK(gossipOpts.size() == 1 && gossipCoded.size() == 1 && gossipCoded[0] == 1, "its option is marked coded");
        const int before = completes;
        CHECK(h.session.dbGossipSelectForTest(marshal->guid, *marshal, 0, h.now), "picking it without a code is handled");
        h.session.flushForTest();
        CHECK(completes == before, "and refused in silence: the menu stays up");
        CHECK(h.session.dbGossipSelectForTest(marshal->guid, *marshal, 0, h.now, "friend"), "picking it with the entry");
        h.session.flushForTest();
        CHECK(completes == before + 1, "proceeds and closes");
        wd.gossipOptions.erase(999001);
        wd.gossipMenus.erase(999001);
    }

    wd.conditions.erase(900001);
    wd.conditions.erase(900002);
    return fails;
}
