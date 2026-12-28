// unsolicited_test — Tier0 G10 (S6-A14/A15/A16/A21, 7.60, 7.41, S6-B21):
// window-open, action and persist packets need a pending player request
// (plus distance/phase); offline-only custom opcodes are packetSink-guarded
// in both directions; .dbg never reaches a real server. Hand-built packets,
// no world pack needed.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#define private public   // the test places objects in the table directly
#include "../game.hpp"
#undef private

using namespace w3n;

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::vector<std::pair<uint16_t, Bytes>> sent;
static int sentCount(uint16_t op) {
    int n = 0;
    for (auto& p : sent) if (p.first == op) ++n;
    return n;
}

static void addObject(GameSession& s, uint64_t guid, ObjType type, float x, float y, uint32_t npcFlags = 0) {
    WorldObject o;
    o.guid = guid;
    o.type = type;
    o.hasPos = true;
    o.mv.x = x; o.mv.y = y; o.mv.z = 0;
    o.fields.assign(256, 0);
    o.fields[UF::UNIT_HEALTH] = 100;
    o.fields[UF::UNIT_MAXHEALTH] = 100;
    o.fields[UF::UNIT_NPC_FLAGS] = npcFlags;
    s.objects.objs_[guid] = o;
}

int main() {
    const uint64_t kSelf = 1, kNpc = 0x100, kFarNpc = 0x101, kHealer = 0x102;
    const uint64_t kPlayer = 0x200, kFarPlayer = 0x201, kCorpse = 0x300, kBox = 0x400;
    WorldClient wc;
    const float pos[3] = {0, 0, 0};
    wc.beginOffline(kSelf, {}, 0, pos, 0);
    GameSession s;
    s.attach(wc, 1000);
    s.tap = [&](uint32_t, int dir, uint16_t op, const Bytes& d) { if (dir == 1) sent.push_back({op, d}); };
    addObject(s, kSelf, ObjType::Player, 0, 0);
    s.objects.objs_[kSelf].self = true;
    addObject(s, kNpc, ObjType::Unit, 3, 0, 0x1 | 0x4 | 0x10 | 0x100 | 0x1000 | 0x8);
    addObject(s, kFarNpc, ObjType::Unit, 100, 0, 0x1 | 0x4);
    addObject(s, kHealer, ObjType::Unit, 3, 0, 0x20 | 0x40);
    addObject(s, kPlayer, ObjType::Player, 5, 0);
    addObject(s, kFarPlayer, ObjType::Player, 100, 0);
    addObject(s, kCorpse, ObjType::Unit, 2, 0);
    s.objects.objs_[kCorpse].fields[UF::UNIT_HEALTH] = 0;
    addObject(s, kBox, ObjType::GameObject, 2, 0);
    uint32_t ms = 2000;
    auto feed = [&](uint16_t op, const Bytes& b) { s.handle(op, b, ms); };

    // ---- S6-A14: unsolicited window-open packets open nothing
    { Writer w; w.u64(kNpc); w.u32(0); w.u32(0); w.u32(0); feed(0x17D, w.b); }        // gossip
    CHECK(!s.gossip.open, "unsolicited gossip dropped");
    { Writer w; w.u64(kNpc); w.u8(0); feed(0x19F, w.b); }                              // vendor list
    CHECK(!s.vendor.open, "unsolicited vendor dropped");
    { Writer w; w.u64(kNpc); w.u32(0); w.u32(0); w.cstr("hi"); feed(0x1B1, w.b); }     // trainer list
    CHECK(!s.trainer.open, "unsolicited trainer dropped");
    { Writer w; w.u64(kNpc); feed(0x1B8, w.b); }                                       // show bank
    CHECK(!s.bank.open, "unsolicited bank dropped");
    { Writer w; w.u32(1); w.u64(kNpc); w.u32(1); for (int i = 0; i < 8; ++i) w.u32(0xFFFFFFFFu); feed(0x1A9, w.b); }
    CHECK(!s.taxi.open && !s.knownTaxiSet, "unsolicited taxi dropped and not persisted (S6-A21)");
    { Writer w; w.u64(kNpc); w.u32(1); feed(0x255, w.b); }                             // auction hello
    CHECK(!s.auction.open, "unsolicited auction dropped");
    { Writer w; w.u64(kNpc); w.u8(0); w.u8(1); feed(0x26F, w.b); }                     // stabled pets
    CHECK(!s.stable.open, "unsolicited stable dropped");
    { Writer w; w.u64(kNpc); feed(0x2EB, w.b); }                                       // binder confirm
    CHECK(!s.binderConfirm, "unsolicited binder dropped");
    { Writer w; w.u64(kNpc); w.u32(100); feed(0x2AA, w.b); }                           // talent wipe confirm
    CHECK(!s.wipeNpc, "unsolicited talent-wipe dropped");
    { Writer w; w.u64(kNpc); w.cstr("quests"); w.u32(0); w.u32(0); w.u8(0); feed(0x185, w.b); }
    CHECK(!s.questDialog.open(), "unsolicited quest list dropped");
    { Writer w; w.u8(0); feed(0x23B, w.b); }                                            // mail list
    CHECK(!s.mail.listed, "unsolicited mail list dropped");
    { Writer w; w.u32(2); feed(0x120, w.b); }                                           // trade OPEN
    CHECK(s.trade.phase == TradeState::Phase::None, "unsolicited trade open dropped");
    { Writer w; w.u32(1000); feed(0x2B7, w.b); }                                        // duel countdown
    CHECK(!s.duel.fighting, "unsolicited duel countdown dropped");
    CHECK(s.stats.unsolicitedDropped >= 12, "drops counted (%u)", s.stats.unsolicitedDropped);

    // ---- solicited windows open; the same window from far away does not
    s.talkTo(kNpc, ms);
    { Writer w; w.u64(kNpc); w.u32(0); w.u32(1); w.u32(0); w.u8(0); w.u8(0); w.cstr("Browse goods"); w.u32(0); feed(0x17D, w.b); }
    CHECK(s.gossip.open && s.gossip.options.size() == 1, "solicited gossip opens");
    s.openVendor(kFarNpc, ms);
    { Writer w; w.u64(kFarNpc); w.u8(0); feed(0x19F, w.b); }
    CHECK(!s.vendor.open, "vendor window from 100 yd dropped (distance)");
    s.openVendor(kNpc, ms);
    { Writer w; w.u64(kNpc); w.u8(0); feed(0x19F, w.b); }
    CHECK(s.vendor.open, "solicited vendor opens");
    s.questHello(kNpc, ms);
    { Writer w; w.u64(kNpc); w.cstr("quests"); w.u32(0); w.u32(0); w.u8(0); feed(0x185, w.b); }
    CHECK(s.questDialog.open(), "solicited quest list opens");
    s.openMailbox(kBox, ms);
    { Writer w; w.u8(0); feed(0x23B, w.b); }
    CHECK(s.mail.listed, "solicited mail list accepted");

    // ---- S6-A15: loot auto-action only for solicited loot
    s.autoLoot = true;
    sent.clear();
    { Writer w; w.u64(0x999); w.u8(1); w.u32(500); w.u8(0); feed(0x160, w.b); }         // loot response, arbitrary guid
    CHECK(!s.lootWindow.open && sent.empty(), "unsolicited loot opens nothing and sends nothing");
    s.loot(kCorpse, ms);
    sent.clear();
    { Writer w; w.u64(kCorpse); w.u8(1); w.u32(500); w.u8(0); feed(0x160, w.b); }
    CHECK(sentCount(0x15E) == 1 && sentCount(0x15F) == 1, "solicited loot auto-takes money and releases");

    // ---- S6-A15: trainer/stable results re-request only when solicited, once
    s.trainer = TrainerWindow();
    s.trainer.open = true; s.trainer.npc = kNpc;
    TrainerSpell ts; ts.spell = 123; ts.state = 0; ts.cost = 0;
    s.trainer.spells.push_back(ts);
    sent.clear();
    { Writer w; w.u64(kNpc); w.u32(123); feed(0x1B3, w.b); }                            // trainer buy succeeded
    CHECK(sent.empty() && s.trained == 0, "unsolicited trainer success: no count, no re-request");
    CHECK(s.trainSpell(0, ms), "train spell sent");
    sent.clear();
    { Writer w; w.u64(kNpc); w.u32(123); feed(0x1B3, w.b); }
    CHECK(s.trained == 1 && sentCount(0x1B0) == 1, "solicited trainer success re-requests the list once");
    sent.clear();
    { Writer w; w.u64(kNpc); w.u32(123); feed(0x1B3, w.b); }
    CHECK(sent.empty() && s.trained == 1, "repeated trainer success cannot loop");
    s.stable = StableWindow();
    s.stable.open = true; s.stable.npc = kNpc;
    sent.clear();
    { Writer w; w.u8(0x08); feed(0x273, w.b); }                                          // stable result: stabled
    CHECK(sent.empty(), "unsolicited stable result: no re-request");
    s.stableCurrentPet(ms);
    sent.clear();
    { Writer w; w.u8(0x08); feed(0x273, w.b); }
    CHECK(sentCount(0x26F) == 1, "solicited stable result re-requests the list once");
    sent.clear();
    { Writer w; w.u8(0x08); feed(0x273, w.b); }
    CHECK(sent.empty(), "repeated stable result cannot loop");

    // ---- S6-A15: book pages only when asked; no server-driven chain
    sent.clear();
    s.openBook("Book", 10, ms);
    CHECK(sentCount(0x05A) == 1, "first page asked");
    { Writer w; w.u32(12); w.cstr("unsolicited"); w.u32(13); feed(0x05B, w.b); }
    uint32_t next = 0;
    CHECK(!s.pageText(12, &next, ms) || sentCount(0x05A) == 2, "unsolicited page not kept (asked afresh on demand)");
    sent.clear();
    { Writer w; w.u32(10); w.cstr("page ten"); w.u32(11); feed(0x05B, w.b); }
    const std::string* t10 = s.pageText(10, &next, ms);
    CHECK(t10 && *t10 == "page ten" && next == 11, "asked page kept");
    CHECK(sentCount(0x05A) == 1, "one page prefetched ahead of the open book");
    { Writer w; w.u32(11); w.cstr("page eleven"); w.u32(12); feed(0x05B, w.b); }
    sent.clear();
    s.pageText(10, &next, ms);
    CHECK(sent.empty(), "next-page chain is not walked on its own");

    // ---- S6-A21: taxi mask, rewarded quests and bind info persist only when solicited
    s.openTaxi(kNpc, ms);
    { Writer w; w.u32(1); w.u64(kNpc); w.u32(1); w.u32(1); for (int i = 0; i < 7; ++i) w.u32(0); feed(0x1A9, w.b); }
    CHECK(s.taxi.open && s.knownTaxiSet && s.knownTaxi[0] == 1, "solicited taxi window persists the mask");
    { Writer w; w.u32(999); w.u32(0); w.u32(1000); w.u32(0); w.u32(0); feed(0x191, w.b); }   // quest complete, arbitrary id
    CHECK(s.questsCompleted == 0, "unsolicited quest complete dropped");
    s.questDialog = QuestDialog();
    s.questDialog.kind = QuestDialog::Kind::OfferReward;
    s.questDialog.npc = kNpc; s.questDialog.quest = 55;
    s.completeQuest(0, ms);
    { Writer w; w.u32(55); w.u32(0); w.u32(100); w.u32(0); w.u32(0); feed(0x191, w.b); }
    CHECK(s.questsCompleted == 1, "handed-in quest complete accepted");
    { Writer w; w.f32(10); w.f32(20); w.f32(30); w.u32(0); w.u32(12); feed(0x155, w.b); }    // bindpoint at login
    CHECK(s.bindInfo.set && s.bindInfo.x == 10, "login bindpoint accepted");
    { Writer w; w.f32(999); w.f32(999); w.f32(0); w.u32(0); w.u32(12); feed(0x155, w.b); }
    CHECK(s.bindInfo.x == 10, "unsolicited bindpoint dropped");
    { Writer w; w.f32(std::nanf("")); w.f32(0); w.f32(0); w.u32(0); w.u32(12); feed(0x155, w.b); }
    CHECK(s.bindInfo.x == 10, "NaN bindpoint dropped");
    s.binderConfirm = kNpc;
    s.acceptBinder(ms);
    { Writer w; w.f32(50); w.f32(60); w.f32(70); w.u32(1); w.u32(1637); feed(0x155, w.b); }
    CHECK(s.bindInfo.x == 50 && s.bindInfo.map == 1, "binder-accepted bindpoint accepted");

    // ---- S6-A16 / 7.60: offline-only opcodes, both directions
    const uint32_t off0 = s.stats.offlineOnlyDropped;
    { Writer w; w.u8(0); w.u64(0x777); w.u16(60); w.u8(1); w.u8(0); w.u32(0); w.cstr("Fake");
      for (int i = 0; i < 19; ++i) { w.u32(0); w.u16(0); } feed(0x7FF1, w.b); }              // companion gear
    CHECK(s.companionGearCache.empty(), "online companion-gear packet dropped");
    { Writer w; w.u64(kNpc); feed(0x7FF2, w.b); }                                            // wardrobe open
    CHECK(!s.wardrobe.npc, "online wardrobe-open dropped");
    { Writer w; w.u16(2); w.cstr("Somewhere"); w.cstr("Elsewhere"); feed(0x7F0, w.b); }      // dbg places
    CHECK(!s.dbgPlaces.open, "online dbg-places dropped");
    sent.clear();
    s.requestCompanionGear(0x777, ms);
    s.noteIndoorState(true, ms);
    CHECK(s.stats.offlineOnlyDropped >= off0 + 5, "offline-only senders/receivers counted (%u)", s.stats.offlineOnlyDropped);
    // companion-repair tail and auction sort byte stay offline too
    s.vendor.open = true; s.vendor.npc = kNpc; s.vendor.canRepair = true;
    sent.clear();
    s.companionRepair(0x777, true, ms);
    CHECK(sentCount(0x2A8) == 0, "companion repair tail not sent online");
    s.repairAll(ms);
    CHECK(sentCount(0x2A8) == 1, "plain repair still sent online");
    s.auction.open = true; s.auction.npc = kNpc; s.auction.sort = 1;
    sent.clear();
    s.searchAuctions("sword", 0, ms);
    const size_t onlineSize = sent.empty() ? 0 : sent[0].second.size();
    // with the internal offline server attached, the custom opcodes flow
    std::vector<uint16_t> sinkOps;
    wc.packetSink = [&](uint16_t op, const Bytes&) { sinkOps.push_back(op); };
    sent.clear();
    s.searchAuctions("sword", 0, ms);
    CHECK(!sent.empty() && sent[0].second.size() == onlineSize + 1, "auction sort byte only offline");
    s.requestCompanionGear(0x777, ms);
    CHECK(!sinkOps.empty() && sinkOps.back() == 0x7FF0, "companion gear reaches the offline server");
    { Writer w; w.u16(1); w.cstr("Goldshire"); feed(0x7F0, w.b); }
    CHECK(s.dbgPlaces.open, "offline dbg places accepted");
    // The internal server is trusted: its scripted loot (a mined vein) opens
    // without a client packet noting itself first.
    s.autoLoot = false;
    { Writer w; w.u64(0x999); w.u8(1); w.u32(500); w.u8(0); feed(0x160, w.b); }
    CHECK(s.lootWindow.open, "offline server loot opens unasked");
    s.lootWindow = LootWindow();
    wc.packetSink = nullptr;

    // ---- 7.41: .dbg never reaches a real server; fly/noclip toggle offline only
    s.localWorld = false;
    sent.clear();
    s.sendChat(Chat::Say, ".dbg fly", "", ms);
    CHECK(sent.empty() && !s.dbgFly, ".dbg fly online: nothing sent, flag untouched");
    s.sendChat(Chat::Say, ".dbg tele Goldshire", "", ms);
    s.sendTyped("/dbg help", ms);
    s.sendChat(Chat::Say, " .DBG speed 5", "", ms);
    s.sendChat(Chat::Say, ".devtreat bunny", "", ms);
    CHECK(sent.empty(), "no .dbg/.devtreat variant broadcast online");
    s.localWorld = true;
    s.sendChat(Chat::Say, ".dbg fly", "", ms);
    CHECK(s.dbgFly && sent.empty(), ".dbg fly offline toggles locally, sends no chat");
    s.sendChat(Chat::Say, ".dbg help", "", ms);
    CHECK(sentCount(0x095) == 1, ".dbg help still reaches the offline server");
    s.localWorld = false;

    // ---- S6-B21: channel slots capped; guild state only for our own guild
    for (int i = 0; i < 15; ++i) {
        Writer w; w.u8(0x02); w.cstr("Chan" + std::to_string(i)); feed(0x099, w.b);
    }
    CHECK(s.channelSlots().size() == 10, "channel slots capped at ten (%zu)", s.channelSlots().size());
    { Writer w; w.u8(0x02); w.cstr(std::string(200, 'x')); feed(0x099, w.b); }
    CHECK(s.channelSlots().size() == 10, "overlong channel name dropped");
    { Writer w; w.u32(7); w.cstr("Fake Guild"); for (int i = 0; i < 10; ++i) w.cstr("rank"); feed(0x055, w.b); }
    CHECK(!s.guild.id && s.guild.name.empty(), "guild query for another guild claims no state");
    { Writer w; w.u32(0); w.cstr(std::string(5000, 'm')); w.cstr("info"); w.u32(0); feed(0x08A, w.b); }
    CHECK(s.guild.motd.empty(), "unsolicited guild roster dropped");
    s.objects.objs_[kSelf].fields[191] = 7;   // PLAYER_GUILDID: we are in guild 7
    s.requestGuildRoster(ms);
    { Writer w; w.u32(7); w.cstr("Real Guild"); for (int i = 0; i < 10; ++i) w.cstr("rank"); feed(0x055, w.b); }
    CHECK(s.guild.id == 7 && s.guild.name == "Real Guild", "own guild claimed from a solicited query");
    { Writer w; w.u32(0); w.cstr(std::string(5000, 'm')); w.cstr(std::string(5000, 'i')); w.u32(0); feed(0x08A, w.b); }
    CHECK(s.guild.motd.size() == 512 && s.guild.info.size() == 1024, "roster MOTD/info bounded");
    { Writer w; w.u32(0); w.cstr("again"); w.cstr(""); w.u32(0); feed(0x08A, w.b); }
    CHECK(s.guild.motd.size() == 512, "repeated roster without a request dropped");

    // ---- trade/duel/resurrect: unsolicited prompts only from nearby players, in phase
    { Writer w; w.u32(1); w.u64(kFarPlayer); feed(0x120, w.b); }                        // trade BEGIN, far
    CHECK(s.trade.phase == TradeState::Phase::None, "trade request from 100 yd dropped");
    { Writer w; w.u32(1); w.u64(kPlayer); feed(0x120, w.b); }
    CHECK(s.trade.phase == TradeState::Phase::Asked, "nearby trade request accepted");
    { Writer w; w.u32(1); w.u64(kPlayer); feed(0x120, w.b); }
    CHECK(s.trade.phase == TradeState::Phase::Asked, "second trade request does not replace the first");
    s.answerTrade(true, ms);
    { Writer w; w.u32(2); feed(0x120, w.b); }                                            // trade OPEN
    CHECK(s.trade.open(), "accepted trade opens");
    s.cancelTrade(ms);
    { Writer w; w.u64(0x500); w.u64(kFarPlayer); feed(0x167, w.b); }                     // duel requested, far
    CHECK(!s.duel.challenged, "duel challenge from 100 yd dropped");
    { Writer w; w.u64(0x500); w.u64(kPlayer); feed(0x167, w.b); }
    CHECK(s.duel.challenged, "nearby duel challenge accepted");
    s.duel = GameSession::DuelState();
    { Writer w; w.u64(kPlayer); w.u32(4); w.cstr("Bob"); w.u8(0); feed(0x15B, w.b); }    // resurrect offer, alive
    CHECK(!s.resurrectOffer.active, "resurrect offer while alive dropped");
    s.objects.objs_[kSelf].fields[UF::UNIT_HEALTH] = 0;                                  // dead
    { Writer w; w.u64(kFarPlayer); w.u32(4); w.cstr("Bob"); w.u8(0); feed(0x15B, w.b); }
    CHECK(!s.resurrectOffer.active, "resurrect offer from 100 yd dropped");
    { Writer w; w.u64(kPlayer); w.u32(4); w.cstr("Bob"); w.u8(0); feed(0x15B, w.b); }
    CHECK(s.resurrectOffer.active, "nearby resurrect offer while dead accepted");
    // ghost at the spirit healer: solicited gossip auto-selects, confirm follows
    s.objects.objs_[kSelf].fields[UF::PLAYER_FLAGS] = 0x10;                              // ghost
    { Writer w; w.u64(kHealer); feed(0x222, w.b); }                                      // spirit healer confirm
    CHECK(!s.spiritHealerConfirm, "unsolicited spirit-healer confirm dropped");
    s.talkTo(kHealer, ms);
    sent.clear();
    { Writer w; w.u64(kHealer); w.u32(0); w.u32(1); w.u32(0); w.u8(0); w.u8(0); w.cstr("Return me to life"); w.u32(0); feed(0x17D, w.b); }
    CHECK(sentCount(0x17C) == 1 && !s.gossip.open, "solicited healer gossip auto-selects (S6-A15 flow kept)");
    { Writer w; w.u64(kHealer); feed(0x222, w.b); }
    CHECK(s.spiritHealerConfirm == kHealer, "solicited spirit-healer confirm accepted");

    std::printf("unsolicited_test: %d checks, %d failed\n", g_ok + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
