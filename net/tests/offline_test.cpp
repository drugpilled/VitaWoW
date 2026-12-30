// offline_test — automated PC acceptance tests for the offline world core.
//
// The test plugs the new OfflineSession into the *existing* GameSession through WorldClient's
// offline packet sink, so every SMSG is parsed by the same code the 3DS runs. It checks:
//   1. the .w3do data model and the built-in sample,
//   2. offline login: character list, world entry, party list, spell book, inventory,
//   3. one complete authoritative fight (attack, damage, death, XP, loot),
//   4. four bots following and winning a multi-enemy encounter (deterministic),
//   5. save / load / backup recovery,
//   6. the INT8 model loader and (when generated) bit-exact inference vectors,
//   7. the neural policy with the legal-action mask and deterministic fallback.
//
// Usage: offline_test [nn_golden.txt]
#include <malloc.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>

#include "../game.hpp"
#include "../../common/w3d_character.h"
#include "../offline/offline_data.hpp"
#include "../offline/offline_nn.hpp"
#include "../offline/offline_server.hpp"
#include "../offline/offline_bots.hpp"

using namespace w3n;
using namespace w3n::offline;

static int g_ok = 0, g_fail = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace {

struct Harness {
    OfflineSession session;
    WorldClient wc;
    GameSession gs;
    uint32_t now = 10000;
    uint32_t monsterMoves = 0, playerMoves = 0;
    std::vector<Bytes> dialoguePackets;
    bool receivedDialogue(const char* line) const {
        if (!line) return false;
        for (const auto& packet : dialoguePackets) {
            const std::string bytes(packet.begin(), packet.end());
            if (bytes.find(std::string(line) + '\0') != std::string::npos) return true;
        }
        return false;
    }

    bool start(const WorldData& data, const char* savePath, std::string& err) {
        session.setup(&data, savePath);
        if (!session.open(err)) return false;
        if (session.characters().empty()) { err = "no characters"; return false; }
        const uint64_t guid = session.characters()[0].guid;
        float pos[3] = {0, 0, 0};
        float o = 0;
        if (!session.enterWorld(guid, now, pos, &o)) { err = "enterWorld failed"; return false; }
        wc.packetSink = [this](uint16_t op, const Bytes& b) { session.onClientPacket(op, b, now); };
        session.setSink([this](uint16_t op, const Bytes& b) {
            if (op == 0x096 && !b.empty() && b[0] == 0x0B) dialoguePackets.push_back(b);
            if (op == 0x0DD) ++monsterMoves;
            if (op == 0x0DA || op == 0x0EE) ++playerMoves;
            gs.handle(op, b, now);
        });
        wc.beginOffline(guid, session.characters(), data.mapId, pos, o);
        gs.attach(wc, now);
        gs.spellNames.load("missing-spells.txt");   // keeps the built-in names for the chat lines
        return true;
    }
    void tick(uint32_t ms = 16) {
        now += ms;
        session.update(now);
        gs.update(now);
    }
    void run(uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 16) tick(16);
    }
    // Keep the client-side mover (which decides melee range) on the server's position after a
    // scripted teleport. In the real game the server answers the movement packet instead.
    void syncMover() {
        const Entity* p = session.world().player();
        if (p) gs.mover.reset(p->x, p->y, p->z, p->o, now);
    }
};

Entity* firstCreature(World& w, uint32_t entry) {
    for (int i = 0; i < kMaxEntities; ++i) {
        Entity* e = w.byIndex(i);
        if (e && e->used && e->objType == 3 && e->entry == entry) return e;
    }
    return nullptr;
}

void teleportNextTo(World& w, Entity& target, float dist) {
    Entity* p = w.player();
    if (!p) return;
    const float a = 2.2f;
    w.setPosition(*p, target.x + std::cos(a) * dist, target.y + std::sin(a) * dist, target.z, 0.0f);
    p->o = std::atan2(target.y - p->y, target.x - p->x);   // face the target
}

bool fileExists(const char* p) {
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

void writeFile(const char* p, const char* text) {
    FILE* f = fopen(p, "wb");
    if (!f) return;
    fwrite(text, 1, std::strlen(text), f);
    fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
    const char* golden = argc > 1 ? argv[1] : nullptr;
    const char* savePath = "offline_test_save.w3d";
    remove(savePath);
    remove("offline_test_save.w3d.bak"); remove("offline_test_save.w3d.bak2"); remove("offline_test_save.w3d.bak3"); remove("offline_test_save.w3d.session-bak");
    remove("offline_test_save.w3d.tmp");

    // Verbatim mercenary dialogue catalog: all events and Vanilla races.
    const unsigned expectedPools[] = {5, 1, 1, 5, 5, 5, 4, 4, 3, 3, 1, 1, 5, 1, 1, 2, 3, 3, 1, 1, 1, 3, 1, 1, 1, 1, 3, 2, 2, 2, 2, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
    static_assert(sizeof(expectedPools)/sizeof(expectedPools[0]) == static_cast<unsigned>(CompanionDialogue::Count), "pool coverage");
    unsigned dialogueTotal = 0;
    for (unsigned event = 0; event < static_cast<unsigned>(CompanionDialogue::Count); ++event) {
        const auto kind = static_cast<CompanionDialogue>(event);
        for (uint8_t race = 1; race <= 8; ++race) {
            CHECK(companionDialogueVariantCount(kind, race) == expectedPools[event], "dialogue pool %u race %u", event, race);
            for (unsigned variant = 0; variant < expectedPools[event]; ++variant) {
                const char* line = companionDialogue(kind, race, variant);
                CHECK(line && *line, "dialogue event %u race %u variant %u", event, race, variant);
                if (line && *line) ++dialogueTotal;
            }
            CHECK(!companionDialogue(kind, race, expectedPools[event]), "dialogue pool boundary");
        }
    }
    CHECK(dialogueOpposingFaction(3, 4) && dialogueOpposingFaction(5, 2), "opposing faction both directions");
    CHECK(!dialogueOpposingFaction(2, 2) && !dialogueOpposingFaction(4, 4), "same faction excluded");
    CHECK(!dialogueOpposingFaction(2, 8) && !dialogueOpposingFaction(4, 0), "monsters and neutral excluded");
    CHECK(!dialogueOpposingFaction(2, 6) && !dialogueOpposingFaction(6, 4), "ambiguous membership excluded");
    CHECK(dialogueSettlement(true, 0), "city settlement");
    CHECK(!dialogueSettlement(false, 0) && !dialogueSettlement(true, 0x100), "exclude wilderness and capitals");
    CHECK(dialogueLandmark(13, 12, 12, 0, false), "outdoor subarea discovery");
    CHECK(!dialogueLandmark(12, 12, 0, 0, false) && !dialogueLandmark(13, 12, 12, 0x200, false) && !dialogueLandmark(13, 12, 12, 0, true), "exclude zones cities and instances");
    CHECK(dialogueDungeonFound(false, true, true), "available dungeon entrance");
    CHECK(!dialogueDungeonFound(true, true, true) && !dialogueDungeonFound(false, false, true) && !dialogueDungeonFound(false, true, false), "exclude internal unavailable and non-instance destinations");
    const uint32_t capitals[] = {1519, 1637, 1537, 1657, 1497, 1638, 1537, 1637};
    for (uint8_t race = 1; race <= 8; ++race) {
        CHECK(dialogueRacialCapital(capitals[race - 1], race), "native capital race %u", race);
        CHECK(!dialogueRacialCapital(12, race), "ordinary zone not racial capital");
    }
    CHECK(!dialogueRacialCapital(1519, 2), "foreign capital not native");
    RacialEncounterState creatureRemarks{};
    creatureRemarks.visit(0, 12);
    CHECK(!creatureRemarks.encounter(900, true), "combat does not consume creature encounter");
    CHECK(creatureRemarks.encounter(900, false), "first peaceful creature encounter");
    CHECK(!creatureRemarks.encounter(900, false), "creature encounter deduplicated");
    CHECK(creatureRemarks.speak(0, 0), "successful creature roll");
    CHECK(!creatureRemarks.speak(0, 119999), "creature cooldown");
    CHECK(creatureRemarks.speak(0, 120000), "creature cooldown expires");
    DialoguePartyGate regional{};
    CHECK(regional.allow(dialoguePartyPriority(CompanionDialogue::WorldNewZone), 0), "generic arrival");
    CHECK(regional.allow(dialoguePartyPriority(CompanionDialogue::RegionElwynn), 0), "specific regional priority");
    CHECK(!regional.allow(dialoguePartyPriority(CompanionDialogue::WorldInn), 1), "inn does not overlap regional remark");
    CHECK(regional.allow(dialoguePartyPriority(CompanionDialogue::RaceHuman), 1), "racial encounter remains independent");
    DialoguePartyGate party{};
    CHECK(party.allow(1, 0), "first party remark");
    CHECK(!party.allow(1, 0), "simultaneous ordinary party remark suppressed");
    CHECK(party.allow(3, 0), "boss priority bypasses ordinary remark");
    CHECK(!party.allow(3, 1), "simultaneous boss duplicate suppressed");
    CHECK(party.allow(0, 1), "explicit orders bypass party gate");
    CHECK(!party.allow(1, 1999), "party overlap window");
    CHECK(party.allow(1, 2000), "party overlap window expires");
    DialogueFrequency frequency{};
    CHECK(frequency.allow(0, 0), "first heal remark");
    CHECK(!frequency.allow(0, 29999), "heal cooldown");
    CHECK(frequency.allow(0, 30000), "heal cooldown expires");
    CHECK(frequency.allow(1, 30000), "combat independent of healing");
    CHECK(!frequency.allow(1, 44999), "combat cooldown");
    CHECK(frequency.allow(1, 45000), "combat cooldown expires");
    CHECK(frequency.allow(2, 45000), "pet independent of combat");
    CHECK(!frequency.allow(2, 59999), "pet cooldown");
    CHECK(frequency.allow(2, 60000), "pet cooldown expires");
    CHECK(frequency.allow(dialogueFrequencyCategory(CompanionDialogue::CombatBoss), 45000), "boss remark bypasses generic combat cooldown");
    CHECK(!frequency.allow(dialogueFrequencyCategory(CompanionDialogue::CombatBoss), 45001), "boss remark cannot spam");
    CHECK(frequency.allow(dialogueFrequencyCategory(CompanionDialogue::CommandAffirmative), 45001) &&
          frequency.allow(dialogueFrequencyCategory(CompanionDialogue::CommandAffirmative), 45001), "orders unrestricted");
    DialogueFrequency wrap{};
    CHECK(wrap.allow(1, 0xfffffff0u) && !wrap.allow(1, 10u) && wrap.allow(1, 15000u), "frequency timer wrap");
    W3dCharHeader racialModels[3]{};
    racialModels[0].race = 1; racialModels[0].modelId = 123;
    racialModels[1].race = 1; racialModels[1].modelId = 123;
    racialModels[2].race = 4; racialModels[2].modelId = 456;
    W3dDisplay alternate{}; alternate.modelId = 123;
    CHECK(w3d_model_race(alternate.modelId, racialModels, 3) == 1, "alternative display identifies shared racial model");
    CHECK(w3d_model_race(999, racialModels, 3) == 0, "unknown model excluded");
    racialModels[2].modelId = 123;
    CHECK(w3d_model_race(123, racialModels, 3) == 0, "ambiguous model excluded");
    CHECK(w3d_model_race(0, racialModels, 3) == 0, "missing model excluded");
    CHECK(dialogueTotal == 944, "dialogue total %u", dialogueTotal);

    for (uint8_t race = 1; race <= 8; ++race)
        for (uint8_t gender = 0; gender < 2; ++gender)
            CHECK(racialEncounterDisplayRace(nativeDisplayOf(race, gender)) == race, "racial model %u gender %u", race, gender);
    CHECK(racialEncounterDisplayRace(0) == 0 && racialEncounterDisplayRace(999999) == 0, "unknown models excluded");
    unsigned successes = 0;
    for (unsigned roll = 0; roll < 10; ++roll)
        successes += racialEncounterSpeaks(roll, false, 0, 0) ? 1 : 0;
    CHECK(successes == 1, "one successful outcome in ten");
    CHECK(!racialEncounterSpeaks(0, true, 119999, 0), "cooldown before expiry");
    CHECK(racialEncounterSpeaks(0, true, 120000, 0), "cooldown exact expiry");
    CHECK(racialEncounterSpeaks(0, true, 119999, 0xffffffffu), "cooldown across clock wrap");
    CHECK(!racialEncounterEligible(true, false), "combat exclusion");
    CHECK(!racialEncounterEligible(false, true), "duplicate exclusion");
    CHECK(racialEncounterEligible(false, false), "new peaceful encounter");

    RacialEncounterState encounters;
    encounters.visit(0, 12);
    CHECK(!encounters.encounter(100, false, 0), "pending metadata does not consume encounter");
    CHECK(!encounters.encounter(100, false, 0), "repeated unresolved lookup does not consume encounter");
    CHECK(encounters.encounter(100, false, 4), "resolved metadata permits first encounter");
    CHECK(!encounters.encounter(100, false, 4), "resolved encounter cannot repeat");
    CHECK(!encounters.encounter(101, true), "combat does not consume encounter");
    CHECK(encounters.encounter(101, false), "first peaceful encounter");
    CHECK(!encounters.speak(9, 1000), "failed roll");
    CHECK(!encounters.encounter(101, false), "failed roll cannot be repeated");
    CHECK(encounters.encounter(102, false) && encounters.speak(0, 2000), "second NPC speaks");
    CHECK(encounters.encounter(103, false) && !encounters.speak(0, 121999), "party cooldown suppresses another NPC");
    CHECK(!encounters.encounter(103, false), "suppressed encounter cannot reroll");
    CHECK(encounters.encounter(104, false) && encounters.speak(0, 122000), "new NPC speaks at expiry");
    encounters.visit(0, 12);
    CHECK(!encounters.encounter(101, false), "same zone preserves visit");
    encounters.visit(0, 40);
    CHECK(encounters.encounter(101, false) && !encounters.speak(0, 122001), "zone transition resets visits but not cooldown");
    encounters.visit(1, 40);
    CHECK(encounters.encounter(101, false), "map transition resets visits");


    CHECK(!companionDialogue(CompanionDialogue::Count, 1), "invalid dialogue event");
    CHECK(!companionDialogue(CompanionDialogue::HireAccepted, 0), "invalid dialogue race zero");
    CHECK(!companionDialogue(CompanionDialogue::HireAccepted, 9), "invalid dialogue race nine");
    CHECK(std::strcmp(companionDialogue(CompanionDialogue::CombatEnter, 2), "Face me!") == 0, "orc race mapping");
    CHECK(std::strcmp(companionDialogue(CompanionDialogue::CombatEnter, 7), "Bit late for negotiations.") == 0, "gnome race mapping");

    // ---------------------------------------------------------------- 1. data
    WorldData data;
    CHECK(buildSampleWorldData(data), "the built-in sample must validate");
    const std::vector<std::string> problems = data.validate();
    CHECK(problems.empty(), "sample validation: %s", problems.empty() ? "" : problems[0].c_str());
    CHECK(data.creatures.size() == 4, "creatures: %zu", data.creatures.size());
    CHECK(data.spawns.size() == 10, "spawns: %zu", data.spawns.size());
    CHECK(data.spells.size() >= 10, "spells: %zu", data.spells.size());
    CHECK(data.bots[0].role == Role::Tank && data.bots[1].role == Role::Healer, "bot roles");

    // ---------------------------------------------------------------- localized texts (LTXT)
    {
        static WorldData loc;   // static: WorldData is large and main already holds several
        CHECK(buildSampleWorldData(loc), "localized sample");
        // No LTXT: every lookup falls back to the English base text.
        CHECK(!loc.locText(LocSurface::Quest, 7, LocField::Title, "deDE"), "no LTXT, no translation");
        CHECK(loc.locOr(LocSurface::Quest, 7, LocField::Title, 3, loc.quests[0].title) == "Kobold Camp Cleanup",
              "no LTXT serves English");
        loc.addLocText(LocSurface::Quest, 7, LocField::Title, "deDE", "Koboldlager saeubern");
        loc.addLocText(LocSurface::Quest, 7, LocField::Details, 3, "Deutsche Details");
        loc.addLocText(LocSurface::Creature, 6, LocField::Name, "deDE", "Koboldungeziefer");
        loc.addLocText(LocSurface::Item, 25, LocField::Name, "deDE", "Abgenutztes Kurzschwert");
        loc.addLocText(LocSurface::Item, 25, LocField::Description, "deDE", "");   // untranslated: dropped
        loc.addLocText(LocSurface::Quest, 7, LocField::Title, "enUS", "shadow");   // English rows are not stored
        loc.addLocText(LocSurface::Quest, 7, LocField::Title, "xxXX", "shadow");   // unknown language: dropped
        loc.pageTexts[42] = {"English page", 0};
        loc.addLocText(LocSurface::PageText, 42, LocField::Text, "deDE", "Deutsche Seite");
        GoTemplate go; go.entry = 1234; go.name = "Wanted Poster";
        loc.goIndex[go.entry] = (uint32_t)loc.goTemplates.size();
        loc.goTemplates.push_back(go);
        loc.addLocText(LocSurface::GameObject, 1234, LocField::Name, "deDE", "Steckbrief");
        BroadcastText bt; bt.male = "Greetings, traveller."; bt.female = "Greetings, traveller (f).";
        loc.texts[900] = bt;
        NpcTextDef nt; nt.broadcast[0] = 900; nt.prob[0] = 1.0f;
        loc.npcTexts[901] = nt;
        loc.addLocText(LocSurface::BroadcastText, 900, LocField::Male, "deDE", "Seid gegruesst.");
        // (no German female line: that slot falls back to the English female line)
        CHECK(locLangFromCode("ruRU") == 1 && locLangFromCode("esMX") == 2 && locLangFromCode("ptBR") == 5 &&
              locLangFromCode("xxXX") == -1 && locLangFromCode(nullptr) == -1, "locale codes map to ui::g_lang indices");
        LocSurface surf; LocField fld;
        CHECK(locSurfaceFromName("gossip_option", surf) && surf == LocSurface::GossipOption &&
              locFieldFromName("objective2", fld) && fld == LocField::Objective2 &&
              !locSurfaceFromName("spell", surf), "LTXT name parsers");
        CHECK(loc.locTextCount() == 7, "stored translations: %zu", loc.locTextCount());

        // Serve points, in German, with per-entry English fallback.
        const char* locSave = "offline_test_loc_save.w3d";
        remove(locSave); remove("offline_test_loc_save.w3d.bak"); remove("offline_test_loc_save.w3d.bak2"); remove("offline_test_loc_save.w3d.bak3"); remove("offline_test_loc_save.w3d.session-bak"); remove("offline_test_loc_save.w3d.tmp");
        static OfflineSession session;
        std::vector<std::pair<uint16_t, Bytes>> sent;
        session.setup(&loc, locSave, "deDE");
        CHECK(session.language() == "deDE", "session language");
        std::string err;
        CHECK(session.open(err), "localized session open: %s", err.c_str());
        float pos[3] = {0, 0, 0}; float orient = 0;
        CHECK(session.enterWorld(session.characters()[0].guid, 10000, pos, &orient), "localized enterWorld");
        session.setSink([&](uint16_t op, const Bytes& b) { sent.emplace_back(op, b); });
        auto ask = [&](uint16_t op, Writer w) {
            sent.clear();
            session.onClientPacket(op, w.b, 10000);
            session.update(10000);
        };
        auto served = [&](uint16_t op, const char* text) {
            for (const auto& pkt : sent) {
                if (pkt.first != op) continue;
                const std::string bytes(pkt.second.begin(), pkt.second.end());
                if (bytes.find(std::string(text) + '\0') != std::string::npos) return true;
            }
            return false;
        };
        { Writer w; w.u32(6); w.u64(0); ask(0x060, w); }                       // CMSG_CREATURE_QUERY
        CHECK(served(0x061, "Koboldungeziefer"), "creature name in German");
        { Writer w; w.u32(299); w.u64(0); ask(0x060, w); }
        CHECK(served(0x061, "Young Wolf"), "untranslated creature stays English");
        { Writer w; w.u32(25); ask(0x056, w); }                                // CMSG_ITEM_QUERY_SINGLE
        CHECK(served(0x058, "Abgenutztes Kurzschwert"), "item name in German");
        { Writer w; w.u32(7); ask(0x05C, w); }                                 // CMSG_QUEST_QUERY
        CHECK(served(0x05D, "Koboldlager saeubern") && served(0x05D, "Deutsche Details"),
              "quest title/details in German");
        CHECK(served(0x05D, "Kobold Vermin slain"), "untranslated objective stays English");
        { Writer w; w.u32(42); ask(0x05A, w); }                                // CMSG_PAGE_TEXT_QUERY
        CHECK(served(0x05B, "Deutsche Seite"), "page text in German");
        { Writer w; w.u32(1234); ask(0x05E, w); }                              // CMSG_GAMEOBJECT_QUERY
        CHECK(served(0x05F, "Steckbrief"), "gameobject name in German");
        { Writer w; w.u32(901); ask(0x17F, w); }                               // CMSG_NPC_TEXT_QUERY
        CHECK(served(0x180, "Seid gegruesst."), "npc_text male line in German");
        CHECK(served(0x180, "Greetings, traveller (f)."), "npc_text female line falls back to English");
        session.setLanguage("frFR");                                           // no French rows at all
        { Writer w; w.u32(6); w.u64(0); ask(0x060, w); }
        CHECK(served(0x061, "Kobold Vermin"), "a language without rows serves English");
        session.setLanguage(nullptr);
        CHECK(session.language() == "enUS", "no language is English");
        session.leaveWorld();
        remove(locSave); remove("offline_test_loc_save.w3d.bak"); remove("offline_test_loc_save.w3d.bak2"); remove("offline_test_loc_save.w3d.bak3"); remove("offline_test_loc_save.w3d.session-bak"); remove("offline_test_loc_save.w3d.tmp");
    }

    // The LTXT section as the exporter writes it (tools/offline_data/localized_text.py):
    // u32 version, u32 count, {u8 lang, u8 surface, u8 field, u8 reserved, u64 id, u16 len, bytes}.
    // A hand-built minimal pack: unknown tags are skipped, a truncated LTXT tail keeps the
    // records before it, and an unknown LTXT version loads as plain English - never a failed pack.
    {
        auto packWith = [](const std::vector<uint8_t>& ltxt) {
            std::vector<std::pair<const char*, std::vector<uint8_t>>> sections;
            std::vector<uint8_t> info(27, 0);   // map, zone, spawn xyz+o, name (u16 len + bytes)
            info[10] = 0x80; info[11] = 0x3F;   // spawnX = 1.0f (validation wants a spawn)
            info[24] = 1; info[26] = 'x';       // name "x"
            sections.emplace_back("INFO", info);
            sections.emplace_back("CREA", std::vector<uint8_t>(4, 0));
            sections.emplace_back("SPWN", std::vector<uint8_t>(4, 0));
            std::vector<uint8_t> bots = {4};    // four templates (validation), each mostly zeros
            for (int i = 0; i < 4; ++i) {
                std::vector<uint8_t> bot(108, 0);   // name + the fixed fields
                bot[0] = 1; bot[2] = 'b';       // name "b"
                bot[3] = 1; bot[4] = 1;         // race, class
                bot[14] = 1;                    // hp = 1 (after level u16 at 12)
                bots.insert(bots.end(), bot.begin(), bot.end());
            }
            sections.emplace_back("BOTS", bots);
            sections.emplace_back("XXXX", std::vector<uint8_t>{1, 2, 3});   // unknown tag: skipped
            sections.emplace_back("LTXT", ltxt);
            std::vector<uint8_t> pack = {'W', '3', 'D', 'O', 1, 0, 0, 0};
            auto put32 = [&pack](uint32_t v) { for (int i = 0; i < 4; ++i) pack.push_back((uint8_t)(v >> (8 * i))); };
            put32((uint32_t)sections.size());
            uint32_t offset = (uint32_t)pack.size() + 16 * (uint32_t)sections.size();
            for (const auto& sec : sections) {
                pack.insert(pack.end(), sec.first, sec.first + 4);
                put32(offset); put32((uint32_t)sec.second.size()); put32(0);
                offset += (uint32_t)sec.second.size();
            }
            for (const auto& sec : sections) pack.insert(pack.end(), sec.second.begin(), sec.second.end());
            return pack;
        };
        auto ltxtRecord = [](std::vector<uint8_t>& body, uint8_t lang, uint8_t surface, uint8_t field,
                             uint64_t id, const char* text) {
            body.insert(body.end(), {lang, surface, field, 0});
            for (int i = 0; i < 8; ++i) body.push_back((uint8_t)(id >> (8 * i)));
            const size_t len = std::strlen(text);
            body.push_back((uint8_t)len); body.push_back((uint8_t)(len >> 8));
            body.insert(body.end(), text, text + len);
        };
        std::vector<uint8_t> body = {1, 0, 0, 0, 3, 0, 0, 0};   // version 1, three records
        ltxtRecord(body, 3, (uint8_t)LocSurface::Quest, (uint8_t)LocField::Title, 7, "Koboldlager");
        ltxtRecord(body, 5, (uint8_t)LocSurface::GossipOption, (uint8_t)LocField::Text,
                   locGossipOptionId(55, 2), "Mostre-me");
        ltxtRecord(body, 3, (uint8_t)LocSurface::QuestGreeting, (uint8_t)LocField::Greeting, 197, "Grusse");
        static WorldData packed;
        std::string err;
        const std::vector<uint8_t> pack = packWith(body);
        CHECK(loadWorldDataBuffer(pack.data(), pack.size(), packed, err), "LTXT pack loads: %s", err.c_str());
        CHECK(packed.locTextCount() == 3, "LTXT records: %zu", packed.locTextCount());
        const std::string* title = packed.locText(LocSurface::Quest, 7, LocField::Title, "deDE");
        CHECK(title && *title == "Koboldlager", "LTXT quest title in German");
        CHECK(packed.locOr(LocSurface::Quest, 7, LocField::Title, 4, "Kobold Camp Cleanup") ==
                  "Kobold Camp Cleanup",
              "LTXT missing language falls back to English");
        const std::string* gossip = packed.locText(LocSurface::GossipOption, locGossipOptionId(55, 2),
                                                   LocField::Text, "ptBR");
        CHECK(gossip && *gossip == "Mostre-me", "LTXT gossip option in Portuguese");
        // The game keeps one language: all five are 56 MB of the Vita's heap (it ran out: crash dump of build 2434).
        static WorldData one;
        CHECK(loadWorldDataBuffer(pack.data(), pack.size(), one, err, 5) && one.locTextCount() == 1 &&
                  one.locText(LocSurface::GossipOption, locGossipOptionId(55, 2), LocField::Text, 5) &&
                  !one.locText(LocSurface::Quest, 7, LocField::Title, 3),
              "only the asked language's texts are kept: %zu", one.locTextCount());
        CHECK(loadWorldDataBuffer(pack.data(), pack.size(), one, err, 0) && one.locTextCount() == 0,
              "English keeps no translations: %zu", one.locTextCount());
        // Truncated tail: the first record survives, the pack still loads.
        std::vector<uint8_t> cut(body.begin(), body.begin() + 8 + 14 + 11 + 5);
        static WorldData partial;
        const std::vector<uint8_t> cutPack = packWith(cut);
        CHECK(loadWorldDataBuffer(cutPack.data(), cutPack.size(), partial, err),
              "truncated LTXT still loads: %s", err.c_str());
        CHECK(partial.locTextCount() == 1, "truncated LTXT keeps its valid prefix: %zu",
              partial.locTextCount());
        // Unknown LTXT version: ignored, English everywhere, pack loads.
        std::vector<uint8_t> future = body;
        future[0] = 2;
        static WorldData plain;
        const std::vector<uint8_t> futurePack = packWith(future);
        CHECK(loadWorldDataBuffer(futurePack.data(), futurePack.size(), plain, err),
              "future LTXT version still loads: %s", err.c_str());
        CHECK(plain.locTextCount() == 0, "future LTXT version is ignored");
    }

    // A truncated / corrupted pack must be refused, not crash.
    {
        WorldData bad;
        std::string err;
        const uint8_t junk[32] = {0};
        CHECK(!loadWorldDataBuffer(junk, sizeof junk, bad, err), "junk data must be rejected");
        CHECK(!err.empty(), "a rejected pack explains why");
    }

    // Corrupt-pack fixtures (Tier 0 G07): a truncated section is a plain pack error, never a
    // silently partial world; sections may not alias each other; unknown sections are skipped
    // without being unpacked; and the unpacked total is capped, not just each section.
    {
        struct Sec { const char* tag; std::vector<uint8_t> body; uint32_t codec = 0; };
        auto baseSections = [] {
            std::vector<Sec> secs;
            std::vector<uint8_t> info(27, 0);
            info[10] = 0x80; info[11] = 0x3F; info[24] = 1; info[26] = 'x';
            secs.push_back({"INFO", info});
            secs.push_back({"CREA", std::vector<uint8_t>(4, 0)});
            secs.push_back({"SPWN", std::vector<uint8_t>(4, 0)});
            std::vector<uint8_t> bots = {4};
            for (int i = 0; i < 4; ++i) {
                std::vector<uint8_t> bot(108, 0);
                bot[0] = 1; bot[2] = 'b'; bot[3] = 1; bot[4] = 1; bot[14] = 1;
                bots.insert(bots.end(), bot.begin(), bot.end());
            }
            secs.push_back({"BOTS", bots});
            return secs;
        };
        auto buildPack = [](const std::vector<Sec>& secs) {
            std::vector<uint8_t> pack = {'W', '3', 'D', 'O', 1, 0, 0, 0};
            auto put32 = [&pack](uint32_t v) { for (int i = 0; i < 4; ++i) pack.push_back((uint8_t)(v >> (8 * i))); };
            put32((uint32_t)secs.size());
            uint32_t offset = (uint32_t)pack.size() + 16 * (uint32_t)secs.size();
            for (const Sec& sec : secs) {
                pack.insert(pack.end(), sec.tag, sec.tag + 4);
                put32(offset); put32((uint32_t)sec.body.size()); put32(sec.codec);
                offset += (uint32_t)sec.body.size();
            }
            for (const Sec& sec : secs) pack.insert(pack.end(), sec.body.begin(), sec.body.end());
            return pack;
        };
        auto countBody = [](uint32_t n, size_t tail) {
            std::vector<uint8_t> body(4 + tail, 0);
            for (int i = 0; i < 4; ++i) body[(size_t)i] = (uint8_t)(n >> (8 * i));
            return body;
        };
        static WorldData fixture;
        std::string err;
        auto loads = [&](const std::vector<Sec>& secs) {
            const std::vector<uint8_t> pack = buildPack(secs);
            return loadWorldDataBuffer(pack.data(), pack.size(), fixture, err);
        };
        CHECK(loads(baseSections()), "G07 base pack loads: %s", err.c_str());
        // Inline readers that used to load a partial table: one claimed record, cut short.
        for (const char* tag : {"FGEN", "CEQP", "CEQI", "CSTF", "SSTG", "CHSP", "PTRN", "DOOR",
                                "QRSP", "EXBX", "TAVN", "RPRP", "PAUR", "CLST", "CMUL", "THRT", "ISET",
                                "PICK", "QSKL", "CSPR"}) {
            std::vector<Sec> secs = baseSections();
            secs.push_back({tag, countBody(1, 2)});
            CHECK(!loads(secs), "truncated %s section is refused", tag);
        }
        // Deferred bodies, applied after the main loop: same refusal, empty included.
        for (const char* tag : {"LGRP", "LCND", "SPWH", "VND2", "SPDS", "GEVT", "WPWD", "MAP2"}) {
            std::vector<Sec> secs = baseSections();
            secs.push_back({tag, countBody(1, 2)});
            CHECK(!loads(secs), "truncated deferred %s section is refused", tag);
            secs.back().body.clear();
            CHECK(!loads(secs), "empty deferred %s section is refused", tag);
        }
        {   // a count over the cap is malformed, not silently clipped to the cap
            std::vector<Sec> secs = baseSections();
            secs.push_back({"PTRN", countBody(100001, 0)});
            CHECK(!loads(secs), "over-cap PTRN count is refused");
            secs.back() = {"SPWH", countBody(2000001, 0)};
            CHECK(!loads(secs), "over-cap SPWH count is refused");
        }
        {   // a whole valid FGEN still loads
            std::vector<Sec> secs = baseSections();
            std::vector<uint8_t> fgen = countBody(1, 4);
            fgen[4] = 42;
            secs.push_back({"FGEN", fgen});
            CHECK(loads(secs) && fixture.femaleCreatures.count(42), "valid FGEN loads: %s", err.c_str());
        }
        {   // unknown section: skipped without unpacking, whatever its codec claims
            std::vector<Sec> secs = baseSections();
            secs.push_back({"XXXX", std::vector<uint8_t>{1, 2, 3}, 99});
            CHECK(loads(secs), "unknown section skipped unopened: %s", err.c_str());
        }
        {   // aliasing: the same bytes under two tags, and a section pointing into the table
            std::vector<Sec> secs = baseSections();
            secs.push_back({"FGEN", countBody(0, 0)});
            std::vector<uint8_t> pack = buildPack(secs);
            std::vector<uint8_t> aliased = pack;   // point FGEN at INFO's body
            const size_t fgenEntry = 12 + 16 * 4;
            const uint32_t infoOffset = 12 + 16 * 5;
            for (int i = 0; i < 4; ++i) aliased[fgenEntry + 4 + (size_t)i] = (uint8_t)(infoOffset >> (8 * i));
            CHECK(!loadWorldDataBuffer(aliased.data(), aliased.size(), fixture, err),
                  "aliased sections are refused");
            std::vector<uint8_t> intoTable = pack;
            for (int i = 0; i < 4; ++i) intoTable[fgenEntry + 4 + (size_t)i] = (uint8_t)(20u >> (8 * i));
            CHECK(!loadWorldDataBuffer(intoTable.data(), intoTable.size(), fixture, err),
                  "a section pointing into the section table is refused");
        }
        // A zlib stream of n zero bytes, built with fixed-Huffman length/distance pairs
        // (literal 0, then 258-byte repeats at distance 1): a small bomb fixture.
        auto zerosZlib = [](size_t n) {
            std::vector<uint8_t> out = {0x78, 0x01};
            uint32_t cur = 0;
            int bits = 0;
            auto put = [&](uint32_t v, int count) {
                cur |= v << bits;
                bits += count;
                while (bits >= 8) { out.push_back((uint8_t)cur); cur >>= 8; bits -= 8; }
            };
            auto huff = [&](uint32_t code, int count) {
                for (int i = count - 1; i >= 0; --i) put((code >> i) & 1, 1);
            };
            put(1, 1); put(1, 2);   // final block, fixed Huffman
            huff(0x30, 8);          // literal 0
            size_t made = 1;
            while (made < n) {
                if (n - made >= 258) { huff(0xC5, 8); huff(0, 5); made += 258; }   // length 258, distance 1
                else { huff(0x30, 8); ++made; }
            }
            huff(0, 7);             // end of block
            if (bits) out.push_back((uint8_t)cur);
            const uint32_t adler = (uint32_t)((n % 65521) << 16) | 1;
            for (int i = 3; i >= 0; --i) out.push_back((uint8_t)(adler >> (8 * i)));
            return out;
        };
        {   // one section past the per-section cap, and three sections past the aggregate cap
            std::vector<Sec> secs = baseSections();
            secs.push_back({"LTXT", zerosZlib((size_t)kWorldDataMaxBytes + 1), 1});
            CHECK(!loads(secs), "a section inflating past the per-section cap is refused");
            secs.pop_back();
            for (int i = 0; i < 3; ++i)
                secs.push_back({"LTXT", zerosZlib(45u << 20), 1});   // 3 x 45 MB > 128 MB aggregate
            CHECK(!loads(secs), "sections inflating past the aggregate cap are refused");
            secs.pop_back();
            secs.pop_back();
            CHECK(loads(secs), "one 45 MB section is within both caps: %s", err.c_str());
        }
        {   // LTXT rows: duplicates keep the first, NUL/unknown rows are dropped, and a
            // file of only other languages merges nothing for the wanted language.
            auto record = [](std::vector<uint8_t>& body, uint8_t lang, uint8_t surface, uint8_t field,
                             uint64_t id, const std::string& text) {
                body.insert(body.end(), {lang, surface, field, 0});
                for (int i = 0; i < 8; ++i) body.push_back((uint8_t)(id >> (8 * i)));
                body.push_back((uint8_t)text.size());
                body.push_back((uint8_t)(text.size() >> 8));
                body.insert(body.end(), text.begin(), text.end());
            };
            std::vector<uint8_t> body = {1, 0, 0, 0, 6, 0, 0, 0};
            record(body, 3, 1, 4, 7, "Erster");
            record(body, 3, 1, 4, 7, "Zweiter");                       // duplicate: first wins
            record(body, 3, 1, 5, 7, std::string("Mit\0Nul", 7));     // embedded NUL: dropped
            record(body, 3, 99, 4, 7, "Flaeche");                      // unknown surface: dropped
            record(body, 3, 1, 99, 7, "Feld");                         // unknown field: dropped
            record(body, 1, 1, 4, 7, "Russisch");                      // another language
            std::vector<Sec> secs = baseSections();
            secs.push_back({"LTXT", body});
            CHECK(loads(secs), "LTXT with bad rows still loads: %s", err.c_str());
            const std::string* title = fixture.locText(LocSurface::Quest, 7, LocField::Title, 3);
            CHECK(title && *title == "Erster", "duplicate LTXT row keeps the first");
            CHECK(!fixture.locText(LocSurface::Quest, 7, LocField::Details, 3),
                  "NUL LTXT row is dropped");
            CHECK(fixture.locTextCount() == 2, "only the valid LTXT rows are stored: %zu",
                  fixture.locTextCount());
#ifdef __GLIBC__
            {   // #358: reading many rows leaves no hole in the heap beside each of them - the
                // free-heap question walks every hole, and on the Vita it was asked every frame.
                const uint32_t rows = 20000;
                std::vector<uint8_t> many = {1, 0, 0, 0, (uint8_t)rows, (uint8_t)(rows >> 8), 0, 0};
                for (uint32_t i = 1; i <= rows; ++i) record(many, 3, 1, 4, i, "Ein Titel");
                std::vector<Sec> big = baseSections();
                big.push_back({"LTXT", many});
                auto holes = [] { const struct mallinfo2 m = mallinfo2(); return (long)(m.ordblks + m.smblks); };
                const long before = holes();
                CHECK(loads(big) && fixture.locTextCount() == rows, "%zu of %u texts read",
                      fixture.locTextCount(), rows);
                CHECK(holes() - before < 1000, "reading texts leaves the heap whole: %ld holes", holes() - before);
                CHECK(loads(secs), "the small fixture again: %s", err.c_str());
            }
#endif
            // The same body as a bundled file, asked for French: nothing merges, so the
            // caller falls back; asked for German, the one German row merges.
            const char* ltxtPath = "offline_test_texts.ltxtz";
            if (FILE* f = fopen(ltxtPath, "wb")) {
                const Bytes packed = zlibStored(body);
                fwrite(packed.data(), 1, packed.size(), f);
                fclose(f);
            }
            static WorldData merged;
            CHECK(buildSampleWorldData(merged), "LTXT merge fixture");
            CHECK(loadLocalizedTextsFile(ltxtPath, merged, 4) == 0,
                  "other-language LTXT file merges nothing for French");
            CHECK(merged.locTextCount() == 0, "and keeps nothing of the other language: %zu", merged.locTextCount());
            CHECK(loadLocalizedTextsFile(ltxtPath, merged, 3) == 1,
                  "German LTXT row merges for German");
            remove(ltxtPath);
        }
    }

    // Spell descriptions (spelldesc.bin): the index must be sorted and every offset inside
    // the file past the index, or the whole table is refused instead of serving garbage.
    {
        auto writeDesc = [](const char* path, const std::vector<std::array<uint32_t, 3>>& index,
                            const std::string& texts, uint32_t claimed = 0xFFFFFFFFu) {
            std::string blob("SDSC", 4);
            auto p32 = [&blob](uint32_t v) { blob.append((const char*)&v, 4); };
            p32(1);
            p32(claimed == 0xFFFFFFFFu ? (uint32_t)index.size() : claimed);
            for (const auto& e : index) { p32(e[0]); p32(e[1]); p32(e[2]); }
            blob += texts;
            if (FILE* f = fopen(path, "wb")) { fwrite(blob.data(), 1, blob.size(), f); fclose(f); }
        };
        const char* path = "offline_test_spelldesc.bin";
        SpellDescTable desc;
        writeDesc(path, {{78, 36, 5}, {2457, 41, 4}}, "HelloWorld");
        CHECK(desc.load(path) && desc.text(78) == "Hello" && desc.text(2457) == "Worl",
              "valid spelldesc loads");
        writeDesc(path, {{2457, 36, 5}, {78, 41, 4}}, "HelloWorld");   // unsorted
        CHECK(!desc.load(path) && desc.text(78).empty(), "unsorted spelldesc index is refused");
        writeDesc(path, {{78, 36, 5}, {78, 41, 4}}, "HelloWorld");     // duplicate id
        CHECK(!desc.load(path), "duplicate spelldesc id is refused");
        writeDesc(path, {{78, 12, 5}}, "Hello");                       // offset into the index
        CHECK(!desc.load(path), "spelldesc offset into the index is refused");
        writeDesc(path, {{78, 24, 100}}, "Hello");                     // runs past the file
        CHECK(!desc.load(path), "spelldesc text past the file is refused");
        writeDesc(path, {{78, 24, 5}}, "Hello", 999999);               // claimed count > file
        CHECK(!desc.load(path), "spelldesc count beyond the file is refused");
        remove(path);
    }

    // The Python exporter's pack (when the test runner generated it) must load into the same model.
    if (argc > 2 && fileExists(argv[2])) {
        WorldData fromPack;
        std::string perr;
        CHECK(loadWorldData(argv[2], fromPack, perr), "exporter pack loads: %s", perr.c_str());
        CHECK(fromPack.creatures.size() == data.creatures.size(), "pack creatures: %zu", fromPack.creatures.size());
        CHECK(fromPack.spawns.size() == data.spawns.size(), "pack spawns: %zu", fromPack.spawns.size());
        CHECK(fromPack.spells.size() == data.spells.size(), "pack spells: %zu", fromPack.spells.size());
        const CreatureTemplate* wf = fromPack.creature(299);
        CHECK(wf && wf->hp == 40 && wf->dmgMax == 4 && wf->lootId == 1, "wolf template from the pack");
        CHECK(fromPack.bots[1].name == "Elara" && fromPack.bots[1].role == Role::Healer, "companion from the pack");
        CHECK(fromPack.validate().empty(), "pack referential integrity");
    }

    // The CI production pack is not the exporter sample: validate it separately.
    if (argc > 3) {
        WorldData realPack;
        std::string perr;
        CHECK(loadWorldData(argv[3], realPack, perr), "production pack loads: %s", perr.c_str());
        CHECK(realPack.creatures.size() > data.creatures.size(), "production creature catalog: %zu", realPack.creatures.size());
        CHECK(realPack.spawns.size() > data.spawns.size(), "production spawn catalog: %zu", realPack.spawns.size());
        CHECK(realPack.validate().empty(), "production pack referential integrity");
    }

    // A previous realm's creature query must not suppress the offline title override.
    {
        WorldData fixture;
        CHECK(buildSampleWorldData(fixture), "subtitle fixture");
        for (auto& t : fixture.creatures) if (t.entry == 299) t.subname = "Tabard Vendor";
        const char* subtitleSave = "offline_subtitle_test.w3d";
        remove(subtitleSave);
        remove("offline_subtitle_test.w3d.bak"); remove("offline_subtitle_test.w3d.bak2"); remove("offline_subtitle_test.w3d.bak3"); remove("offline_subtitle_test.w3d.session-bak");
        Harness sub;
        Writer stale;
        stale.u32(299); stale.cstr("Vendor"); stale.cstr(""); stale.cstr(""); stale.cstr("");
        stale.cstr("Tabard Vendor"); stale.u32(0); stale.u32(7); stale.u32(0); stale.u32(0);
        sub.gs.objects.noteCreatureQuery(299);   // the previous realm asked; its answer is cached until attach clears it
        sub.gs.handle(0x061, stale.b, sub.now);
        CHECK(sub.gs.objects.hasCreatureInfo(299), "stale creature query cached");
        std::string subErr;
        if (sub.start(fixture, subtitleSave, subErr)) {
            sub.run(2000);
            Entity* npc = firstCreature(sub.session.world(), 299);
            const WorldObject* obj = npc ? sub.gs.objects.find(npc->guid) : nullptr;
            CHECK(obj && obj->subname == "Transmogrifier", "offline creature query replaces stale tabard subtitle");
        } else CHECK(false, "subtitle fixture login: %s", subErr.c_str());
        remove(subtitleSave);
        remove("offline_subtitle_test.w3d.bak"); remove("offline_subtitle_test.w3d.bak2"); remove("offline_subtitle_test.w3d.bak3"); remove("offline_subtitle_test.w3d.session-bak");
    }

    // ---------------------------------------------------------------- 2. offline login
    std::string err;
    Harness h;
    CHECK(h.start(data, savePath, err), "offline start: %s", err.c_str());
    h.run(2000);
    CHECK(h.gs.mapId() == data.mapId, "map %u", h.gs.mapId());
    const WorldObject* me = h.gs.selfObject();
    CHECK(me != nullptr, "the self object was created");
    if (me) {
        CHECK(me->health() == 120 && me->maxHealth() == 120, "health %u/%u", me->health(), me->maxHealth());
        CHECK(me->field(UF::UNIT_BYTES_0) & 0xFF, "race field");
    }
    CHECK(h.gs.party.inGroup, "party list received");
    CHECK(h.gs.party.members.size() == kMaxParty, "party members: %zu", h.gs.party.members.size());
    CHECK(h.gs.party.leader == h.session.playerGuid(), "we lead the party");
    CHECK(h.gs.objects.count(ObjType::Player) >= 5, "self + four companions: %zu", h.gs.objects.count(ObjType::Player));
    CHECK(h.gs.objects.count(ObjType::Unit) >= 10, "nearby creatures: %zu", h.gs.objects.count(ObjType::Unit));
    {
        auto& world=h.session.world();
        Entity* pl=world.player();Entity* tank=world.bot(0);
        if(pl&&tank) {
            const float yaw=pl->o; float x=0,y=0;
            pl->o=0;pl->playerTranslating=false;
            formationSlot(world,*tank,&x,&y);
            CHECK(std::fabs(x-pl->x)<0.01f&&std::fabs(y-pl->y+4.5f)<0.01f,"idle tank is on right");
            pl->playerTranslating=true;formationSlot(world,*tank,&x,&y);
            CHECK(std::fabs(x-pl->x)<0.01f&&std::fabs(y-pl->y+4.5f)<0.01f,"moving tank stays on right, never front-centre (#395)");
            pl->playerTranslating=false;pl->o=1.57079633f;formationSlot(world,*tank,&x,&y);
            CHECK(std::fabs(x-pl->x-4.5f)<0.01f&&std::fabs(y-pl->y)<0.01f,"right slot rotates with player");
            pl->playerTranslating=true;formationSlot(world,*tank,&x,&y);
            CHECK(std::fabs(x-pl->x-4.5f)<0.01f&&std::fabs(y-pl->y)<0.01f,"moving right slot rotates with player");
            pl->o=yaw;
        } else CHECK(false,"tank formation fixture exists");
    }
    CHECK(h.gs.knowsSpell(78), "Heroic Strike in the spell book");
    CHECK(h.gs.actionBarSeen, "action bar");
    const std::vector<InvItem> inv = h.gs.inventory();
    CHECK(inv.size() >= 2, "equipment visible in the inventory: %zu", inv.size());
    bool sword = false;
    for (const InvItem& it : inv) sword = sword || it.entry == 25;
    CHECK(sword, "the Worn Shortsword is carried");
    CHECK(h.gs.selfName == "Recruit", "self name: %s", h.gs.selfName.c_str());

    // Query answers (the client asks for every created object).
    CHECK(h.gs.objects.hasCreatureInfo(299), "creature query answered");
    CHECK(h.gs.objects.hasPlayerName(h.session.characters()[0].guid) || h.gs.party.members.size() == 4,
          "player/companion names answered");

    // Local roster: creation, duplicate names, deletion without hiding later characters.
    {
        CharCreateInfo ci;
        ci.name = "Tester";
        ci.race = 1; ci.cls = 8; ci.gender = 1;
        const int r = h.session.createCharacter(ci);
        CHECK(r == CHAR_CREATE_SUCCESS, "create character: %d", r);
        CHECK(h.session.characters().size() == 2, "roster size %zu", h.session.characters().size());
        {   // the creation is on disk at once: quitting on the character screen (no autosave
            // runs there) must not un-create the character
            auto again = std::make_unique<OfflineSession>();   // heap: a session is megabytes, two on the stack overflow it
            again->setup(&data, savePath);
            std::string e2;
            CHECK(again->open(e2) && again->characters().size() == 2,
                  "a created character survives a reload before entering the world (%zu)", again->characters().size());
        }
        CHECK(h.session.createCharacter(ci) == 0x31, "duplicate name refused");
        const uint64_t created = h.session.characters().back().guid;
        CHECK(h.session.deleteCharacter(created) == CHAR_DELETE_SUCCESS, "delete character");
        CHECK(h.session.characters().size() == 1, "roster back to one");
        {   // the deletion is on disk at once: a fresh session reading the file does not see the character again
            auto again = std::make_unique<OfflineSession>();   // heap, as above
            again->setup(&data, savePath);
            std::string e2;
            CHECK(again->open(e2) && again->characters().size() == 1, "a deleted character stays deleted after a reload (%zu)", again->characters().size());
        }
        // an export with the name of an existing character replaces it
        const std::string exp = "WCHAR 2\nname Tester\nrace 1 class 8 gender 1\nlevel 5\n";
        CHECK(h.session.createCharacter(ci) == CHAR_CREATE_SUCCESS, "create again");
        std::string nm;
        CHECK(h.session.importCharacter(exp, &nm) == CHAR_CREATE_SUCCESS && h.session.characters().size() == 2, "an export replaces the character of its name");
        CHECK(h.session.characters().back().level == 5, "...with the exported level (%u)", (unsigned)h.session.characters().back().level);
        // A missing/unknown WCHAR header is refused whole: the character stands.
        CHECK(h.session.importCharacter("name Tester\nrace 1 class 8 gender 1\nlevel 9\n", &nm) != CHAR_CREATE_SUCCESS,
              "a headerless export is refused");
        CHECK(h.session.importCharacter("WCHAR 3\nname Tester\nrace 1 class 8 gender 1\nlevel 9\n", &nm) != CHAR_CREATE_SUCCESS,
              "a future WCHAR version is refused");
        CHECK(h.session.characters().back().level == 5, "...and the existing character is untouched");
        // A NaN pos/bind in an otherwise good export is dropped, not adopted:
        // the character lands at the spawn pose with finite coordinates.
        {
            const std::string nanExp = "WCHAR 2\nname Tester\nrace 1 class 8 gender 1\nlevel 6\npos " +
                std::to_string(data.mapId) + " nan inf 1e30 nan\nbind " + std::to_string(data.mapId) + " nan nan nan 0\nrest 4294967295\n";
            CHECK(h.session.importCharacter(nanExp, &nm) == CHAR_CREATE_SUCCESS, "a NaN-pos export still imports");
            const Character& ip = h.session.characters().back();
            CHECK(ip.level == 6 && std::isfinite(ip.x) && std::isfinite(ip.y) && std::isfinite(ip.z),
                  "...at a finite pose (%f %f %f)", ip.x, ip.y, ip.z);
        }
        // A collection past the save's caps refuses the whole import.
        {
            std::string big = "WCHAR 2\nname Tester\nrace 1 class 8 gender 1\nlevel 9\n";
            for (int i = 0; i < 65; ++i) big += "quest 1 0 0 0 0 0\n";
            CHECK(h.session.importCharacter(big, &nm) != CHAR_CREATE_SUCCESS, "an over-cap quest log is refused whole");
            CHECK(h.session.characters().back().level == 6, "...leaving the character as it was");
        }
        CHECK(h.session.deleteCharacter(h.session.characters().back().guid) == CHAR_DELETE_SUCCESS, "delete it again");
    }

    // Party command round-trip through the real chat packet.
    h.gs.sendTyped("/p follow", h.now);
    h.run(200);
    bool follow = true;
    for (int i = 0; i < kMaxParty; ++i) follow = follow && h.session.world().bot(i)->tacticalMode == 0;
    CHECK(follow, "the party obeys /p follow");
    h.gs.sendTyped("/p assist", h.now);
    h.run(200);
    bool assist = true;
    for (int i = 0; i < kMaxParty; ++i) assist = assist && h.session.world().bot(i)->tacticalMode == 1;
    CHECK(assist, "the party obeys /p assist");

    // ---------------------------------------------------------------- 3. one complete fight
    Entity* wolf = firstCreature(h.session.world(), 299);
    CHECK(wolf != nullptr, "a Young Wolf exists");
    if (wolf) {
        teleportNextTo(h.session.world(), *wolf, 2.0f);
        h.syncMover();
        h.run(32);
        h.gs.setTarget(wolf->guid, h.now);
        h.run(32);
        CHECK(h.gs.target() == wolf->guid, "target selected");
        h.gs.startAttack(h.now);
        h.run(25000);
        CHECK(wolf->dead, "the wolf died (hp %d)", wolf->hp);
        const WorldObject* corpse = h.gs.objects.find(wolf->guid);
        CHECK(corpse && corpse->health() == 0, "the client sees the corpse at 0 health");
        CHECK(h.gs.kills >= 1, "client kill counter: %u", h.gs.kills);
        CHECK(h.gs.xpGained > 0, "experience: %u", h.gs.xpGained);
        CHECK(h.session.world().player()->hp > 0, "the player survived");
    }

    // Rage from the fight lets the warrior use Heroic Strike.
    h.gs.setTarget(0, h.now);
    h.run(32);

    // ---------------------------------------------------------------- 4. loot
    if (wolf && wolf->lootCount > 0) {
        h.gs.setTarget(wolf->guid, h.now);
        h.run(32);
        h.gs.loot(wolf->guid, h.now);
        h.run(200);
        CHECK(h.gs.lootOpen() == wolf->guid, "loot window opened");
        CHECK(h.gs.lootWindow.items.size() == wolf->lootCount || !h.gs.lootWindow.items.empty(), "loot slots");
        const uint32_t itemsBefore = h.session.world().playerProfile().bagCount;
        const uint32_t moneyBefore = h.gs.money();
        h.gs.takeAllLoot(h.now);
        h.run(300);
        CHECK(h.session.world().playerProfile().bagCount >= itemsBefore, "items stored");
        CHECK(h.gs.money() >= moneyBefore, "money updated");
        CHECK(wolf->looted, "the corpse is empty");
    } else {
        std::printf("NOTE: this wolf rolled no loot; loot path exercised in the party fight\n");
    }

    // ---------------------------------------------------------------- 5. four-bot encounter
    {
        // Put the party in the middle of the kobold camp and start one fight: the Director must
        // bring the tank, the healer and both DPS in without a wipe.
        Entity* kobold = firstCreature(h.session.world(), 6);
        CHECK(kobold != nullptr, "a Kobold Vermin exists");
        // The idle tank no longer stands in front of the player pulling the camp, so this
        // fixture can no longer rely on that accidental pull: if the kobold is already dead,
        // respawn it so the encounter below starts against a living target.
        if (kobold && kobold->dead) { kobold->respawnAtMs = h.now; h.run(64); }
        if (kobold) {
            teleportNextTo(h.session.world(), *kobold, 3.0f);
            h.syncMover();
            // Parity audit N7: with the vanilla wander cadence the camp can reach the idle
            // party first, leaving the tank already fighting in place 29 yd away - then it
            // never has to run in and the movement check below measures nothing. Start the
            // encounter clean instead: the party forms up 12 yd out, out of combat, so the
            // Director still has to bring them in. Assertions unchanged.
            for (int i = 0; i < kMaxParty; ++i) {
                Entity* bot = h.session.world().bot(i);
                if (!bot) continue;
                h.session.world().stopAttack(*bot, h.now);
                bot->victim = bot->target = 0;
                bot->standState = 0;
                bot->hp = (int32_t)bot->maxHp;
                const float a = 2.2f, lat = ((float)i - 1.5f) * 1.5f;
                h.session.world().placeEntity(*bot, kobold->x + std::cos(a) * 12.0f - std::sin(a) * lat,
                                              kobold->y + std::sin(a) * 12.0f + std::cos(a) * lat, kobold->z);
            }
            h.run(64);
            h.gs.setTarget(kobold->guid, h.now);
            h.run(32);
            h.gs.startAttack(h.now);
            const uint32_t killsBefore = h.session.stats.kills;
            const int aliveBefore = h.session.world().alivePartyMembers();
            float botStart[3] = {h.session.world().bot(0)->x, h.session.world().bot(0)->y, h.session.world().bot(0)->z};
            h.run(60000);
            CHECK(h.session.stats.kills > killsBefore, "the party killed something (%u -> %u)", killsBefore, h.session.stats.kills);
            CHECK(h.session.world().alivePartyMembers() >= aliveBefore - 1, "no avoidable wipe (%d -> %d)", aliveBefore,
                  h.session.world().alivePartyMembers());
            const Entity* tank = h.session.world().bot(0);
            const float moved = std::sqrt((tank->x - botStart[0]) * (tank->x - botStart[0]) +
                                          (tank->y - botStart[1]) * (tank->y - botStart[1]));
            CHECK(moved > 1.0f, "the tank moved into the fight (%.2f yd)", moved);
            CHECK(tank->hp > 0, "the tank is alive");
        }
    }

    // ---------------------------------------------------------------- 6. determinism
    {
        auto runFight = [&](uint32_t seed, int* wolfHp, int* playerHp) {
            OfflineSession s;
            s.setup(&data, "offline_det_a.w3d");
            s.open(err);
            const uint64_t guid = s.characters()[0].guid;
            float pos[3], o;
            s.enterWorld(guid, 1000, pos, &o);
            s.setSink(nullptr);
            // Drive the world directly: no client, only the simulation.
            World& w = s.world();
            Entity* wf = firstCreature(w, 299);
            teleportNextTo(w, *wf, 2.0f);
            w.startAttack(*w.player(), wf->guid, 1000);
            for (uint32_t t = 1000; t < 20000; t += 50) w.step(t);
            *wolfHp = wf->hp;
            *playerHp = w.player()->hp;
            (void)seed;
            remove("offline_det_a.w3d");
            remove("offline_det_a.w3d.bak"); remove("offline_det_a.w3d.bak2"); remove("offline_det_a.w3d.bak3"); remove("offline_det_a.w3d.session-bak");
        };
        int a1 = 0, a2 = 0, b1 = 0, b2 = 0;
        runFight(0, &a1, &a2);
        runFight(0, &b1, &b2);
        CHECK(a1 == b1 && a2 == b2, "the same inputs replay the same combat (%d/%d vs %d/%d)", a1, a2, b1, b2);
    }

    // ---------------------------------------------------------------- leaving the offline world and entering it again
    // The game loads the tables anew each time, into the same object: nothing built from the old ones may be used again
    // (b2476 crashed in TransportPath::at: the ships still sailed the first visit's freed routes). Most telling with
    // -fsanitize=address; the ship count shows it without.
    {
        const char* path = "offline_test_reenter.w3d";
        auto clean = [&] { for (const char* e : {"", ".bak", ".bak2", ".bak3", ".session-bak", ".tmp"}) remove((std::string(path) + e).c_str()); };
        clean();
        WorldData world;
        auto load = [&](std::initializer_list<uint32_t> ships) {
            world = WorldData();
            CHECK(buildSampleWorldData(world), "sample world");
            std::string routes;
            for (uint32_t e : ships) {
                GoTemplate g;
                g.entry = e; g.type = 15; g.displayId = 3015; g.data[0] = e; g.data[1] = 30; g.data[2] = 1;
                world.goIndex[e] = (uint32_t)world.goTemplates.size();
                world.goTemplates.push_back(g);
                TransportInfo t;
                t.entry = e; t.name = "ship";
                world.transports.push_back(t);
                for (int i = 0; i < 8; ++i) {
                    char l[120];
                    snprintf(l, sizeof l, "T\t%u\t%d\t0\t%.1f\t5000.0\t0.0\t%d\t%d\n", e, i, 5000.0f + i * 60.0f, i == 3 ? 2 : 0, i == 3 ? 8 : 0);
                    routes += l;
                }
            }
            CHECK(world.pathNodes.parse(routes), "routes");
            ScriptStep late;   // a script step still waiting when the player leaves
            late.delay = 1;
            world.dbScripts[kScriptGossip][900001] = {late};
        };
        auto visit = std::make_unique<Harness>();
        load({900001, 900002});
        CHECK(visit->start(world, path, err), "first visit: %s", err.c_str());
        visit->run(1000);
        CHECK(visit->session.shipCount() == 2, "the first visit's ships sail (%zu)", visit->session.shipCount());
        visit->session.world().runDbScript(kScriptGossip, 900001, nullptr, visit->session.world().player(), visit->now);
        visit->session.leaveWorld();
        visit->gs.detach();
        load({900003});
        CHECK(visit->start(world, path, err), "second visit: %s", err.c_str());
        visit->run(2000);
        CHECK(visit->session.shipCount() == 1, "the second visit's own ships sail, not the first's (%zu)", visit->session.shipCount());
        visit->session.leaveWorld();
        clean();
    }

    // ---------------------------------------------------------------- 7. save / load
    {
        h.session.save(&err);
        CHECK(fileExists(savePath), "save written: %s", err.c_str());
        const uint32_t xp = h.session.saveData().player.xp;
        const uint16_t level = h.session.saveData().player.level;
        OfflineSession s2;
        s2.setup(&data, savePath);
        CHECK(s2.open(err), "save reloaded: %s", err.c_str());
        CHECK(!s2.characters().empty(), "characters after reload");
        CHECK(s2.saveData().player.xp == xp && s2.saveData().player.level == level, "progression preserved (%u/%u)",
              s2.saveData().player.xp, s2.saveData().player.xp);
        CHECK(s2.saveData().bots[0].name == "Brom", "companion profile preserved");

        // A corrupt main file must fall back to the backup written by the previous save.
        h.session.save(&err);   // writes .bak from the previous main
        writeFile(savePath, "this is not a save");
        OfflineSession s3;
        s3.setup(&data, savePath);
        CHECK(s3.open(err), "backup recovery: %s", err.c_str());
        CHECK(s3.saveData().player.level == level, "level restored from the backup");

        // A poisoned in-memory position is never written: the save is refused
        // and neither the main file nor the .bak rotates into the bad state.
        const char* poisonPath = "offline_test_poison.w3d";
        remove(poisonPath); remove("offline_test_poison.w3d.bak"); remove("offline_test_poison.w3d.bak2"); remove("offline_test_poison.w3d.bak3"); remove("offline_test_poison.w3d.session-bak"); remove("offline_test_poison.w3d.tmp");
        auto sd = std::make_unique<OfflineSaveData>();
        sd->rosterCount = 1;
        sd->roster[0].used = true;
        sd->roster[0].name = "Poison";
        sd->roster[0].race = 1; sd->roster[0].cls = 1; sd->roster[0].level = 10;
        sd->roster[0].x = 100; sd->roster[0].y = 200; sd->roster[0].z = 10; sd->roster[0].o = 1;
        std::string perr;
        CHECK(saveOffline(poisonPath, *sd, perr), "a good save writes: %s", perr.c_str());
        CHECK(saveOffline(poisonPath, *sd, perr), "a second good save rotates the backup");
        sd->roster[0].x = std::numeric_limits<float>::quiet_NaN();
        CHECK(!saveOffline(poisonPath, *sd, perr), "a NaN position save is refused");
        CHECK(!saveOfflineAsync(poisonPath, *sd, perr), "a NaN position autosave is refused");
        sd->roster[0].x = 100;
        sd->rosterBind[0].map = 0; sd->rosterBind[0].x = std::numeric_limits<float>::infinity();
        CHECK(!saveOffline(poisonPath, *sd, perr), "an infinite bind point save is refused");
        auto loaded = std::make_unique<OfflineSaveData>();
        CHECK(loadOffline(poisonPath, *loaded, perr) && loaded->roster[0].x == 100,
              "the last good save still loads (%s)", perr.c_str());
        remove(poisonPath); remove("offline_test_poison.w3d.bak"); remove("offline_test_poison.w3d.bak2"); remove("offline_test_poison.w3d.bak3"); remove("offline_test_poison.w3d.session-bak"); remove("offline_test_poison.w3d.tmp");
    }

    // ---------------------------------------------------------------- 8. neural runtime
    {
        NeuralPolicy p;
        const uint8_t junk[16] = {0};
        CHECK(!p.loadBuffer(junk, sizeof junk), "a corrupt model is rejected");
        CHECK(!p.ready() && p.infer(nullptr) == -1, "no inference without a model");
        CHECK(nnDiv127(1270) == 10 && nnDiv127(-1270) == -10, "fixed-point rounding");
        if (golden && fileExists(golden)) {
            CHECK(p.load(golden), "model file loaded: %s", golden);
            CHECK(p.ready() && p.version() == 1, "model version");
            // Bit-exact vectors produced by the Python exporter.
            const std::string gpath = std::string(golden) + ".golden";
            if (fileExists(gpath.c_str())) {
                FILE* f = fopen(gpath.c_str(), "rb");
                char line[2048];
                int vectors = 0, mismatches = 0;
                while (f && fgets(line, sizeof line, f)) {
                    if (line[0] == '#' || line[0] == '\n') continue;
                    std::string s(line);
                    const size_t p1 = s.find('|');
                    const size_t p2 = s.find('|', p1 + 1);
                    if (p1 == std::string::npos || p2 == std::string::npos) continue;
                    int8_t in[kFeatureCount];
                    int8_t want[kActionCount];
                    int count = 0;
                    const char* c = s.c_str();
                    char* end = nullptr;
                    for (int i = 0; i < kFeatureCount; ++i) {
                        in[i] = (int8_t)std::strtol(c, &end, 10);
                        c = end;
                        if (*c == ',') ++c;
                        ++count;
                    }
                    const char* c2 = s.c_str() + p1 + 1;
                    for (int i = 0; i < kActionCount; ++i) {
                        want[i] = (int8_t)std::strtol(c2, &end, 10);
                        c2 = end;
                        if (*c2 == ',') ++c2;
                    }
                    const int arg = std::atoi(s.c_str() + p2 + 1);
                    int8_t got[kActionCount];
                    p.scores(in, got);
                    ++vectors;
                    for (int i = 0; i < kActionCount; ++i)
                        if (got[i] != want[i]) ++mismatches;
                    if (p.infer(in) != arg) ++mismatches;
                    (void)count;
                }
                if (f) fclose(f);
                CHECK(vectors > 0, "golden vectors present (%d)", vectors);
                CHECK(mismatches == 0, "bit-exact inference: %d vectors, %d mismatches", vectors, mismatches);
            } else {
                std::printf("NOTE: no golden vector file next to the model (%s)\n", gpath.c_str());
            }
            // The model must drive the Director without breaking the deterministic guarantees.
            setNeuralPolicy(&p);
            Entity* kobold = firstCreature(h.session.world(), 6);
            if (kobold) {
                teleportNextTo(h.session.world(), *kobold, 3.0f);
                h.syncMover();
                h.run(64);
                h.gs.setTarget(kobold->guid, h.now);
                h.gs.startAttack(h.now);
                h.run(15000);
                CHECK(h.session.world().player()->alive(), "neural policy: the player is still alive");
            }
            setNeuralPolicy(nullptr);
        }
    }

    // ---------------------------------------------------------------- 9. movement packet discipline
    {
        Harness m;
        std::string e2;
        CHECK(m.start(data, "offline_move.w3d", e2), "movement test session: %s", e2.c_str());
        World& w = m.session.world();
        // Clear the encounter: dead creatures do not aggro, "stay" keeps the companions in place.
        for (int i = 0; i < kMaxEntities; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3) { e->dead = true; e->respawnAtMs = m.now + 3600u * 1000u; e->moving = false; e->victim = 0; }   // (not 0: a respawn time already past brings them straight back to wander)
        }
        for (int i = 0; i < kMaxParty; ++i) w.setPartyCommand(i, 2, m.now);
        m.run(1200);
        const uint32_t idleMonster = m.monsterMoves, idlePlayer = m.playerMoves;
        m.run(1500);
        CHECK(m.monsterMoves == idleMonster, "no creature spline churn while idle (%u -> %u)", idleMonster, m.monsterMoves);
        CHECK(m.playerMoves == idlePlayer, "no companion movement while idle (%u -> %u)", idlePlayer, m.playerMoves);
        Entity* tank = w.bot(0);
        CHECK(tank != nullptr, "tank exists");
        if (tank) {
            // Keep the AI out of the way for a moment so the movement itself is what is measured.
            tank->nextDecisionMs = m.now + 100000;
            w.moveEntity(*tank, tank->x + 15.0f, tank->y + 6.0f, m.now);
            m.run(1200);
            CHECK(m.monsterMoves > idleMonster, "a moving companion sends movement (%u -> %u)", idleMonster, m.monsterMoves);
            m.run(3000);   // it reaches the target and stops
            const uint32_t afterMove = m.monsterMoves;
            m.run(1500);
            CHECK(m.monsterMoves <= afterMove + 2, "movement stops being sent when it stops (%u -> %u)", afterMove,
                  m.monsterMoves);
        }
        // #204: a standing creature that turns (its sim facing changes where it stands) is sent a
        // SetFacing, so the client model turns with it - not only companions got one before.
        {
            Entity* mob = nullptr;
            for (int i = 0; i < kMaxEntities && !mob; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && !e->petOwner && m.gs.objects.find(e->guid)) mob = e;
            }
            CHECK(mob != nullptr, "a creature for the standing-facing test");
            if (mob) {
                const Entity* pl = w.player();
                mob->dead = false; mob->hp = (int32_t)mob->maxHp; mob->victim = 0; mob->target = 0;
                mob->x = mob->homeX = pl->x + 5.0f; mob->y = mob->homeY = pl->y; mob->z = mob->homeZ = pl->z;
                mob->moving = false; mob->netMoveState = 2; mob->faction = pl->faction; mob->aiState = 0;
                mob->o = mob->homeO = mob->netO + 1.2f;   // turned where it stands; the client was last told netO
                const uint32_t facingBefore = m.playerMoves;
                m.run(1200);
                const WorldObject* seen = m.gs.objects.find(mob->guid);
                float pos[3], yaw = -99;
                if (seen) seen->positionAt(m.now, pos, &yaw);
                CHECK(m.playerMoves > facingBefore, "a standing creature's turn is sent (%u -> %u)", facingBefore, m.playerMoves);
                CHECK(seen && std::fabs(remainderf(yaw - mob->o, 6.2831853f)) < 0.05f,
                      "the client creature faces the sim way (%.2f vs %.2f)", yaw, mob->o);
                mob->dead = true; mob->respawnAtMs = m.now + 3600u * 1000u;
            }
        }
        remove("offline_move.w3d");
        remove("offline_move.w3d.bak"); remove("offline_move.w3d.bak2"); remove("offline_move.w3d.bak3"); remove("offline_move.w3d.session-bak");
    }

    // ---------------------------------------------------------------- 10. WoWVita: companions as on Microbot WoW (.z)
    {
        Harness c;
        std::string e3;
        remove("offline_comp.w3d");
        CHECK(c.start(data, "offline_comp.w3d", e3), "companion test session: %s", e3.c_str());
        World& w = c.session.world();
        c.run(500);
        CHECK(w.botCount() == 4 && c.gs.party.members.size() == 4, "four companions at the start (%d, party %d)", w.botCount(),
              (int)c.gs.party.members.size());
        w.player()->money = 100000;
        // an innkeeper next to us (any creature with UNIT_NPC_FLAG_INNKEEPER): hiring happens at one
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->alive()) inn = e;
        }
        CHECK(inn != nullptr, "a creature to be the innkeeper");
        if (!inn) return 1;
        auto keepInn = [&] { inn->displayId = nativeDisplayOf(1, 0); inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = w.player()->x + 2.0f; inn->y = w.player()->y; inn->z = w.player()->z; };
        keepInn();
        c.gs.sendChat(0, ".z add mage rdps", "", c.now);
        c.run(300);
        CHECK(w.botCount() == 4, "a full party cannot hire a fifth");
        c.gs.setTarget(w.bot(3)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z remove", "", c.now);
        c.run(300);
        CHECK(w.botCount() == 3 && c.gs.party.members.size() == 3, "remove: the targeted companion leaves (%d, party %d)",
              w.botCount(), (int)c.gs.party.members.size());
        c.gs.sendChat(0, ".z add shaman", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 3, "an Alliance player cannot hire a shaman");
        inn->npcFlags = 0;
        c.gs.sendChat(0, ".z add paladin healer female", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 3, "no innkeeper near: no hiring");
        keepInn();
        const uint32_t before = w.player()->money;
        c.gs.sendChat(0, ".z add paladin healer female", "", c.now);
        c.run(300);
        const Entity* pal = w.bot(3);
        if (!pal) { CHECK(false, "paladin fixture prerequisite failed; aborting dependent assertions"); return 1; }
        CHECK(pal && w.botProfile(3).cls == 2 && pal->botRole == (uint8_t)Role::Healer && w.botProfile(3).gender == 1,
              "add paladin healer: hired into the free slot");
        CHECK(w.player()->money == before - companionHireCost(3, w.player()->level), "the hiring fee is paid (%u -> %u)", before,
              w.player()->money);
        CHECK(std::string(companionSpecName(2, w.botProfile(3).skinLook[1])) == "magic", "a paladin healer is the magic spec");
        CHECK(c.gs.party.members.size() == 4, "the party list has the new one (%d)", (int)c.gs.party.members.size());
        bool heals = false;
        if (pal) for (uint8_t k = 0; k < pal->spellCount; ++k) heals = heals || pal->spells[k] == 639;
        CHECK(heals, "the paladin healer knows Holy Light");
        c.gs.sendChat(0, ".z stay healer", "", c.now);
        c.run(200);
        int stayHealers = 0, others = 0;
        for (int i = 0; i < kMaxParty; ++i)
            if (const Entity* b = w.bot(i)) {
                if (b->botRole == (uint8_t)Role::Healer) stayHealers += b->tacticalMode == 2;
                else others += b->tacticalMode == 2;
            }
        CHECK(stayHealers == 2 && others == 0, "stay healer: only the healers stay (%d healers, %d others)", stayHealers, others);
        c.gs.sendChat(0, ".z pause 2 not tank", "", c.now);
        c.run(100);
        CHECK(w.bot(1) && w.bot(1)->pausedUntilMs && w.bot(0) && !w.bot(0)->pausedUntilMs, "pause not tank");
        c.run(2200);
        CHECK(w.bot(1) && !w.bot(1)->pausedUntilMs, "the pause ends by itself");
        c.gs.setTarget(w.bot(2)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z set mdps", "", c.now);
        c.run(100);
        CHECK(w.bot(2) && w.bot(2)->botRole == (uint8_t)Role::Caster, "set mdps: a mage cannot be melee (stays ranged)");
        c.gs.setTarget(w.bot(3)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z set tank", "", c.now);
        c.run(100);
        CHECK(w.bot(3) && w.bot(3)->botRole == (uint8_t)Role::Tank, "set tank: the paladin tanks now");
        CHECK(std::string(companionSpecName(2, w.botProfile(3).skinLook[1])) == "might", "... and is the might spec now");
        // specs: a fire mage; an area spell hits a pack
        c.gs.setTarget(w.bot(2)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z remove", "", c.now);
        c.run(200);
        keepInn();
        c.gs.sendChat(0, ".z add mage frost", "", c.now);
        c.run(200);
        CHECK(w.bot(2) && std::string(companionSpecName(8, w.botProfile(2).skinLook[1])) == "frost", "add mage frost: the frost spec");
        bool blizzard = false;
        if (w.bot(2)) for (uint8_t k = 0; k < w.bot(2)->spellCount; ++k) blizzard = blizzard || w.bot(2)->spells[k] == 10;
        CHECK(blizzard, "a frost mage knows Blizzard");
        c.gs.sendChat(0, ".z add warrior fury tank", "", c.now);
        c.run(100);
        {   // three creatures together: Blizzard (radius 8) hits all of them
            std::vector<Entity*> pack;
            for (int i = 0; i < kMaxEntities && pack.size() < 3; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && e->alive() && e != inn) pack.push_back(e);
            }
            CHECK(pack.size() == 3, "three creatures for the area test");
            Entity* mage = w.bot(2);
            if (pack.size() == 3 && mage) {
                for (size_t k = 0; k < 3; ++k) {
                    pack[k]->x = mage->x + 20.0f + (float)k; pack[k]->y = mage->y; pack[k]->z = mage->z;
                    pack[k]->hp = (int32_t)pack[k]->maxHp; pack[k]->moving = false;
                }
                const int32_t hp1 = pack[1]->hp, hp2 = pack[2]->hp;
                mage->power = (int32_t)mage->maxPower;
                mage->castSpell = 0; mage->gcdEndMs = 0;
                CHECK(w.tryCast(*mage, 10, pack[0]->guid, c.now), "the mage casts Blizzard");
                c.run(2500);
                CHECK(pack[1]->hp < hp1 && pack[2]->hp < hp2, "Blizzard hits the ones next to its target (%d->%d, %d->%d)", hp1,
                      pack[1]->hp, hp2, pack[2]->hp);
            }
        }
        c.session.save();
        c.session.leaveWorld();
        Harness d;
        CHECK(d.start(data, "offline_comp.w3d", e3), "companion reload: %s", e3.c_str());
        d.run(300);
        CHECK(d.session.world().bot(3) && d.session.world().botProfile(3).cls == 2 &&
                  d.session.world().bot(3)->botRole == (uint8_t)Role::Tank,
              "a hired companion comes back from the save as hired");
        d.session.leaveWorld();
        remove("offline_comp.w3d");
        remove("offline_comp.w3d.bak"); remove("offline_comp.w3d.bak2"); remove("offline_comp.w3d.bak3"); remove("offline_comp.w3d.session-bak");
    }

    // ---------------------------------------------------------------- 11. WoWVita: The Basics (party size) and the innkeeper
    {
        Harness c;
        std::string e4;
        remove("offline_basics.w3d");
        c.session.setParty(false);   // "Start with 4" off: Microbot's way, the Basics decide how many
        CHECK(c.start(data, "offline_basics.w3d", e4), "basics session: %s", e4.c_str());
        World& w = c.session.world();
        c.run(300);
        CHECK(w.botCount() == 0 && c.session.companionCap() == 1, "alone, and one companion allowed (%d, cap %d)", w.botCount(),
              c.session.companionCap());
        w.player()->money = 100000;
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->alive() && e->entry != 197) inn = e;   // (197 gives a quest of its own)
        }
        if (!inn) return 1;
        inn->displayId = nativeDisplayOf(4, 0); inn->npcFlags = 0x80 | 0x2; inn->victim = 0; inn->moving = false;
        inn->x = w.player()->x + 2.0f; inn->y = w.player()->y; inn->z = w.player()->z;
        // (the client asks only units spawned with the quest giver flag: the world adds it to innkeepers' templates)
        CHECK(w.questMarkFor(inn->entry, true) == 5, "the innkeeper's mark: a yellow ! (%u)", w.questMarkFor(inn->entry, true));
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        CHECK(c.gs.gossip.open && c.gs.gossip.quests.size() == 1 && c.gs.gossip.quests[0].title == "The Basics I",
              "the innkeeper's menu lists The Basics I (%d quests)", (int)c.gs.gossip.quests.size());
        c.gs.selectGossipQuest(0, c.now);
        c.run(200);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::Details && c.gs.questDialog.title == "The Basics I" &&
                  c.gs.questDialog.money == 50,
              "the quest window: The Basics I, 50c");
        c.gs.acceptQuest(c.now);
        c.run(300);
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].id == kBasicsQuest + 1, "it is in the quest log");
        c.run(500);
        {
            auto lines = c.gs.questProgress(c.gs.questLog()[0]);
            c.run(300);
            lines = c.gs.questProgress(c.gs.questLog()[0]);
            CHECK(!lines.empty() && lines[0] == "Companion hired: 0/1", "the log shows its objective (%s)",
                  lines.empty() ? "-" : lines[0].c_str());
        }
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        size_t hire = 99;
        for (size_t k = 0; k < c.gs.gossip.options.size(); ++k)
            if (c.gs.gossip.options[k].text.find("hire") != std::string::npos) hire = k;
        CHECK(hire != 99, "the innkeeper's hire option");
        c.gs.selectGossip(hire, c.now);
        c.run(200);
        size_t druid = 0;
        for (size_t k = 0; k < c.gs.gossip.options.size(); ++k)
            if (c.gs.gossip.options[k].text.find("Druid") != std::string::npos) druid = k;
        bool noShaman = true;
        for (const auto& o : c.gs.gossip.options) noShaman = noShaman && o.text.find("Shaman") == std::string::npos;
        CHECK(noShaman && c.gs.gossip.options.size() == 6, "five Night Elf classes and back (%d)", (int)c.gs.gossip.options.size());
        c.gs.selectGossip(druid, c.now);
        c.run(200);
        CHECK(c.gs.gossip.options.size() == 5 && c.gs.gossip.options[0].text.find(" - ") != std::string::npos,
              "a druid's four roles with the fee, and back");
        c.gs.selectGossip(0, c.now);   // tank
        c.run(300);
        CHECK(w.bot(0) && w.botProfile(0).cls == 11 && w.bot(0)->botRole == (uint8_t)Role::Tank, "the innkeeper hired a druid tank");
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].complete, "The Basics I is complete in the log");
        if (w.bot(0)) {
            const uint8_t race = w.botProfile(0).race;
            CHECK(c.receivedDialogue(companionDialogue(CompanionDialogue::HireAccepted, race)), "hiring delivers original racial dialogue packet");
            c.dialoguePackets.clear();
            c.gs.sendChat(0, ".z stay", "", c.now);
            c.run(200);
            int previous = -1;
            for (unsigned attempt = 0; attempt < 12; ++attempt) {
                if (attempt) {
                    c.dialoguePackets.clear();
                    c.gs.sendChat(0, ".z stay", "", c.now);
                    c.run(200);
                }
                int selected = -1;
                for (unsigned v = 0; v < companionDialogueVariantCount(CompanionDialogue::CommandAffirmative, race); ++v)
                    if (c.receivedDialogue(companionDialogue(CompanionDialogue::CommandAffirmative, race, v))) selected = static_cast<int>(v);
                CHECK(selected >= 0, "accepted order delivers racial dialogue packet");
                CHECK(selected != previous, "consecutive order variants differ");
                previous = selected;
            }
            c.dialoguePackets.clear();
            c.gs.sendChat(0, ".z invalidorder", "", c.now);
            c.run(200);
            for (unsigned v = 0; v < companionDialogueVariantCount(CompanionDialogue::CommandAffirmative, race); ++v)
                CHECK(!c.receivedDialogue(companionDialogue(CompanionDialogue::CommandAffirmative, race, v)), "invalid order does not acknowledge");
        }
        c.gs.sendChat(0, ".z add priest", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 1, "the second needs The Basics");
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        // menu icon 4 (DIALOG_STATUS_REWARD_REP, PrepareQuestMenu); 7 is only the overhead mark
        CHECK(c.gs.gossip.quests.size() == 1 && c.gs.gossip.quests[0].icon == 4, "the menu: The Basics I to hand in");
        c.gs.selectGossipQuest(0, c.now);
        c.run(200);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::OfferReward, "the reward window");
        const uint32_t money0 = w.player()->money;
        c.gs.completeQuest(0, c.now);
        c.run(300);
        CHECK(c.session.basicsDoneForTest() == 1 && c.gs.questLog().empty(), "The Basics I handed in");
        CHECK(w.player()->money == money0 + 50, "its 50c");
        c.session.save();
        c.session.leaveWorld();
        Harness d;
        CHECK(d.start(data, "offline_basics.w3d", e4), "basics reload: %s", e4.c_str());
        d.run(300);
        CHECK(d.session.basicsDoneForTest() == 1, "The Basics I stays done after a reload");
        d.session.leaveWorld();
        c.session.leaveWorld();
        remove("offline_basics.w3d");
        remove("offline_basics.w3d.bak"); remove("offline_basics.w3d.bak2"); remove("offline_basics.w3d.bak3"); remove("offline_basics.w3d.session-bak");
    }

    // ---------------------------------------------------------------- 12. WoWVita: a quest of the pack, from giver to reward
    {
        Harness c;
        std::string e5;
        remove("offline_quest.w3d");
        CHECK(c.start(data, "offline_quest.w3d", e5), "quest session: %s", e5.c_str());
        World& w = c.session.world();
        c.run(1500);
        Entity* giver = nullptr;
        for (int i = 0; i < kMaxEntities && !giver; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->entry == 197) giver = e;
        }
        CHECK(giver != nullptr, "the quest giver (197) is in the world");
        if (!giver) return 1;
        giver->x = w.player()->x + 2.0f; giver->y = w.player()->y; giver->z = w.player()->z; giver->moving = false;
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 5, "it shows a yellow ! (%u)", c.gs.questGiverStatus(giver->guid));
        c.gs.talkTo(giver->guid, c.now);
        c.run(300);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::Details && c.gs.questDialog.quest == 7,
              "one quest: its window at once (kind %d)", (int)c.gs.questDialog.kind);
        c.gs.acceptQuest(c.now);
        c.run(300);
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].id == 7, "accepted: in the log");
        int killed = 0;
        Entity* kobold = nullptr;
        for (int i = 0; i < kMaxEntities && !kobold; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->entry == 6 && e->alive()) kobold = e;
        }
        for (; kobold && killed < 5; ++killed) {   // the same one five times (back to life between)
            kobold->dead = false; kobold->hp = (int32_t)kobold->maxHp;
            w.applyDamage(*w.player(), *kobold, 100000, 0, 0, c.now);
            c.run(100);
        }
        c.run(500);
        CHECK(killed == 5 && !c.gs.questLog().empty() && c.gs.questLog()[0].kills[0] == 5 && c.gs.questLog()[0].complete,
              "five kobolds: 5/5, complete (killed %d)", killed);
        CHECK(c.gs.questUpdates >= 5, "progress lines (%u)", (unsigned)c.gs.questUpdates);
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 7, "the giver shows a yellow ? (%u)", c.gs.questGiverStatus(giver->guid));
        const uint32_t lvlXp = w.player()->levelXp, lvl = w.player()->level, money0 = w.player()->money;
        c.gs.talkTo(giver->guid, c.now);
        c.run(300);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::OfferReward, "its reward window (kind %d)", (int)c.gs.questDialog.kind);
        c.gs.completeQuest(0, c.now);
        c.run(300);
        CHECK(c.gs.questLog().empty() && w.questDone(7), "handed in");
        CHECK(w.player()->money == money0 + 100, "its money");
        CHECK(w.player()->level > lvl || w.player()->levelXp > lvlXp, "its experience");
        CHECK(w.countPlayerItem(2589) >= 3, "its items");
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 0, "done once: no mark any more (%u)", c.gs.questGiverStatus(giver->guid));
        c.session.leaveWorld();
        remove("offline_quest.w3d");
        remove("offline_quest.w3d.bak"); remove("offline_quest.w3d.bak2"); remove("offline_quest.w3d.bak3"); remove("offline_quest.w3d.session-bak");
    }

    {   // WoWVita: the weather - a zone with game_weather chances gets SMSG_WEATHER when the client names it (vMaNGOS Weather)
        WorldData& wd = data;   // (not copyable: the sample's own, the zone added for this block)
        ZoneWeather z;
        for (auto& season : z.chance) { season[0] = 100; season[1] = 0; season[2] = 0; }
        wd.weather[12] = z;
        Harness wx;
        std::string werr;
        remove("offline_weather.w3d");
        CHECK(wx.start(wd, "offline_weather.w3d", werr), "weather: login (%s)", werr.c_str());
        wx.run(200);
        const uint32_t before = wx.gs.weather.updates;
        Writer zu;
        zu.u32(12);
        wx.wc.packetSink(0x1F4, zu.b);   // CMSG_ZONEUPDATE: Elwynn
        wx.run(300);
        CHECK(wx.gs.weather.updates > before && wx.gs.weather.instant, "weather: sent on entering the zone (%u updates)", (unsigned)wx.gs.weather.updates);
        CHECK(wx.gs.weather.type == 0 || (wx.gs.weather.type == 1 && wx.gs.weather.grade > 0 && wx.gs.weather.grade <= 1.0f),
              "weather: fine or rain only here (type %u grade %.2f)", (unsigned)wx.gs.weather.type, wx.gs.weather.grade);
        zu.b.clear();
        zu.u32(40);   // Westfall: no chances there - fine
        wx.wc.packetSink(0x1F4, zu.b);
        wx.run(300);
        CHECK(wx.gs.weather.type == 0, "weather: a zone without chances is fine (type %u)", (unsigned)wx.gs.weather.type);
        wx.session.leaveWorld();
        remove("offline_weather.w3d");
        remove("offline_weather.w3d.bak"); remove("offline_weather.w3d.bak2"); remove("offline_weather.w3d.bak3"); remove("offline_weather.w3d.session-bak");
        wd.weather.erase(12);
    }

    h.session.leaveWorld();
    remove(savePath);
    remove("offline_test_save.w3d.bak"); remove("offline_test_save.w3d.bak2"); remove("offline_test_save.w3d.bak3"); remove("offline_test_save.w3d.session-bak");

    std::printf("OFFLINE CORE: %d checks, %d failed -> %s\n", g_ok + g_fail, g_fail, g_fail ? "FAIL" : "PASS");
    {
        Harness diagnostic;
        std::string diagnosticError;
        const bool started = diagnostic.start(data, "offline_dialogue_diagnostic.w3d", diagnosticError);
        CHECK(started, "dialogue diagnostic fixture login");
        if (started) {
            const auto diagnosticMoney = diagnostic.session.world().player()->money;
            const auto diagnosticBots = diagnostic.session.world().botCount();
            diagnostic.gs.sendChat(0, ".dbg dialoguetest", "", diagnostic.now);
            diagnostic.run(200);
            bool diagnosticPassed = false;
            for (const auto& line : diagnostic.gs.chat) {
                if (line.text.find("dialoguetest: ") != std::string::npos) {
                    std::printf("%s\n", line.text.c_str());
                    diagnosticPassed = line.text.find(", 0 failed; 944 lines") != std::string::npos;
                }
            }
            CHECK(diagnosticPassed, "isolated dialogue diagnostic through client chat");
            CHECK(diagnostic.session.world().player()->money == diagnosticMoney && diagnostic.session.world().botCount() == diagnosticBots,
                  "diagnostic leaves live money and party unchanged");
        
        }
        remove("offline_dialogue_diagnostic.w3d");
        remove("offline_dialogue_diagnostic.w3d.bak"); remove("offline_dialogue_diagnostic.w3d.bak2"); remove("offline_dialogue_diagnostic.w3d.bak3"); remove("offline_dialogue_diagnostic.w3d.session-bak");
    }
    return g_fail != 0;
}
