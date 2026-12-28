// cache_bounds_test — Tier 0 G09: unbounded caches / objects / text expansion.
// Hostile-server shapes: distinct-id floods, unsolicited query answers that
// mint or overwrite names, overlong strings, quadratic text expansion/wrap,
// and name-query amplification from one channel-list packet.
#include <cstdio>
#include <string>

#include "../bounded_cache.hpp"
#include "../game.hpp"
#include "../text.hpp"

using namespace w3n;

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static void createUnit(GameSession& s, uint64_t guid, uint32_t ms) {
    Writer w;
    w.u32(1); w.u8(0); w.u8(3); w.packedGuid(guid); w.u8(3);   // CREATE2, unit
    w.u8(0x60);                                                // LIVING | HAS_POSITION
    w.u32(0); w.u32(0); w.f32(0); w.f32(0); w.f32(0); w.f32(0); w.u32(0);
    for (int k = 0; k < 6; ++k) w.f32(7);
    w.u8(1); w.u32(0x9); w.u32((uint32_t)guid); w.u32((uint32_t)(guid >> 32)); w.u32(0x3);
    s.handle(0x0A9, w.b, ms);
}

int main() {
    // ---- bounded containers: FIFO eviction, first-wins
    {
        BoundedMap<uint32_t, std::string> m{3};
        m.put(1, "a"); m.put(2, "b"); m.put(3, "c"); m.put(4, "d");
        CHECK(m.size() == 3 && !m.count(1) && m.count(4), "map evicts oldest past cap");
        CHECK(!m.putIfAbsent(4, "evil") && m.find(4)->second == "d", "putIfAbsent keeps first");
        BoundedSet<uint32_t> set{2};
        set.insert(1); set.insert(2); set.insert(3);
        CHECK(set.size() == 2 && !set.count(1) && set.count(3), "set evicts oldest past cap");
    }

    // ---- text expansion: linear shape, bounded output, capped name
    {
        std::string hostile;
        for (int i = 0; i < 16000; ++i) hostile += "$g";   // no ':' / ';' anywhere
        const std::string out = expandQuestText(hostile, "Hero");
        CHECK(out.size() <= kMaxBodyBytes, "$g flood output bounded (%zu)", out.size());
        std::string ns;
        for (int i = 0; i < 16000; ++i) ns += "$N";
        const std::string out2 = expandQuestText(ns, std::string(64000, 'x'));
        CHECK(out2.size() <= kMaxBodyBytes, "$N amplification bounded (%zu)", out2.size());
        CHECK(expandQuestText("Hi $N, $g brother:sister;.$BGo $C of $R.", "Hero") ==
                  "Hi Hero, brother.\nGo adventurer of traveller.",
              "normal expansion unchanged");
        CHECK(expandQuestText("$g:empty;$g a:b;", "Hero") == "a", "gender edges");
        CHECK(expandQuestText("$g empty:full;", "Hero") == "empty", "gender first form");
        const auto lines = wrapText(std::string(100000, 'x'), 40, 1);
        bool fits = lines.size() <= 512;
        for (const auto& l : lines) fits = fits && l.size() <= 40;
        CHECK(fits, "spaceless wrap bounded and fits (%zu lines)", lines.size());
        std::string links;
        for (int i = 0; i < 4000; ++i) links += "|Hitem:123";
        CHECK(itemLinks(links).empty(), "unterminated links: none, no quadratic rescan");
        std::string many;
        for (int i = 0; i < 200; ++i) many += "|Hitem:7:0|h[Thing]|h ";
        CHECK(itemLinks(many).size() == 32, "links capped at 32 (%zu)", itemLinks(many).size());
        CHECK(stripWowCodes(std::string(60000, 'y')).size() <= kMaxBodyBytes, "stripWowCodes bounded");
        CHECK(capUtf8(std::string(500, 'n'), kMaxNameBytes).size() == kMaxNameBytes, "name cap");
    }

    // ---- object table: distinct-GUID flood is capped, self and newest survive
    {
        GameSession s;
        const uint64_t me = 0x77;
        s.objects.setSelf(me);
        createUnit(s, me, 100);
        for (uint64_t g = 0x1000; g < 0x1000 + 9000; ++g) createUnit(s, g, 100);
        CHECK(s.objects.all().size() <= ObjectTable::kMaxObjects, "objects capped (%zu)", s.objects.all().size());
        CHECK(s.objects.find(me) != nullptr, "self never evicted");
        CHECK(s.objects.find(0x1000 + 8999) != nullptr, "newest object kept");
        CHECK(s.objects.find(0x1000) == nullptr, "oldest object evicted");
    }

    // ---- query answers: unsolicited ignored, solicited capped, first stands
    {
        GameSession s;
        const uint64_t other = 0x4242;
        Writer name;
        name.u64(other); name.cstr("Mallory");
        s.handle(0x051, name.b, 100);   // SMSG_NAME_QUERY_RESPONSE, never asked
        CHECK(s.objects.nameOf(other).empty(), "unsolicited player name ignored");
        s.objects.noteNameQuery(other);
        Writer longName;
        longName.u64(other); longName.cstr(std::string(60000, 'A'));
        s.handle(0x051, longName.b, 101);
        CHECK(s.objects.nameOf(other).size() == kMaxNameBytes, "solicited name capped (%zu)", s.objects.nameOf(other).size());
        s.objects.noteNameQuery(other);
        s.handle(0x051, name.b, 102);
        CHECK(s.objects.nameOf(other).size() == kMaxNameBytes, "known name does not change");

        Writer creature;
        creature.u32(1234); creature.cstr("Hogger"); creature.cstr(""); creature.cstr(""); creature.cstr("");
        creature.cstr("Armorer"); creature.u32(0); creature.u32(7); creature.u32(0); creature.u32(0);
        s.handle(0x061, creature.b, 103);
        CHECK(!s.objects.hasCreatureInfo(1234), "unsolicited creature answer ignored");
        s.objects.noteCreatureQuery(1234);
        s.handle(0x061, creature.b, 104);
        CHECK(s.objects.hasCreatureInfo(1234), "solicited creature answer cached");

        Writer go;
        go.u32(55); go.u32(9); go.u32(1); go.cstr("Sign"); go.cstr(""); go.cstr(""); go.cstr("");
        for (int k = 0; k < 24; ++k) go.u32(0);
        s.handle(0x05F, go.b, 105);
        CHECK(!s.objects.hasGameObjectInfo(55), "unsolicited gameobject answer ignored");
        s.objects.noteGameObjectQuery(55);
        s.handle(0x05F, go.b, 106);
        CHECK(s.objects.hasGameObjectInfo(55), "solicited gameobject answer cached");

        // pet names: unsolicited cannot mint/rename; a solicited re-ask (rename) can
        CHECK(!s.objects.setPetName(9, "Evil"), "unsolicited pet name ignored");
        s.objects.notePetNameQuery(9);
        CHECK(s.objects.setPetName(9, std::string(60000, 'P')), "solicited pet name accepted");
        CHECK(!s.objects.setPetName(9, "Evil"), "unsolicited pet rename ignored");

        // guild names
        Writer guild;
        guild.u32(77); guild.cstr("Knights");
        for (int i = 0; i < 10; ++i) guild.cstr("");
        s.handle(0x055, guild.b, 107);
        CHECK(s.guildNameOf(77).empty(), "unsolicited guild name ignored");

        // item / quest / page / mail-text answers
        Writer item;
        item.u32(7073); item.u32(7); item.u32(0); item.cstr("Broken Fang");
        s.handle(0x058, item.b, 108);
        CHECK(s.itemInfoIfKnown(7073) == nullptr, "unsolicited item answer ignored");
        Writer page;
        page.u32(31); page.cstr("Once upon a time"); page.u32(0);
        s.handle(0x05B, page.b, 109);
        CHECK(s.pageText(31, nullptr, 110) == nullptr, "unsolicited page ignored (asks instead)");
        Writer mailText;
        mailText.u32(41); mailText.cstr("Dear hero");
        s.handle(0x244, mailText.b, 111);
        CHECK(s.mailText(41, 1, 112) == nullptr, "unsolicited mail text ignored (asks instead)");
    }

    // ---- name-query amplification: one channel list, batched sends
    {
        GameSession s;
        int nameQueries = 0;
        s.tap = [&](uint32_t, int dir, uint16_t op, const Bytes&) {
            if (dir == 1 && op == 0x050) ++nameQueries;
        };
        Writer list;
        list.cstr("General"); list.u8(0); list.u32(512);
        for (uint64_t g = 1; g <= 512; ++g) { list.u64(g); list.u8(0); }
        s.handle(0x09B, list.b, 1000);   // SMSG_CHANNEL_LIST
        CHECK(nameQueries == 0, "no name queries inside the channel-list handler (%d)", nameQueries);
        s.update(1001);
        CHECK(nameQueries > 0 && nameQueries <= 8, "first update sends at most 8 name queries (%d)", nameQueries);
        const int afterFirst = nameQueries;
        s.update(1002);
        CHECK(nameQueries - afterFirst <= 8, "second update sends at most 8 more (%d)", nameQueries - afterFirst);
        // chat storage caps: an overlong channel name / monster name cannot stick
        CHECK(!s.chat.empty() && s.chat.back().text.size() <= kMaxChatBytes, "channel list line capped");
    }

    // ---- cooldown flood: one packet, bounded processing
    {
        GameSession s;
        Writer mine;
        mine.u64(0);   // self guid is 0 in a bare session; the handler requires g == self_
        for (uint32_t spell = 1; spell <= 8000; ++spell) { mine.u32(spell); mine.u32(60000); }
        s.handle(0x134, mine.b, 1000);   // SMSG_SPELL_COOLDOWN
        CHECK(s.cooldownLeftMs(1, 1000) > 0, "cooldown packet applied");
        CHECK(s.cooldownLeftMs(8000, 1000) == 0, "cooldown packet processing capped");
    }

    std::printf("CACHE BOUNDS: %s (%d ok, %d fail)\n", g_fail ? "FAIL" : "PASS", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
