// offline_debug.cpp - the test mode: ".dbg ..." typed in the chat box (offline only). It reaches places, items and spells fast so
// every part of the single-player game can be tried without playing up to it. Listed in docs/DEBUG.md.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <memory>

#include "offline_server.hpp"

namespace w3n {
namespace offline {

namespace {
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool isNumber(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }); }
}

namespace {
struct Place { const char* name; uint32_t map; float x, y, z; };
// .dbg tele <name>: the cities, the first towns of each zone and the dungeon doors (map, x, y, z)
const Place kPlaces[] = {
    {"stormwind", 0, -8913.2f, 554.6f, 94.8f},      {"ironforge", 0, -4981.3f, -881.5f, 502.7f},   {"undercity", 0, 1584.1f, 242.0f, -51.1f},
    {"orgrimmar", 1, 1629.4f, -4373.4f, 32.3f},     {"darnassus", 1, 9947.5f, 2482.7f, 1317.2f},   {"thunderbluff", 1, -1277.4f, 124.8f, 132.3f},
    {"goldshire", 0, -9464.1f, 62.7f, 57.4f},       {"sentinelhill", 0, -10513.0f, 1033.0f, 61.0f}, {"menethil", 0, -3790.0f, -831.0f, 11.0f},
    {"southshore", 0, -851.0f, -574.0f, 12.0f},     {"tarrenmill", 0, -23.4f, -899.0f, 56.0f},     {"bootybay", 0, -14281.9f, 552.6f, 9.9f},
    {"ratchet", 1, -988.0f, -3834.0f, 6.0f},        {"gadgetzan", 1, -7173.0f, -3785.0f, 9.4f},    {"everlook", 1, 6721.0f, -4650.0f, 722.0f},
    {"deadmines", 0, -11208.0f, 1672.0f, 25.7f},    {"wailingcaverns", 1, -740.0f, -2214.0f, 17.0f}, {"blackrock", 0, -7179.3f, -921.2f, 166.8f},
};
}  // namespace

void OfflineSession::debugCommand(const std::string& args, uint32_t nowMs) {
    if (trace) trace(".dbg " + args);   // (the run log shows every .dbg command that arrived: perf_events.txt "dbg: ...")
    Entity* p = world_.player();
    if (!p || !data_) return;
    std::istringstream in(args);
    std::vector<std::string> tok;
    for (std::string t; in >> t;) tok.push_back(t);
    auto say = [&](const std::string& s) { sendChat(0x0A, 0, ".dbg: " + s); };
    auto rest = [&](size_t from) { std::string r; for (size_t i = from; i < tok.size(); ++i) r += (r.empty() ? "" : " ") + tok[i]; return r; };
    const std::string cmd = tok.empty() ? "help" : lower(tok[0]);
    char b[200];
    if (cmd == "help") {
        say("profiler test | profiler fast (a measured flight through cities, open country, a cave and a dungeon; add cities or wild for one half; report in perf_events.txt) | profiler floor (what each part of the frame costs at most) | profiler replay (one frame drawn again without the game) | profiler gpu (what the graphics chip needs its time for) | profiler stop | pos | tele <place> | places | speed N | fly | noclip | tele x y z [map] | goto <creature name> | level N | money GOLD | item <id|name> [n] | learn <spell id>");
        say("questobj2 [quest id | title] (one quest and its objects; default Milly's Harvest) | questobj [type] [n] (quest objects of every type around you, with their quests in the log) | skill (max all) | rep <faction> [n] | mount | fall <yd> | home | kit (bags, food, potions, your spells' reagents)");
        say("learnall (every trainer spell of your class for your level) | cd (clear cooldowns) | heal | god (toggle) | spellname <id> | dialoguetest | ammotest | ahtest | jobtest <profession>|all");
        say("lights (local light catalog: counts, memory, load status) | lights near (nearest active light: type, RGB, intensity, attenuation, groups) | lights furniture (how the 5 nearest placements are lit) | lights markers | lights radius | lights off");
    } else if (cmd == "dialoguetest") {
        unsigned passed = 0, failed = 0, total = 0;
        auto check = [&](bool ok, const std::string& name) {
            if (ok) ++passed; else { ++failed; say("FAIL: " + name); }
            if (trace) trace(std::string("dialoguetest: ") + (ok ? "PASS: " : "FAIL: ") + name);
        };
        for (unsigned e = 0; e < static_cast<unsigned>(CompanionDialogue::Count); ++e) {
            for (uint8_t race = 1; race <= 8; ++race) {
                const auto event = static_cast<CompanionDialogue>(e);
                const unsigned count = companionDialogueVariantCount(event, race);
                check(count > 0 && count <= kMaxDialogueVariants, "pool " + std::to_string(e) + "/" + std::to_string(race));
                for (unsigned v = 0; v < count; ++v) {
                    const char* line = companionDialogue(event, race, v);
                    check(line && *line, "nonempty variant");
                    ++total;
                }
            }
        }
        check(total == 944, "catalog total 944");
        for (unsigned count = 1; count <= kMaxDialogueVariants; ++count) {
            for (unsigned last = 0; last <= count; ++last) {
                unsigned seen = 0;
                for (unsigned draw = 0; draw < dialogueChoiceCount(count, last); ++draw) {
                    const unsigned v = dialogueChoice(count, last, draw);
                    check(v < count && !(seen & (1u << v)) && (count == 1 || v + 1 != last), "variant mapping");
                    seen |= 1u << v;
                }
            }
        }
        auto sandbox = std::make_unique<OfflineSession>();
        unsigned packets = 0;
        bool packetOK = false;
        auto fixture = std::make_unique<CharacterProfile>();
        fixture->name = "Fixture"; fixture->race = 1; fixture->cls = 1; fixture->level = 10;
        sandbox->world_.setData(data_);
        sandbox->world_.reset(nowMs, 12345, *fixture, {}, false);
        const bool hired = sandbox->world_.hireBot(0, *fixture, nowMs);
        check(hired, "isolated mercenary hire");
        const Entity* speaker = sandbox->world_.bot(0);
        std::string previousLine;
        sandbox->setSink([&](uint16_t op, const Bytes& bytes) {
            if (op != 0x096) return;
            ++packets;
            Reader r(bytes);
            const auto type = r.u8();
            const auto lang = r.u32();
            const auto sender = r.u64();
            const auto nameLen = r.u32();
            const auto name = r.cstr();
            const auto target = r.u64();
            const auto textLen = r.u32();
            const auto line = r.cstr();
            const auto tag = r.u8();
            bool valid = false;
            for (unsigned v = 0; v < companionDialogueVariantCount(CompanionDialogue::CommandAffirmative, 1); ++v)
                valid = valid || line == companionDialogue(CompanionDialogue::CommandAffirmative, 1, v);
            packetOK = !r.bad && op == 0x096 && type == 0x0B && lang == 7 &&
                speaker && sender == speaker->guid && nameLen == 8 && name == "Fixture" && target == 0 &&
                textLen == line.size() + 1 && valid && line != previousLine && tag == 0;
            previousLine = line;
        });
        if (hired) {
            for (unsigned i = 0; i < 12; ++i) {
                sandbox->speakCompanion(0, CompanionDialogue::CommandAffirmative, nowMs);
                sandbox->flush();
                check(packets == i + 1 && packetOK, "isolated companion dialogue packet and nonrepetition");
            }
        }
        DialoguePartyGate gate{};
        check(gate.allow(1, 0) && !gate.allow(1, 1) && gate.allow(3, 1), "party arbitration");
        RacialEncounterState encounter{};
        check(encounter.encounter(1, false) && !encounter.encounter(1, false), "encounter deduplication");
        check(encounter.speak(0, 0) && !encounter.speak(0, 119999) && encounter.speak(0, 120000), "encounter cooldown");
        check(dialogueSettlement(true, 0) && !dialogueSettlement(true, 0x100), "settlement classification");
        check(dialogueDungeonFound(false, true, true), "dungeon discovery");
        check(dialogueLandmark(13, 12, 12, 0, false), "landmark discovery");
        say("dialoguetest: " + std::to_string(passed) + " passed, " + std::to_string(failed) + " failed; " + std::to_string(total) + " lines");
    } else if (cmd == "ammotest") {
        unsigned passed = 0, failed = 0;
        auto check = [&](bool ok, const std::string& name) {
            if (ok) ++passed; else ++failed;
            const std::string line = std::string(ok ? "PASS: " : "FAIL: ") + name;
            if (trace) trace("ammotest: " + line);
            if (!ok) say(line);
        };
        // Real converted templates, isolated world; never mutate the live character.
        const uint32_t bow = 2504, gun = 2508, arrow = 2512, bullet = 2516, other = 2515;
        const uint32_t wand = 11287, thrown = 2947, crossbow = 15807;
        bool ready = true;
        for (uint32_t id : {bow, gun, arrow, bullet, other, wand, thrown, crossbow}) {
            const bool found = data_->item(id) != nullptr;
            check(found, "fixture item " + std::to_string(id));
            ready = ready && found;
        }
        if (ready) {
            std::unique_ptr<World> sandbox(new World());
            std::unique_ptr<CharacterProfile> fixture(new CharacterProfile());
            fixture->name = "AmmoTest"; fixture->race = 3; fixture->cls = 3; fixture->level = 60;
            sandbox->setData(data_);
            sandbox->reset(nowMs, 12345, *fixture, {}, false);
            World& w = *sandbox;
            w.setSkills({45u, 300u | (300u << 16), 46u, 300u | (300u << 16), 176u, 300u | (300u << 16), 226u, 300u | (300u << 16), 228u, 300u | (300u << 16)});
            Entity* me = w.player();
            check(me != nullptr, "isolated hunter created");
            if (me) {
                auto& pr = w.playerProfile();
                pr.equipment[17] = bow;
                pr.bagCount = 4;
                pr.bag[0] = BagItem(); pr.bag[0].entry = arrow; pr.bag[0].count = 1; pr.bag[0].slot = 23;
                pr.bag[1] = BagItem(); pr.bag[1].entry = arrow; pr.bag[1].count = 2; pr.bag[1].slot = 24;
                pr.bag[2] = BagItem(); pr.bag[2].entry = other; pr.bag[2].count = 5; pr.bag[2].slot = 25;
                pr.bag[3] = BagItem(); pr.bag[3].entry = bullet; pr.bag[3].count = 5; pr.bag[3].slot = 26;
                auto count = [&](uint32_t id) { unsigned n = 0; for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == id) n += pr.bag[i].count; return n; };
                auto loaded = [&]() { const auto* a = w.loadedAmmo(*me); return a ? a->entry : 0u; };
                check(w.selectAmmo(arrow) == 0 && pr.selectedAmmo == arrow, "valid selection");
                check(w.selectAmmo(bow) == 7 && pr.selectedAmmo == arrow, "reject non-ammunition and preserve selection");
                check(w.selectAmmo(2519) == 23 && pr.selectedAmmo == arrow, "reject unowned ammunition and preserve selection");
                const auto* restricted = data_->item(other);
                const auto oldLevel = pr.level;
                if (restricted->requiredLevel > 0) {
                    pr.level = restricted->requiredLevel - 1;
                    check(w.selectAmmo(other) == 1 && pr.selectedAmmo == arrow, "reject level-restricted ammunition and preserve selection");
                    pr.level = oldLevel;
                } else check(false, "level-restricted fixture required");
                // Synthetic item metadata lives in a tiny separate data pack, never the shared pack.
                {
                    auto restrictedData = std::make_unique<WorldData>();
                    restrictedData->items.push_back(*data_->item(arrow));
                    auto& rules = restrictedData->itemStats[arrow];
                    w.setData(restrictedData.get());
                    check(w.selectAmmo(arrow) == 0, "reselect owned ammunition");
                    check(w.selectAmmo(0) == 0, "clear before restriction tests");
                    rules.allowableClass = 1u << 0; // warrior only
                    check(w.selectAmmo(arrow) == 10 && !pr.selectedAmmo, "class-restricted ammunition rejected");
                    rules.allowableClass = 1u << (pr.cls - 1);
                    check(w.selectAmmo(arrow) == 0, "allowed class accepted");
                    check(w.selectAmmo(0) == 0, "clear before race test");
                    rules.allowableRace = 1u << 1; // orc only
                    check(w.selectAmmo(arrow) == 10 && !pr.selectedAmmo, "race-restricted ammunition rejected");
                    rules.allowableRace = 1u << (pr.race - 1);
                    check(w.selectAmmo(arrow) == 0, "allowed race accepted");
                    check(w.selectAmmo(0) == 0, "clear before skill tests");
                    rules.requiredSkill = 186; rules.requiredSkillRank = 75;
                    check(w.selectAmmo(arrow) == 8 && !pr.selectedAmmo, "missing proficiency rejected");
                    w.setSkills({45u, 300u | (300u << 16), 46u, 300u | (300u << 16), 176u, 300u | (300u << 16), 226u, 300u | (300u << 16), 228u, 300u | (300u << 16), 186u, 1u | (75u << 16)});
                    check(w.selectAmmo(arrow) == 2 && !pr.selectedAmmo, "insufficient skill rank rejected");
                    w.setSkills({45u, 300u | (300u << 16), 46u, 300u | (300u << 16), 176u, 300u | (300u << 16), 226u, 300u | (300u << 16), 228u, 300u | (300u << 16), 186u, 75u | (75u << 16)});
                    check(w.selectAmmo(arrow) == 0, "sufficient skill rank accepted");
                    w.setData(data_);
                }
                const auto oldCharmer = me->charmedBy;
                me->charmedBy = 123;
                check(w.selectAmmo(0) == 39 && pr.selectedAmmo == arrow, "charmed cannot clear");
                check(w.selectAmmo(2519) == 39 && pr.selectedAmmo == arrow, "charm precedes ownership");
                const bool wasDead = me->dead;
                me->dead = true;
                check(w.selectAmmo(bullet) == 38 && pr.selectedAmmo == arrow, "dead character cannot change ammunition");
                check(w.selectAmmo(0) == 38 && pr.selectedAmmo == arrow, "dead character cannot clear ammunition");
                me->dead = wasDead;
                me->charmedBy = oldCharmer;
                check(w.selectAmmo(0) == 0 && !pr.selectedAmmo, "clear selection");
                check(w.needsAmmo(*me) && !loaded(), "no automatic selection");
                check(w.selectAmmo(bullet) == 0, "select bullet");
                check(!loaded(), "bow rejects bullets");
                check(w.selectAmmo(arrow) == 0, "select arrow");
                check(loaded() == arrow, "bow uses selected arrows");
                const auto* am = data_->item(arrow);
                const float expected = (am->dmgMin + am->dmgMax) * 0.5f;
                for (unsigned remaining = 3; remaining > 0; --remaining) {
                    w.clearEvents();
                    const auto oldBagCount = pr.bagCount;
                    const float dps = w.takeAmmo(*me);
                    unsigned consumed = 0, gained = 0;
                    for (int e = 0; e < w.eventCount(); ++e) {
                        const auto& ev = w.events()[e];
                        if (ev.type == SimEvent::ItemConsumed && ev.b == arrow &&
                            ev.spell == oldBagCount && ev.value == 1 && ev.flags == (pr.bagCount < oldBagCount ? 2 : 0)) ++consumed;
                        if (ev.type == SimEvent::ItemGained) ++gained;
                    }
                    check(consumed == 1 && gained == 0, "silent consumption event with pre-removal bag count");
                    check(dps == expected && count(arrow) == remaining - 1, "one round and correct damage bonus, remaining " + std::to_string(remaining - 1));
                }
                check(!loaded() && w.takeAmmo(*me) == 0 && count(other) == 5, "depleted selection never falls back to other arrows");
                check(pr.selectedAmmo == arrow && count(arrow) == 0, "last shot retains selected ammunition ID");
                w.addItemToPlayer(arrow, 2, nowMs);
                check(pr.selectedAmmo == arrow && loaded() == arrow && count(arrow) == 2, "replenishment works without reselection");
                auto ammoIndex = [&](uint32_t id) {
                    for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == id) return i;
                    return -1;
                };
                int ix = ammoIndex(arrow);
                check(ix >= 0 && w.sellBagItem(ix, 1, nowMs) > 0 && count(arrow) == 1 &&
                      pr.selectedAmmo == arrow && loaded() == arrow, "partial sale retains usable selection");
                ix = ammoIndex(arrow);
                check(ix >= 0 && w.sellBagItem(ix, 0, nowMs) > 0 && count(arrow) == 0 &&
                      pr.selectedAmmo == arrow && !loaded(), "selling last arrow retains empty selection");
                w.addItemToPlayer(arrow, 2, nowMs);
                check(loaded() == arrow && count(arrow) == 2, "replenishment after sale");
                ix = ammoIndex(arrow);
                check(ix >= 0 && w.destroyItem(false, ix, 1) && count(arrow) == 1 &&
                      pr.selectedAmmo == arrow && loaded() == arrow, "partial destruction retains usable selection");
                ix = ammoIndex(arrow);
                check(ix >= 0 && w.destroyItem(false, ix, 1) && count(arrow) == 0 &&
                      pr.selectedAmmo == arrow && !loaded(), "destroying last arrow retains empty selection");
                {
                    auto sd = std::make_unique<OfflineSaveData>();
                    auto back = std::make_unique<OfflineSaveData>();
                    sd->active = 0; sd->rosterCount = 1;
                    sd->player = pr; sd->player.used = true; sd->roster[0] = sd->player;
                    const std::string tmp = savePath_ + ".ammotest.empty";
                    std::remove(tmp.c_str()); std::remove((tmp + ".bak").c_str());
                    std::string err;
                    const bool restored = saveOffline(tmp.c_str(), *sd, err) && loadOffline(tmp.c_str(), *back, err);
                    std::remove(tmp.c_str()); std::remove((tmp + ".bak").c_str());
                    check(restored, "empty ammunition selection save round trip");
                    if (restored) {
                        unsigned n = 0;
                        for (int i = 0; i < back->player.bagCount; ++i)
                            if (back->player.bag[i].entry == arrow) n += back->player.bag[i].count;
                        check(back->player.selectedAmmo == arrow && back->roster[0].selectedAmmo == arrow && n == 0,
                              "reload retains selected ammunition with zero stock");
                        pr = back->player;
                        check(!loaded(), "restored empty selection cannot fire");
                        w.addItemToPlayer(arrow, 1, nowMs);
                        check(loaded() == arrow && count(arrow) == 1, "restored selection works after replenishment");
                        w.takeAmmo(*me);
                        check(count(arrow) == 0 && pr.selectedAmmo == arrow, "restored selection retains ID after firing");
                    }
                }
                pr.equipment[17] = gun;
                check(w.selectAmmo(other) == 0, "select other");
                check(!loaded(), "gun rejects arrows");
                check(w.selectAmmo(bullet) == 0, "select bullet");
                check(loaded() == bullet, "gun accepts bullets");
                w.takeAmmo(*me);
                check(count(bullet) == 4, "gun consumes selected bullet");
                pr.equipment[17] = crossbow;
                check(w.needsAmmo(*me) && !loaded(), "crossbow rejects bullets");
                check(w.selectAmmo(other) == 0 && loaded() == other, "crossbow accepts selected arrows");
                w.takeAmmo(*me);
                check(count(other) == 4 && count(bullet) == 4, "crossbow consumes only selected arrows");

                // Save a separate fixture, including two independent roster selections.
                {
                    auto sd = std::make_unique<OfflineSaveData>();
                    auto back = std::make_unique<OfflineSaveData>();
                    sd->active = 0; sd->rosterCount = 2;
                    sd->player = pr; sd->player.used = true;
                    sd->roster[0] = sd->player;
                    sd->roster[1] = sd->player;
                    sd->roster[1].name = "AmmoTest2";
                    sd->roster[1].selectedAmmo = bullet;
                    sd->roster[1].equipment[17] = thrown;
                    sd->roster[1].equipCount[17] = 7;
                    const std::string tmp = savePath_ + ".ammotest";
                    std::remove(tmp.c_str());
                    std::remove((tmp + ".bak").c_str());
                    std::string err;
                    const bool saved = saveOffline(tmp.c_str(), *sd, err);
                    const bool restored = saved && loadOffline(tmp.c_str(), *back, err);
                    std::remove(tmp.c_str());
                    std::remove((tmp + ".bak").c_str());
                    check(restored, "temporary ammunition save round trip");
                    if (restored) {
                        check(back->player.selectedAmmo == other && back->roster[0].selectedAmmo == other,
                              "active ammunition selection survives reload");
                        check(back->roster[1].selectedAmmo == bullet, "independent roster ammunition survives reload");
                        check(back->roster[1].equipment[17] == thrown && back->roster[1].equipCount[17] == 7, "equipped thrown stack survives reload");
                        unsigned remaining = 0;
                        for (int i = 0; i < back->player.bagCount; ++i)
                            if (back->player.bag[i].entry == other) remaining += back->player.bag[i].count;
                        check(remaining == 4, "remaining ammunition quantity survives reload");
                    }
                }
                pr.equipment[17] = wand;
                check(!w.needsAmmo(*me) && w.takeAmmo(*me) == 0, "wand does not consume ammo");
                // Use real stackable thrown weapons and the production transfer/shot paths.
                const auto* tw = data_->item(thrown);
                check(tw->inventoryType == 25 && tw->maxStack > 1, "stackable thrown fixture");
                if (tw->inventoryType == 25 && tw->maxStack > 1) {
                    w.setSkills({45u, 300u | (300u << 16), 46u, 300u | (300u << 16), 176u, 300u | (300u << 16), 226u, 300u | (300u << 16), 228u, 300u | (300u << 16)});
                    pr.equipment[17] = 0; pr.equipCount[17] = 1;
                    pr.bagCount = 1; pr.bag[0] = BagItem();
                    pr.bag[0].entry = thrown; pr.bag[0].count = 3; pr.bag[0].slot = 23;
                    int slots[2];
                    check(w.equipFromBag(0, slots) == 0 && pr.equipCount[17] == 3, "equip thrown stack");
                    check(w.unequipToBag(17) == 0 && count(thrown) == 3 && pr.equipCount[17] == 1, "unequip preserves stack");
                    check(w.equipFromBag(0, slots) == 0 && pr.equipCount[17] == 3, "reequip thrown stack");
                    if (pr.equipment[17] == thrown && pr.equipCount[17] == 3) {
                        pr.bagCount = 1; pr.bag[0] = BagItem();
                        pr.bag[0].entry = thrown; pr.bag[0].count = 2; pr.bag[0].slot = 23;
                        check(w.equipFromBag(0, slots) == 0 && pr.equipCount[17] == 2 && count(thrown) == 3, "swap preserves both stacks");
                        w.recomputeGear();
                        // Self target keeps the shot entirely within the isolated simulation.
                        for (uint32_t id : {2094u, 13099u, 13119u, 23577u}) {
                            w.rangedShot(*me, *me, id, nowMs);
                            check(pr.equipCount[17] == 2, "exempt shot " + std::to_string(id));
                        }
                        w.takeAmmo(*me);
                        check(pr.equipment[17] == thrown && pr.equipCount[17] == 1, "consume one equipped projectile");
                        w.rangedShot(*me, *me, 2764, nowMs);
                        check(!pr.equipment[17] && pr.equipCount[17] == 1, "final thrown projectile removed");
                    }
                }
                // Synthetic fixtures use a private data pack and never change the live save.
                {
                    auto testData = std::make_unique<WorldData>();
                    testData->items.push_back(*data_->item(thrown));
                    testData->items.back().maxStack = 1;
                    testData->itemStats[thrown].maxDurability = 2;
                    testData->items.push_back(*data_->item(bow));
                    testData->items.push_back(*data_->item(arrow));
                    testData->spellInfos = data_->spellInfos;
                    QuestDef q; q.id = 900001; q.reqItem[0] = arrow; q.reqItemCount[0] = 2;
                    testData->quests.push_back(q);
                    w.setData(testData.get());
                    pr.equipment[17] = thrown; pr.equipCount[17] = 1; pr.durLost[17] = 0;
                    w.recomputeGear();
                    if (w.slotDurability(17) == 2) {
                        w.takeAmmo(*me);
                        if (w.slotDurability(17) == 1) {
                            check(pr.equipment[17] == thrown && w.spellState(*me).rangedDmgMax > 0, "durable thrown remains usable after first use");
                            w.takeAmmo(*me);
                            check(w.slotBroken(17) && pr.equipment[17] == thrown && w.slotDurability(17) == 0, "broken thrown remains equipped");
                            check(w.spellState(*me).rangedDmgMax == 0 && w.spellState(*me).rangedAttackMs == 0, "broken thrown clears ranged stats");
                        } else check(false, "durability fixture requires durability enabled");
                    } else check(false, "synthetic durability metadata");
                    pr.equipment[17] = bow; pr.durLost[17] = 0;
                    pr.bagCount = 1; pr.bag[0] = BagItem(); pr.bag[0].entry = arrow; pr.bag[0].count = 2;
                    pr.selectedAmmo = arrow;
                    w.forceQuestForTest(q.id);
                    w.refreshQuestItems();
                    check(w.questComplete(q.id), "ammunition quest initially complete");
                    w.clearEvents();
                    w.takeAmmo(*me);
                    check(!w.questComplete(q.id) && w.questLog().back().items[0] == 1, "consumption reverses quest completion");
                    bool gained = false;
                    for (int i = 0; i < w.eventCount(); ++i) gained |= w.events()[i].type == SimEvent::ItemGained;
                    check(!gained, "quest consumption emits no acquisition");
                    w.setData(data_);
                }
            }
        }
        say("ammotest: " + std::to_string(passed) + " passed, " + std::to_string(failed) + " failed (isolated world)");
    } else if (cmd == "ahtest") {   // docs/AUCTION_HOUSE_DESIGN.md H: the market's checks on a scratch save (offline_ahtest.cpp)
        if (!data_) return;
        unsigned passed = 0, failed = 0;
        const auto auctions0 = save_.auctions.size();
        const uint64_t seed0 = save_.ahSeed;
        const uint32_t money0 = world_.playerProfile().money, left0 = save_.ahRefreshLeftMs, mail0 = (uint32_t)save_.rosterMail[save_.active].size();
        runAhSelfTest(*data_, savePath_, [&](bool ok, const std::string& name) {
            if (ok) ++passed; else ++failed;
            const std::string line = std::string(ok ? "PASS: " : "FAIL: ") + name;
            if (trace) trace("ahtest: " + line);
            if (!ok) say(line);
        });
        const bool untouched = auctions0 == save_.auctions.size() && seed0 == save_.ahSeed && money0 == world_.playerProfile().money &&
                               left0 == save_.ahRefreshLeftMs && mail0 == save_.rosterMail[save_.active].size();
        const std::string summary = "Auction house market audit: " + std::to_string(passed) + " passed, " + std::to_string(failed) + " failed. " +
                                    (untouched ? "Live character, auctions and market unchanged." : "LIVE STATE CHANGED.");
        say(summary);
        if (trace) trace(summary);
    } else if (cmd == "jobtest") {
        const std::string job = tok.size() == 2 ? lower(tok[1]) : "";
        const std::vector<std::string> jobs = jobSuiteNames();
        if (job == "all") {   // every suite in turn (each prints its own summary line)
            for (const std::string& jb : jobs) debugCommand("jobtest " + jb, nowMs);
            return;
        }
        if (std::find(jobs.begin(), jobs.end(), job) == jobs.end()) {
            std::string list;
            for (const std::string& jb : jobs) list += (list.empty() ? "" : "|") + jb;
            say("Usage: .dbg jobtest " + list + "|all");
            return;
        }
        if (job != "riding" && job != "mining") {
            unsigned passed = 0, failed = 0;
            auto check = [&](bool ok, const std::string& name) {
                if (ok) ++passed; else ++failed;
                const std::string line = std::string(ok ? "PASS: " : "FAIL: ") + name;
                if (trace) trace("jobtest " + job + ": " + line);
                if (!ok) say(line);
            };
            const std::string before = world_.playerProfile().name + "|" + std::to_string(world_.playerProfile().money) + "|" +
                                       std::to_string(world_.spellBook().size()) + "|" + std::to_string(world_.playerProfile().bagCount);
            const auto skills0 = world_.skillsBlob();
            runJobSuite(job, nowMs, check);
            const std::string after = world_.playerProfile().name + "|" + std::to_string(world_.playerProfile().money) + "|" +
                                      std::to_string(world_.spellBook().size()) + "|" + std::to_string(world_.playerProfile().bagCount);
            const bool untouched = before == after && skills0 == world_.skillsBlob();
            const std::string summary = jobSuiteTitle(job) + " data and runtime audit: " + std::to_string(passed) + " passed, " +
                std::to_string(failed) + " failed. " + (untouched ? "Live character unchanged." : "LIVE CHARACTER CHANGED.");
            say(summary);
            if (trace) trace(summary);
            return;
        }
        // Read-only first phase: audit the actual converted data without touching the save.
        unsigned passed = 0, failed = 0;
        auto check = [&](bool ok, const std::string& name) {
            if (ok) ++passed; else ++failed;
            const std::string line = std::string(ok ? "PASS: " : "FAIL: ") + name;
            if (trace) trace("jobtest " + job + ": " + line);
            if (!ok) say(line);
        };
        if (job == "mining") {
            const uint32_t ranks[] = {2575, 2576, 3564, 10248};
            const uint16_t requirements[] = {1, 50, 125, 200};
            for (uint32_t rank : ranks) {
                check(data_->spellInfo(rank) != nullptr, "Mining rank spell " + std::to_string(rank));
                bool offered = false;
                for (const auto& trainer : data_->trainers)
                    for (const auto& line : trainer.second.lines) {
                        if (line.spell == rank) offered = true;
                        if (const auto* sp = data_->spellInfo(line.spell))
                            for (int k = 0; k < 3; ++k)
                                if (sp->effect[k] == 36 && sp->triggerSpell[k] == rank) offered = true;
                    }
                check(offered, "trainer offer for Mining rank " + std::to_string(rank));
            }
            for (uint32_t id : {2580u, 2656u, 2657u, 3304u})
                check(data_->spellInfo(id) != nullptr, "Mining ability " + std::to_string(id));
            unsigned deposits = 0;
            for (const GoTemplate& t : data_->goTemplates) {
                if (t.gather != 2) continue;
                ++deposits;
                const std::string tag = "deposit " + std::to_string(t.entry) + " " + t.name;
                check(t.type == 3 && t.data[0] != 0, tag + " is a locked chest");
                auto loot = data_->goLoot.find(t.data[1]);
                check(loot != data_->goLoot.end() && !loot->second.items.empty(), tag + " has a loot table");
                if (loot != data_->goLoot.end())
                    for (const auto& li : loot->second.items)
                        check(data_->item(li.item) != nullptr, tag + " loot item " + std::to_string(li.item) + " exists");
                check(t.data[4] >= 1 && t.data[5] >= t.data[4], tag + " has a valid opens range");
            }
            check(deposits > 0, "mineral deposit templates exported");
            std::unique_ptr<World> sandbox(new World());
            std::unique_ptr<CharacterProfile> fixtureP(new CharacterProfile());   // big: keep it off the Vita's small stack
            CharacterProfile& fixture = *fixtureP;
            fixture.name = "MiningTest"; fixture.race = 1; fixture.cls = 1; fixture.level = 60;
            sandbox->setData(data_);
            sandbox->reset(nowMs, 12345, fixture, {}, false);
            World& w = *sandbox;
            check(w.player() != nullptr, "isolated miner created");
            check(!w.skills().count(186), "fresh character has no Mining");
            for (int i = 0; i < 4; ++i) {
                if (i) w.setSkills({186u | (uint32_t(i * 75) << 16), requirements[i]});
                check(w.learnSpell(ranks[i], true), "learn Mining rank " + std::to_string(i + 1));
                const auto it = w.skills().find(186);
                check(it != w.skills().end() && it->second.value == requirements[i] &&
                      it->second.max == (i + 1) * 75, "Mining skill and cap at rank " + std::to_string(i + 1));
                check(w.knowsWholeSpell(2580) && w.knowsWholeSpell(2656) && w.knowsWholeSpell(2657),
                      "automatic Mining abilities at rank " + std::to_string(i + 1));
            }
            check(!w.knowsWholeSpell(3304), "Smelt Tin requires separate training");
            check(w.professionPointsFree() == 1, "Mining ranks consume one profession slot");
            // Gathering, smelting and persistence: every check runs here, in the isolated world.
            {
                uint32_t t = nowMs + 1000;
                Entity* me = w.player();
                auto settle = [&]() { for (int i = 0; i < 80 && (w.spellState(*me).castSpell || w.spellState(*me).channelSpell); ++i) w.step(t += 100); w.step(t += 100); };
                auto countOf = [&](uint32_t e) { uint32_t n = 0; const auto& pr = w.playerProfile(); for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) n += pr.bag[i].count; return n; };
                auto lootAll = [&](Entity& go) {
                    for (int i = 0; i < go.lootCount; ++i) w.takeLoot(go, i, t);
                    if (go.lootMoney) w.takeLootMoney(go, t);
                    w.gameObjectLooted(go, t);
                };
                auto setMining = [&](uint32_t v, uint32_t mx) { w.setSkills({186u, v | (mx << 16)}); };
                w.learnSpell(2575, true);
                w.addItemToPlayer(2901, 1, t);
                const GoTemplate* ct = data_->gameObject(1731);
                check(ct && ct->gather == 2, "Copper Vein template is a mineral deposit");
                if (ct) {
                    int minOpens = 100, maxOpens = 0, badSkillUps = 0, stuck = 0;
                    for (int trial = 0; trial < 12; ++trial) {
                        setMining(25, 75);   // (from 25 on a Copper attempt never fails: the failure checks are below)
                        Entity* vein = w.summonObject(1731, me->x + 1.5f, me->y, me->z, 0.0f, 3600000, t);
                        if (!vein) { check(false, "a Copper Vein can be placed"); break; }
                        const uint64_t vg = vein->guid;
                        int opens = 0, ups = 0;
                        for (int n = 0; n < 8; ++n) {
                            Entity* cur = w.gameObject(vg);
                            if (!cur || !cur->used) break;
                            const uint16_t before = w.skills().at(186).value;
                            const uint8_t r = w.castSpell(*me, 2575, vg, nullptr, t, false, 0);
                            settle();
                            cur = w.gameObject(vg);
                            if (r != 0 || !cur || !(cur->lootCount || cur->lootMoney)) { ++stuck; break; }
                            ++opens;
                            if (w.skills().at(186).value > before) ++ups;
                            lootAll(*cur);
                        }
                        if (ups > 1) ++badSkillUps;
                        if (const Entity* g = w.gameObject(vg)) if (g->used) ++stuck;
                        minOpens = std::min(minOpens, opens); maxOpens = std::max(maxOpens, opens);
                    }
                    check(stuck == 0, "every Copper Vein opens and is gone after its last open");
                    check(badSkillUps == 0, "at most one Mining skill-up per vein");
                    check(minOpens >= (int)ct->data[4] && maxOpens <= (int)ct->data[5] && maxOpens > 1,
                          "Copper Vein mined " + std::to_string(ct->data[4]) + "-" + std::to_string(ct->data[5]) + " times (saw " +
                          std::to_string(minOpens) + "-" + std::to_string(maxOpens) + ")");
                }
                // lock metadata: every deposit's lock has a known skill; without locks.txt the 1.12 fallback is used, never "skill 1"
                {
                    unsigned known = 0, total = 0, agree = 0, compared = 0;
                    for (const GoTemplate& gt : data_->goTemplates) {
                        if (gt.gather != 2) continue;
                        ++total;
                        const int32_t fb = gatherLockFallback(gt.data[0]);
                        if (fb >= 0) ++known;
                        if (const auto* lk = data_->locks.lock(gt.data[0])) {
                            for (const LockCase& c : *lk)
                                if (c.type == 2 && c.index == 3) { ++compared; if ((int32_t)c.skill == fb) ++agree; else if (trace) trace("jobtest mining: lock " + std::to_string(gt.data[0]) + " locks.txt " + std::to_string(c.skill) + " fallback " + std::to_string(fb)); }
                        }
                    }
                    check(known == total, "every deposit lock has a Mining requirement (" + std::to_string(known) + "/" + std::to_string(total) + ")");
                    check(agree == compared, "locks.txt agrees with the 1.12 fallback (" + std::to_string(agree) + "/" + std::to_string(compared) + ", none means no locks.txt)");
                }
                // required skill (locks.txt, or the fallback): Mithril wants 175
                {
                    setMining(1, 75);
                    Entity* mithril = w.summonObject(2040, me->x + 1.5f, me->y, me->z, 0.0f, 600000, t);
                    check(mithril && w.castSpell(*me, 2575, mithril->guid, nullptr, t, false, 0) == 44, "Mithril Deposit refused at Mining 1 (needs 175)");
                    if (mithril) {
                        setMining(175, 225);
                        const uint8_t r = w.castSpell(*me, 2575, mithril->guid, nullptr, t, false, 0);
                        settle();
                        Entity* m2 = w.gameObject(mithril->guid);
                        check(r == 0, "Mithril Deposit accepted at Mining 175 (cast " + std::to_string(r) + ")");
                        if (m2) { m2->despawnMs = t + 1; w.step(t += 200); }
                    }
                }
                // orange attempts can fail (vMaNGOS CheckCast: req > irand(skill - 25, skill + 37)); a failure takes nothing,
                // teaches nothing and leaves the vein; Mining 300 never fails; 25 above the requirement never fails
                {
                    auto attempts = [&](uint32_t entry, uint16_t value, uint16_t mx, int n, int& fails, int& badFail) {
                        fails = 0; badFail = 0;
                        for (int i = 0; i < n; ++i) {
                            setMining(value, mx);
                            Entity* node = w.summonObject(entry, me->x + 1.5f, me->y, me->z, 0.0f, 600000, t);
                            if (!node) { ++badFail; continue; }
                            const uint64_t g = node->guid;
                            const uint32_t bag0 = w.playerProfile().bagCount;
                            w.clearEvents();
                            const uint8_t r = w.castSpell(*me, 2575, g, nullptr, t, false, 0);
                            settle();
                            bool failed = r == 122;
                            for (int e = 0; e < w.eventCount(); ++e)
                                if (w.events()[e].type == SimEvent::CastFailed && w.events()[e].spell == 2575 && w.events()[e].flags == 122) failed = true;
                            Entity* cur = w.gameObject(g);
                            if (failed) {
                                ++fails;
                                if (!cur || !cur->used || cur->lootCount || w.skills().at(186).value != value || w.playerProfile().bagCount != bag0) ++badFail;
                            }
                            if (cur && cur->used) { cur->despawnMs = t + 1; w.step(t += 200); }
                        }
                    };
                    int fails = 0, bad = 0;
                    attempts(1731, 1, 75, 60, fails, bad);
                    check(fails > 5 && fails < 45, "Copper at Mining 1 sometimes fails (" + std::to_string(fails) + " of 60; about 38% expected)");
                    check(bad == 0, "a failed attempt keeps the vein and gives no ore or skill");
                    attempts(1731, 25, 75, 30, fails, bad);
                    check(fails == 0, "Copper at Mining 25 never fails (" + std::to_string(fails) + ")");
                    attempts(2040, 300, 300, 30, fails, bad);
                    check(fails == 0, "Mithril at Mining 300 never fails (" + std::to_string(fails) + ")");
                }
                // skill-up chance: vMaNGOS halves Mining's chance every 75 points (yellow at 150 vs Iron 125: 75% >> 2 = 18.7%)
                {
                    int ups = 0;
                    for (int i = 0; i < 2000; ++i) { setMining(150, 225); w.gatherSkillGain(186, 125); if (w.skills().at(186).value > 150) ++ups; }
                    check(ups > 280 && ups < 470, "Mining 150 on a yellow vein: " + std::to_string(ups / 20) + "% skill-ups (18.7% expected)");
                    ups = 0;
                    for (int i = 0; i < 1000; ++i) { setMining(30, 75); w.gatherSkillGain(186, 0); if (w.skills().at(186).value > 30) ++ups; }
                    check(ups > 700 && ups < 800, "Mining 30 on a yellow Copper vein: " + std::to_string(ups / 10) + "% skill-ups (75% expected)");
                    ups = 0;
                    for (int i = 0; i < 500; ++i) { setMining(100, 150); w.gatherSkillGain(186, 0); if (w.skills().at(186).value > 100) ++ups; }
                    check(ups == 0, "a grey Copper vein (Mining 100) teaches nothing");
                    setMining(75, 75); w.gatherSkillGain(186, 75);
                    check(w.skills().at(186).value == 75, "no skill-up beyond the rank's cap");
                }
                // interruption: moving or taking damage ends the cast; no ore, no skill, the vein stays
                for (int how = 0; how < 2; ++how) {
                    setMining(25, 75);
                    Entity* vein = w.summonObject(1731, me->x + 1.5f, me->y, me->z, 0.0f, 600000, t);
                    if (!vein) { check(false, "a Copper Vein can be placed"); break; }
                    const uint64_t g = vein->guid;
                    const uint32_t ore0 = countOf(2770);
                    const uint8_t r = w.castSpell(*me, 2575, g, nullptr, t, false, 0);
                    w.step(t += 300);
                    if (how == 0) w.playerMoved(*me, t);
                    else if (Entity* wolf = w.summonCreature(299, me->x + 3.0f, me->y, me->z, 0.0f, 60000, t)) {
                        me->hp = (int32_t)me->maxHp;
                        w.engineDamageForTest(*wolf, *me, 1, 0, 0, t, 0, false);
                        wolf->despawnMs = t + 1;
                    }
                    settle();
                    Entity* cur = w.gameObject(g);
                    check(r == 0 && !w.spellState(*me).castSpell && cur && cur->used && !cur->lootCount && countOf(2770) == ore0 &&
                          w.skills().at(186).value == 25, std::string(how == 0 ? "moving" : "damage") + " interrupts mining: no ore, no skill, the vein stays");
                    if (cur) { cur->despawnMs = t + 1; w.step(t += 200); }
                }
                // partial loot: what is left stays in the vein; opening it again shows the same loot, rolls nothing new,
                // and the vein's next extraction starts only when it is empty
                {
                    setMining(25, 75);
                    Entity* vein = w.summonObject(1731, me->x + 1.5f, me->y, me->z, 0.0f, 600000, t);
                    if (vein) {
                        const uint64_t g = vein->guid;
                        w.castSpell(*me, 2575, g, nullptr, t, false, 0);
                        settle();
                        Entity* cur = w.gameObject(g);
                        bool ok = cur && cur->lootCount > 0;
                        if (ok) {
                            const uint32_t item0 = cur->loot[0].item; const uint16_t cnt0 = cur->loot[0].count;
                            const int slots = cur->lootCount;
                            // close without taking anything, then open again
                            w.gameObjectLooted(*cur, t);
                            const uint8_t r2 = w.castSpell(*me, 2575, g, nullptr, t, false, 0);
                            settle();
                            cur = w.gameObject(g);
                            ok = r2 == 0 && cur && cur->used && cur->lootCount == slots && cur->loot[0].item == item0 && cur->loot[0].count == cnt0 && cur->goUses == 0;
                            check(ok, "closing the loot keeps it; opening again shows the same ore and rolls nothing new");
                            if (cur) {
                                const uint32_t have = countOf(item0);
                                w.takeLoot(*cur, 0, t);
                                check(countOf(item0) == have + cnt0, "the kept ore can still be taken");
                                w.gameObjectLooted(*cur, t);
                                cur = w.gameObject(g);
                                bool rest = false;
                                if (cur) for (int i = 0; i < cur->lootCount; ++i) rest = rest || !cur->loot[i].taken;
                                check(!cur || rest || cur->goUses >= 1 || !cur->used, "an emptied loot window moves the vein to its next extraction");
                            }
                        } else check(false, "a Copper Vein opens for the partial loot check");
                        if ((cur = w.gameObject(g)) && cur->used) { cur->despawnMs = t + 1; w.step(t += 200); }
                    }
                }
                // no Mining Pick: refused, state unchanged
                {
                    Entity* vein = w.summonObject(1731, me->x + 1.5f, me->y, me->z, 0.0f, 600000, t);
                    const uint32_t pick = countOf(2901);
                    w.removePlayerItems(2901, 1);
                    check(vein && w.castSpell(*me, 2575, vein->guid, nullptr, t, false, 0) == 120, "mining without a Mining Pick is refused");
                    if (pick) w.addItemToPlayer(2901, 1, t);
                    if (vein) { vein->despawnMs = t + 1; w.step(t += 200); }
                }
                // smelting
                const SpellInfo* smelt = data_->spellInfo(2657);
                check(smelt && smelt->requiresSpellFocus && smelt->reagent[0] == 2770 && smelt->itemType[0] == 2840, "Smelt Copper wants a forge and Copper Ore and makes Copper Bar");
                setMining(1, 75);
                w.removePlayerItems(2770, countOf(2770)); w.removePlayerItems(2840, countOf(2840));
                w.addItemToPlayer(2770, 1, t);
                check(w.castSpell(*me, 2657, me->guid, nullptr, t, false, 0) == 94, "smelting away from a forge is refused (Requires Forge)");
                check(countOf(2770) == 1 && countOf(2840) == 0, "a refused smelt keeps the ore");
                Entity* forge = w.summonObject(1685, me->x + 1.0f, me->y, me->z, 0.0f, 600000, t);
                check(forge != nullptr, "a forge can be placed");
                const uint16_t v0 = w.skills().at(186).value;
                const uint8_t sr = w.castSpell(*me, 2657, me->guid, nullptr, t, false, 0);
                settle();
                check(sr == 0 && countOf(2770) == 0 && countOf(2840) == 1, "smelting at the forge turns 1 Copper Ore into 1 Copper Bar");
                check(w.skills().at(186).value == v0 + 1, "an orange smelt raises Mining");
                check(w.castSpell(*me, 2657, me->guid, nullptr, t, false, 0) == 92 && countOf(2840) == 1, "smelting without ore is refused and makes nothing");
                // unlearning (CMSG_UNLEARN_SKILL -> SetSkill(186, 0, 0)): the skill, the ranks, the recipes and the automatic
                // abilities go; the profession slot comes back; learning Apprentice again starts at 1/75 with only its own
                {
                    w.learnSpell(2576, true); w.learnSpell(3304, true);
                    setMining(120, 150);
                    w.learnSpell(2366, true);   // (Herb Gathering: another line, kept)
                    const uint32_t slots0 = w.professionPointsFree();
                    check(w.unlearnSkill(186), "Mining can be unlearned");
                    bool anyLeft = false;
                    for (uint32_t id : {2575u, 2576u, 2580u, 2656u, 2657u, 3304u}) anyLeft = anyLeft || w.knowsWholeSpell(id);
                    check(!w.skills().count(186) && !anyLeft, "unlearning removes Mining, its ranks, Smelting, its recipes and Find Minerals");
                    check(w.professionPointsFree() == slots0 + 1, "unlearning frees a primary profession slot");
                    check(w.knowsWholeSpell(2366), "unlearning Mining keeps other lines' spells");
                    check(!w.unlearnSkill(186) && !w.unlearnSkill(762), "a skill not known, or Riding, cannot be unlearned");
                    w.learnSpell(2575, true);
                    const auto it = w.skills().find(186);
                    check(it != w.skills().end() && it->second.value == 1 && it->second.max == 75 && !w.knowsWholeSpell(2576) &&
                          !w.knowsWholeSpell(3304) && w.knowsWholeSpell(2580) && w.knowsWholeSpell(2657),
                          "relearning Apprentice Mining starts at 1/75 with only its own abilities");
                }
                // persistence: the save file round trip keeps skills, spells and items
                w.learnSpell(2576, true);
                setMining(77, 150);
                std::unique_ptr<OfflineSaveData> sdp(new OfflineSaveData()), backp(new OfflineSaveData());   // large: off the Vita's small stack
                OfflineSaveData& sd = *sdp;
                OfflineSaveData& back = *backp;
                sd.active = 0;
                sd.player = w.playerProfile();
                sd.roster[0] = sd.player;
                sd.rosterBook[0] = w.spellBook();
                sd.rosterSkills[0] = w.skillsBlob();
                const std::string tmp = savePath_ + ".jobtest";
                std::string serr;
                const bool saved = saveOffline(tmp.c_str(), sd, serr), loaded = saved && loadOffline(tmp.c_str(), back, serr);
                std::remove(tmp.c_str());
                check(saved && loaded, "Mining character writes and reads a save file");
                if (saved && loaded) {
                    sandbox.reset();   // one extra World in memory at a time
                    std::unique_ptr<World> again(new World());
                    again->setData(data_);
                    again->reset(t, 12345, back.roster[0], {}, false);
                    again->setSpellBook(back.rosterBook[0]);
                    again->setSkills(back.rosterSkills[0]);
                    const auto it = again->skills().find(186);
                    check(it != again->skills().end() && it->second.value == 77 && it->second.max == 150, "Mining skill and rank survive save and reload");
                    check(again->knowsWholeSpell(2575) && again->knowsWholeSpell(2576) && again->knowsWholeSpell(2580) && again->knowsWholeSpell(2657), "Mining spells survive save and reload");
                    uint32_t bars = 0; const auto& pr = again->playerProfile();
                    for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 2840) bars += pr.bag[i].count;
                    check(bars == 1, "smelted Copper Bar survives save and reload");
                }
            }
            const std::string summary = "Mining data and runtime audit: " + std::to_string(passed) + " passed, " +
                std::to_string(failed) + " failed. Live character unchanged.";
            say(summary);
            if (trace) trace(summary);
            return;
        }
        // Validate both unified Riding ranks for every playable race in this data pack.
        for (unsigned race = 1; race <= 8; ++race) {
            bool apprentice = false, journeyman = false;
            for (const auto& trainer : data_->trainers) {
                if (trainer.second.type != 1 || trainer.second.race != race) continue;
                for (const auto& offer : trainer.second.lines) {
                    if (offer.spell == 33389 && offer.cost == 900000 && offer.reqLevel == 40)
                        apprentice = true;
                    if (offer.spell == 33392 && offer.cost == 9000000 && offer.reqLevel == 60)
                        journeyman = true;
                }
            }
            check(apprentice, "race " + std::to_string(race) + " apprentice trainer offer");
            check(journeyman, "race " + std::to_string(race) + " journeyman trainer offer");
        }
        unsigned offers = 0;
        for (const auto& vendor : data_->vendors) {
            for (const auto& goods : vendor.second) {
                const auto* stats = data_->itemStat(goods.item);
                if (!stats) continue;
                bool mount = false;
                for (const auto& itemSpell : stats->spells) {
                    const auto* spell = data_->spellInfo(itemSpell.spell);
                    if (!spell) continue;
                    for (int k = 0; k < 3; ++k)
                        if (spell->effect[k] == 6 && spell->aura[k] == 78) mount = true;
                }
                if (!mount) continue;
                ++offers;
                check(data_->item(goods.item) && goods.buyCount == 1,
                      "vendor " + std::to_string(vendor.first) + " mount " + std::to_string(goods.item));
            }
        }
        check(offers > 0, "mount vendor catalog exists");
        for (uint32_t id : {13819u, 23214u, 5784u, 23161u, 1604u})
            check(data_->spellInfo(id) != nullptr, "spell " + std::to_string(id) + " exists");
        // Separate heap-allocated world: never change the live character or save.
        {
            std::unique_ptr<World> sandbox(new World());
            std::unique_ptr<CharacterProfile> fixtureP(new CharacterProfile());   // big: keep it off the Vita's small stack
            CharacterProfile& fixture = *fixtureP;
            fixture.name = "RidingTest";
            fixture.race = 1; fixture.cls = 1; fixture.level = 60;
            fixture.money = 2000000;
            sandbox->setData(data_);
            sandbox->reset(nowMs, 12345, fixture, {}, false);
            World& w = *sandbox;
            Entity* rider = w.player();
            if (rider) {
                w.recalcStats(*rider);
                w.setIndoorState(false);
                w.setSkills({});
                check(!w.itemUseRequirement(5655).empty(), "untrained mount rejected");
                w.setSkills({762u | (75u << 16), 75u});
                check(w.itemUseRequirement(5655).empty(), "normal mount with Apprentice Riding");
                check(!w.itemUseRequirement(18777).empty(), "epic mount rejected with Apprentice Riding");
                w.setSkills({762u | (150u << 16), 150u});
                check(w.itemUseRequirement(18777).empty(), "epic mount with Journeyman Riding");
                const auto* item = data_->item(18777);
                if (item) {
                    int why = 0;
                    rider->money = item->buyPrice - 1;
                    check(!w.buyItem(18777, 1, item->buyPrice, nowMs, &why) && why == 1 &&
                          rider->money == item->buyPrice - 1, "unaffordable purchase rejected");
                    rider->money = item->buyPrice;
                    check(w.buyItem(18777, 1, item->buyPrice, nowMs, &why) && rider->money == 0,
                          "epic mount purchase charges correct amount");
                    int index = -1;
                    for (int i = 0; i < w.playerProfile().bagCount; ++i)
                        if (w.playerProfile().bag[i].entry == 18777) index = i;
                    check(index >= 0, "purchased mount in inventory");
                    if (index >= 0) {
                        const auto result = w.useItem(index, rider->guid, nowMs);
                        for (uint32_t dt = 50; dt <= 5000; dt += 50) w.step(nowMs + dt);
                        check(result == 0 && w.mountDisplay(), "epic mount summons");
                        check(std::abs(w.spellState(*rider).speedMult - 2.0f) < 0.01f, "epic mount speed");
                        if (w.mountDisplay()) {
                            const auto* daze = data_->spellInfo(1604);
                            if (daze) {
                                bool applied = false;
                                for (int k = 0; k < 3; ++k)
                                    if (daze->effect[k] == 6 && daze->aura[k] == 33) {
                                        w.addEngineAura(*rider, *rider, *daze, k, daze->basePoints[k] + 1, nowMs + 5000);
                                        applied = true;
                                    }
                                check(applied && w.mountDisplay() && w.spellState(*rider).speedMult < 2.0f,
                                      "Daze slows mounted rider");
                                w.removeSpellAura(*rider, 1604, 0);
                                check(std::abs(w.spellState(*rider).speedMult - 2.0f) < 0.01f,
                                      "Daze removal restores mounted speed");
                            }
                        }
                        w.dismount(*rider, nowMs + 5000);
                        check(!w.mountDisplay() && std::abs(w.spellState(*rider).speedMult - 1.0f) < 0.01f,
                              "dismount restores speed");
                        uint32_t mountSpell = 0;
                        if (const auto* stats = data_->itemStat(18777))
                            for (const auto& itemSpell : stats->spells)
                                if (const auto* si = data_->spellInfo(itemSpell.spell))
                                    for (int k = 0; k < 3; ++k)
                                        if (si->effect[k] == 6 && si->aura[k] == 78) mountSpell = si->id;
                        check(mountSpell != 0, "epic mount spell resolved");
                        if (mountSpell) {
                            w.learnSpell(mountSpell, true);
                            for (uint32_t dt = 5050; dt <= 11000; dt += 50) w.step(nowMs + dt);
                            rider->victim = 0x12345678;
                            const auto denied = w.castSpell(*rider, mountSpell, rider->guid, nullptr, nowMs + 11000, false, 0);
                            rider->victim = 0;
                            check(denied == 255 && !w.mountDisplay(), "combat mounting rejected");
                            w.setIndoorState(true);
                            const auto indoor = w.castSpell(*rider, mountSpell, rider->guid, nullptr, nowMs + 11000, false, 0);
                            check(indoor == 85 && !w.mountDisplay(), "indoor mounting rejected");
                            w.setIndoorState(false);
                        }
                    }
                } else check(false, "epic mount template exists");
            } else check(false, "isolated rider created");
        }
        const std::string summary = "Riding data and runtime audit: " + std::to_string(passed) + " passed, " +
            std::to_string(failed) + " failed. Live character unchanged.";
        say(summary);
        if (trace) trace(summary);
    } else if (cmd == "pos") {
        snprintf(b, sizeof b, "map %u  x %.1f y %.1f z %.1f o %.2f  level %u", (unsigned)mapId_, p->x, p->y, p->z, p->o, (unsigned)p->level);
        say(b);
    } else if ((cmd == "tele" && tok.size() == 1) || cmd == "places") {   // the list of places: the client shows it as a scrollable list
        Writer w;
        w.u16((uint16_t)(sizeof kPlaces / sizeof *kPlaces));
        for (const Place& q : kPlaces) { for (const char* c = q.name; *c; ++c) w.u8((uint8_t)*c); w.u8(0); }
        send(0x7F0, w.b);
    } else if (cmd == "tele" && tok.size() >= 2 && !(tok.size() >= 4 && (std::isdigit((unsigned char)tok[1][0]) || tok[1][0] == '-'))) {   // a named place ("booty bay", "Booty-Bay", "booty" all work)
        std::string want;
        for (size_t i = 1; i < tok.size(); ++i) for (char c : tok[i]) if (std::isalnum((unsigned char)c)) want += (char)std::tolower((unsigned char)c);
        const Place* pl = nullptr;
        for (const Place& q : kPlaces) if (want == q.name) pl = &q;
        if (!pl) for (const Place& q : kPlaces) if (std::string(q.name).find(want) == 0) { pl = &q; break; }
        if (!pl) for (const Place& q : kPlaces) if (std::string(q.name).find(want) != std::string::npos) { pl = &q; break; }
        if (!pl) {   // not found: the list opens instead
            say("no place called '" + rest(1) + "': pick one from the list");
            Writer w;
            w.u16((uint16_t)(sizeof kPlaces / sizeof *kPlaces));
            for (const Place& q : kPlaces) { for (const char* c = q.name; *c; ++c) w.u8((uint8_t)*c); w.u8(0); }
            send(0x7F0, w.b);
            return;
        }
        transferTo(pl->map, pl->x, pl->y, pl->z, p->o, nowMs, 0, nullptr);
        say(std::string("at ") + pl->name);
    } else if (cmd == "questobj") {   // the quest-object test: objects of every type that a quest uses, with their quests in the log, in a ring around you
        // `.dbg questobj [type] [per type]`: the quest objects (a quest's use-object objective, a quest chest's data8, a goober's
        // data1), a few of each game object type spread over the list (goobers 10, chests 3, buttons 1, texts 9, spell casters 22,
        // rituals 18, doors 0 ...); `.dbg questobj 10 8` = eight goobers. At most 16 quests go into the log.
        const int onlyType = tok.size() >= 2 ? atoi(tok[1].c_str()) : -1;
        const int per = tok.size() >= 3 ? std::clamp(atoi(tok[2].c_str()), 1, 16) : 3;
        std::unordered_map<uint32_t, std::vector<uint32_t>> byGo;   // object entry -> the quests that use it
        for (const QuestDef& q : data_->quests)
            for (int k = 0; k < 4; ++k)
                if ((q.killEntry[(size_t)k] & 0x80000000u) && q.killCount[(size_t)k]) byGo[q.killEntry[(size_t)k] & 0x7FFFFFFFu].push_back(q.id);
        std::map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> cand;   // type -> (object, quest)
        for (const GoTemplate& g : data_->goTemplates) {
            if (onlyType >= 0 && (int)g.type != onlyType) continue;
            // the quest the object itself asks for (a goober's data1, a chest's data8) first: without it in the log using it fails
            uint32_t quest = 0;
            if (g.type == 3 && g.data[8] && data_->quest(g.data[8])) quest = g.data[8];
            else if (g.type == 10 && g.data[1] && data_->quest(g.data[1])) quest = g.data[1];
            else if (auto it = byGo.find(g.entry); it != byGo.end() && !(g.type == 10 && g.data[1]) && !(g.type == 3 && g.data[8])) quest = it->second.front();
            if (quest && data_->quest(quest)) cand[g.type].push_back({g.entry, quest});
        }
        std::vector<std::pair<uint32_t, uint32_t>> picks;
        std::vector<uint32_t> usedQuests;
        for (auto& [type, v] : cand) {
            const size_t n = std::min<size_t>((size_t)per, v.size());
            for (size_t i = 0; i < n; ++i) {
                const auto& c = v[(i * v.size()) / n];   // spread over the list: the obscure ones too
                if (std::find(usedQuests.begin(), usedQuests.end(), c.second) != usedQuests.end() || usedQuests.size() >= 16) continue;
                usedQuests.push_back(c.second);
                picks.push_back(c);
            }
        }
        int made = 0;
        for (size_t i = 0; i < picks.size(); ++i) {
            uint8_t why = 0;
            world_.acceptQuest(picks[i].second, nowMs, &why, true);
            const float ang = p->o + 3.14159f * 0.5f + (float)i * 6.28318f / (float)std::max<size_t>(picks.size(), 1);
            const float d = 5.0f + 2.0f * (float)(i % 3);
            const float x = p->x + std::cos(ang) * d, y = p->y + std::sin(ang) * d;
            if (world_.summonObject(picks[i].first, x, y, p->z, ang + 3.14159f, 1800000, nowMs)) {
                ++made;
                const GoTemplate* g = data_->gameObject(picks[i].first);
                const QuestDef* q = data_->quest(picks[i].second);
                snprintf(b, sizeof b, "type %u: %s (object %u), quest %u %s", g ? (unsigned)g->type : 0u, g ? g->name.c_str() : "?", (unsigned)picks[i].first,
                         (unsigned)picks[i].second, q ? q->title.c_str() : "");
                say(b);
            }
        }
        sendQuestLog();
        snprintf(b, sizeof b, "%d quest objects placed around you (30 minutes), their %d quests are in the log: use them with the interact button", made, (int)usedQuests.size());
        say(b);
    } else if (cmd == "questobj2") {   // `.dbg questobj2 [quest id | part of its title]`: one quest's objects around you (default Milly's Harvest)
        const std::string want = tok.size() >= 2 ? lower(rest(1)) : std::string("milly's harvest");
        const QuestDef* q = nullptr;
        if (isNumber(want)) q = data_->quest((uint32_t)atoi(want.c_str()));
        else {
            size_t bestLen = 1u << 30;
            for (const QuestDef& d : data_->quests) {
                const std::string n = lower(d.title);
                if (n.find(want) == std::string::npos || n.size() >= bestLen) continue;
                q = &d; bestLen = n.size();
                if (n == want) break;
            }
        }
        if (!q) { say("no such quest"); return; }
        uint8_t why = 0;
        world_.acceptQuest(q->id, nowMs, &why, true);
        int made = 0;
        for (int k = 0; k < 4; ++k) {
            if (!(q->killEntry[(size_t)k] & 0x80000000u) || !q->killCount[(size_t)k]) continue;
            const uint32_t go = q->killEntry[(size_t)k] & 0x7FFFFFFFu;
            const GoTemplate* g = data_->gameObject(go);
            const int n = std::clamp((int)q->killCount[(size_t)k] + 1, 1, 12);   // (one more than the quest needs)
            for (int i = 0; i < n; ++i) {
                const float ang = p->o + 3.14159f * 0.5f + (float)made * 6.28318f / 8.0f;
                const float d = 5.0f + 2.0f * (float)(made % 3);
                if (world_.summonObject(go, p->x + std::cos(ang) * d, p->y + std::sin(ang) * d, p->z, ang + 3.14159f, 1800000, nowMs)) ++made;
            }
            snprintf(b, sizeof b, "object %u: %s (type %d)", (unsigned)go, g ? g->name.c_str() : "?", g ? (int)g->type : -1);
            say(b);
        }
        // an item objective: the chests whose loot holds the item (Milly's Harvest: the grape bushes)
        for (int k = 0; k < 4; ++k) {
            if (!q->reqItem[(size_t)k]) continue;
            int sources = 0;
            for (const GoTemplate& g : data_->goTemplates) {
                if (!g.data[1] || sources >= 2) continue;
                bool has = false;
                if (auto lt = data_->goLoot.find(g.data[1]); lt != data_->goLoot.end())
                    for (const LootItem& li : lt->second.items) if (li.item == q->reqItem[(size_t)k]) has = true;
                if (auto qt = data_->goQuestLoot.find(g.data[1]); qt != data_->goQuestLoot.end())   // (loot only a quest in the log asks for)
                    for (const LootItem& li : qt->second) if (li.item == q->reqItem[(size_t)k]) has = true;
                if (!has) continue;
                ++sources;
                for (int i = 0; i < std::clamp((int)q->reqItemCount[(size_t)k] + 1, 2, 6); ++i) {
                    const float ang = p->o + 3.14159f * 0.5f + (float)made * 6.28318f / 8.0f;
                    const float d = 5.0f + 2.0f * (float)(made % 3);
                    if (world_.summonObject(g.entry, p->x + std::cos(ang) * d, p->y + std::sin(ang) * d, p->z, ang + 3.14159f, 1800000, nowMs)) ++made;
                }
                snprintf(b, sizeof b, "object %u: %s (chest) holds quest item %u", (unsigned)g.entry, g.name.c_str(), (unsigned)q->reqItem[(size_t)k]);
                say(b);
            }
        }
        sendQuestLog();
        snprintf(b, sizeof b, "quest %u %s is in the log; %d of its objects placed around you (30 minutes)%s", (unsigned)q->id, q->title.c_str(), made,
                 made ? "" : " (no use-object or chest objective)");
        say(b);
    } else if (cmd == "speed") {
        dbgSpeed_ = tok.size() >= 2 ? std::clamp((float)atof(tok[1].c_str()), 1.0f, 30.0f) : 1.0f;
        snprintf(b, sizeof b, "run speed x%.1f (.dbg speed 1 is normal)", dbgSpeed_);
        say(b);
    } else if (cmd == "fly" || cmd == "noclip") {
        say("(fly / noclip are switched in the client: .dbg fly = fly (walls stop you, jump = up, look down + forward = down); .dbg noclip = fly through everything)");
    } else if (cmd == "tele" && tok.size() >= 4) {
        const float x = (float)atof(tok[1].c_str()), y = (float)atof(tok[2].c_str()), z = (float)atof(tok[3].c_str());
        const uint32_t map = tok.size() >= 5 ? (uint32_t)atoi(tok[4].c_str()) : mapId_;
        transferTo(map, x, y, z, p->o, nowMs, 0, nullptr);
        say("teleported");
    } else if (cmd == "goto" && tok.size() >= 2) {
        const std::string want = lower(rest(1));
        const Spawn* best = nullptr;
        size_t bestLen = 1u << 30;
        for (const Spawn& s : data_->spawns) {
            if (s.hidden) continue;
            const CreatureTemplate* c = data_->creature(s.entry);
            if (!c) continue;
            const std::string n = lower(c->name);
            if (n.find(want) == std::string::npos) continue;
            if (n.size() < bestLen) { best = &s; bestLen = n.size(); if (n == want) break; }
        }
        if (!best) { say("no creature named like that"); return; }
        const uint32_t map = best->map == 0xFFFF ? data_->mapId : best->map;
        transferTo(map, best->x + 2.0f, best->y, best->z + 1.0f, p->o, nowMs, 0, nullptr);
        say("at " + data_->creature(best->entry)->name);
    } else if (cmd == "level" && tok.size() >= 2) {
        const int target = std::clamp(atoi(tok[1].c_str()), 1, 60);
        int guard = 0;
        while (p->level < (uint32_t)target && guard++ < 70) world_.addXp(*p, p->nextLevelXp > p->levelXp ? p->nextLevelXp - p->levelXp : 1, nowMs);
        sendSelfFields();
        snprintf(b, sizeof b, "level %u", (unsigned)p->level);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "money" && tok.size() >= 2) {
        world_.addMoneyToPlayer((uint32_t)std::max(0, atoi(tok[1].c_str())) * 10000u, nowMs);
        sendSelfFields();
        say("money added (gold)");
    } else if (cmd == "item" && tok.size() >= 2) {
        uint32_t entry = 0;
        size_t used = 2;
        if (isNumber(tok[1])) entry = (uint32_t)atoi(tok[1].c_str());
        else {
            size_t last = tok.size();
            if (last > 2 && isNumber(tok.back())) --last;
            std::string want;
            for (size_t i = 1; i < last; ++i) want += (want.empty() ? "" : " ") + lower(tok[i]);
            size_t bestLen = 1u << 30;
            for (const ItemTemplate& it : data_->items) {
                const std::string n = lower(it.name);
                if (n.find(want) == std::string::npos || n.size() >= bestLen) continue;
                entry = it.entry; bestLen = n.size();
                if (n == want) break;
            }
            used = last;
        }
        const ItemTemplate* it = entry ? data_->item(entry) : nullptr;
        if (!it) { say("no such item"); return; }
        const uint16_t n = used < tok.size() && isNumber(tok[used]) ? (uint16_t)std::max(1, atoi(tok[used].c_str())) : (tok.size() > 2 && isNumber(tok.back()) && !isNumber(tok[1]) ? (uint16_t)std::max(1, atoi(tok.back().c_str())) : 1);
        world_.addItemToPlayer(entry, n, nowMs);
        snprintf(b, sizeof b, "%u x %s (%u)", (unsigned)n, it->name.c_str(), (unsigned)entry);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "learn" && tok.size() >= 2) {
        const uint32_t id = (uint32_t)atoi(tok[1].c_str());
        const SpellInfo* s = data_->spellInfo(id);
        if (!s) { say("no such spell"); return; }
        if (world_.learnSpell(id, true)) { Writer w; w.u32(id); send(0x12B, w.b); }
        sendSelfFields();
        say("learned " + s->name + (s->rank.empty() ? "" : " (" + s->rank + ")"));
        saveSoon_ = true;
    } else if (cmd == "learnall") {
        const uint8_t cls = world_.profileOf(*p).cls;
        int learnedCount = 0;
        for (bool again = true; again;) {   // (ranks and chains: a pass can open the next one)
            again = false;
            for (const auto& [npc, t] : data_->trainers) {
                if (t.type != 0 || t.cls != cls || t.lines.empty()) continue;
                for (const TrainerLine& l : t.lines) {
                    uint32_t learned = 0;
                    if (trainerState(l, &learned) != 0 || !learned) continue;
                    if (world_.learnSpell(learned, false)) { Writer w; w.u32(learned); send(0x12B, w.b); ++learnedCount; again = true; }
                }
            }
        }
        sendSelfFields();
        snprintf(b, sizeof b, "learned %d spells (the class trainers' lines for level %u)", learnedCount, (unsigned)p->level);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "cd") {
        world_.resetCooldownsForTest(*p);
        say("cooldowns cleared (the client's bar updates on the next cast)");
    } else if (cmd == "heal") {
        p->hp = (int32_t)p->maxHp;
        if (p->powerType != 1) p->power = (int32_t)p->maxPower;
        sendSelfFields();
        say("full health and power");
    } else if (cmd == "god" && tok.size() >= 2 && lower(tok[1]) == "hold") {   // the profiler's run: nothing can hurt you until it lets go
        if (!godHold_) { heldMap_ = mapId_; heldPos_[0] = p->x; heldPos_[1] = p->y; heldPos_[2] = p->z; }
        godHold_ = true;
        world_.setPlayerInvulnerable(true);
        if (p->alive()) p->hp = (int32_t)p->maxHp;
        sendSelfFields();
    } else if (cmd == "god" && tok.size() >= 2 && lower(tok[1]) == "release") {   // back where it began (not into the guards of the last city)
        if (!godHold_) return;
        transferTo(heldMap_, heldPos_[0], heldPos_[1], heldPos_[2], p->o, nowMs, 0, nullptr);
        godHold_ = false;
        world_.setPlayerInvulnerable(godMode_);
        say(godMode_ ? "back where you were (god mode stays on)" : "back where you were, god mode off again");
    } else if (cmd == "god") {
        godMode_ = !godMode_;
        world_.setPlayerInvulnerable(godMode_);
        if (godMode_) p->hp = (int32_t)p->maxHp;
        sendSelfFields();
        say(godMode_ ? "god mode on (all damage prevented)" : "god mode off");
    } else if (cmd == "skill") {   // every skill you have to its maximum (the weapon, defense and class lines of your level)
        world_.dbgMaxSkills();
        sendSelfFields();
        say("skills at their maximum");
    } else if (cmd == "rep" && tok.size() >= 2) {   // .dbg rep <faction id> [amount]: default exalted
        const uint32_t f = (uint32_t)atoi(tok[1].c_str());
        const int32_t amt = tok.size() >= 3 ? atoi(tok[2].c_str()) : 42000;
        world_.modifyReputation(f, amt, true);
        snprintf(b, sizeof b, "faction %u: standing %d (rank %d)", f, (int)world_.reputationOf(f), (int)world_.repRank(f));
        say(b);
        saveSoon_ = true;
    } else if (cmd == "mount") {   // the race's basic mount and the riding skill
        const uint8_t race = world_.profileOf(*p).race;
        const bool horde = race == 2 || race == 5 || race == 6 || race == 8;
        const uint32_t spell = horde ? (race == 2 ? 580 : race == 5 ? 8980 : race == 6 ? 18990 : 8395) : (race == 1 ? 458 : race == 3 ? 6899 : race == 4 ? 8394 : 10793);
        world_.dbgSetSkill(762, 75, 75);
        if (world_.learnSpell(33388, true)) { Writer w; w.u32(33388); send(0x12B, w.b); }   // Apprentice Riding
        if (data_->spellInfo(spell) && world_.learnSpell(spell, true)) { Writer w; w.u32(spell); send(0x12B, w.b); }
        sendSelfFields();
        say("riding skill 75 and the mount spell (" + std::to_string(spell) + ")");
        saveSoon_ = true;
    } else if (cmd == "fall") {   // .dbg fall <yards>: the damage of that fall
        const float y = tok.size() >= 2 ? (float)atof(tok[1].c_str()) : 30.0f;
        const int32_t before = p->hp;
        const bool hurt = world_.fallDamage(y, nowMs);
        snprintf(b, sizeof b, "fall of %.0f yd: %s (%d hp)", y, hurt ? "damage" : "none", (int)(before - p->hp));
        say(b);
    } else if (cmd == "home") {   // the hearthstone's bind point, without the spell
        const World::BindPoint& bp = world_.bind;
        if (!bp.set) { say("no bind point yet"); return; }
        transferTo(bp.map, bp.x, bp.y, bp.z, p->o, nowMs, 0, nullptr);
        say("at the bind point");
    } else if (cmd == "kit") {   // bags, food, water, potions and the reagents of every spell in the book
        auto give = [&](const char* name, int n) {
            size_t bestLen = 1u << 30; uint32_t entry = 0;
            const std::string want = lower(name);
            for (const ItemTemplate& it : data_->items) {
                const std::string nm = lower(it.name);
                if (nm.find(want) == std::string::npos || nm.size() >= bestLen) continue;
                entry = it.entry; bestLen = nm.size();
                if (nm == want) break;
            }
            if (entry) world_.addItemToPlayer(entry, (uint16_t)n, nowMs);
            return entry != 0;
        };
        for (int i = 0; i < 4; ++i) give("Bottomless Bag", 1);
        give("Refreshing Spring Water", 20); give("Tough Jerky", 20); give("Major Healing Potion", 5); give("Major Mana Potion", 5);
        int reag = 0;
        for (uint32_t id : world_.spellBook()) {
            const SpellInfo* s = data_->spellInfo(id);
            if (!s) continue;
            for (int k = 0; k < 8; ++k)
                if (s->reagent[k] && data_->item(s->reagent[k])) { world_.addItemToPlayer(s->reagent[k], (uint16_t)std::min<uint32_t>(20, std::max<uint32_t>(1, s->reagentCount[k] * 10)), nowMs); ++reag; }
        }
        sendSelfFields();
        snprintf(b, sizeof b, "kit: 4 bags, food, water, potions, %d reagent stacks for your spells", reag);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "spellname" && tok.size() >= 2) {
        const SpellInfo* s = data_->spellInfo((uint32_t)atoi(tok[1].c_str()));
        say(s ? s->name + (s->rank.empty() ? "" : " (" + s->rank + ")") : std::string("no such spell"));
    } else {
        say("unknown command - .dbg help");
    }
}

}  // namespace offline
}  // namespace w3n
