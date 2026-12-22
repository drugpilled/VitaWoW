// #175: the spellbook Book tab's list rules (spellbook_filter.hpp) - recipes belong to the
// Crafting tab, and "All ranks" off keeps only the highest known rank of each spell.
#include <cstdio>
#include <string>
#include <vector>

#include "spellbook_filter.hpp"

static int checks = 0, failures = 0;
#define CHECK(cond, msg) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL: %s\n", msg); } } while (0)

using spellbook::Entry;
using spellbook::filter;
using spellbook::rankNumber;

static Entry e(uint32_t id, const char* name, int rank = 0, bool passive = false, bool recipe = false) {
    Entry x;
    x.id = id;
    x.name = name;
    x.rank = rank;
    x.passive = passive;
    x.recipe = recipe;
    return x;
}

static bool has(const std::vector<uint32_t>& v, uint32_t id) {
    for (uint32_t x : v) if (x == id) return true;
    return false;
}

int main() {
    // rank text -> number, any language; no number -> 0
    CHECK(rankNumber("Rank 1") == 1, "Rank 1");
    CHECK(rankNumber("Rank 10") == 10, "Rank 10 is ten, not one");
    CHECK(rankNumber("\xD0\xA0\xD0\xB0\xD0\xBD\xD0\xB3 3") == 3, "localized rank text");   // "Ранг 3"
    CHECK(rankNumber("") == 0, "empty rank");
    CHECK(rankNumber("Apprentice") == 0, "word rank has no number");
    CHECK(rankNumber("Rank 2 ") == 2, "trailing space");

    // a mage-ish book: Attack pinned, Fireball ranks 1/2/10, Frostbolt 1, a recipe, Disenchant
    Entry attack = e(6603, "Attack");
    attack.pinned = true;
    const std::vector<Entry> book = {
        attack,
        e(2538, "Charred Wolf Meat", 0, false, true),       // cooking recipe: Crafting tab only
        e(13262, "Disenchant"),                             // profession spell, not a recipe: stays
        e(133, "Fireball", 1),
        e(143, "Fireball", 2),
        e(10151, "Fireball", 10),
        e(116, "Frostbolt", 1),
    };
    const std::vector<uint32_t> all = filter(book, true);
    CHECK(all.size() == 6, "all ranks: everything but the recipe");
    CHECK(!has(all, 2538), "recipe hidden from Book even with all ranks on");
    CHECK(has(all, 13262), "Disenchant stays in Book");
    CHECK(has(all, 133) && has(all, 143) && has(all, 10151), "all Fireball ranks shown");

    const std::vector<uint32_t> top = filter(book, false);
    CHECK(top.size() == 4, "highest only: Attack, Disenchant, Fireball 10, Frostbolt 1");
    CHECK(has(top, 10151) && !has(top, 133) && !has(top, 143), "only the highest Fireball rank");
    CHECK(has(top, 6603) && top[0] == 6603, "Attack pinned first");
    CHECK(!has(top, 2538), "recipe hidden from Book with all ranks off too");

    // distinct spells sharing a name and the top rank both stay (two "Shoot"s)
    const std::vector<Entry> shoots = {e(2480, "Shoot"), e(5019, "Shoot"), e(75, "Auto Shot")};
    CHECK(filter(shoots, false).size() == 3, "same name, same top rank: both stay");

    // a passive never swallows an active spell of the same name, and ranks of the passive collapse
    const std::vector<Entry> mixed = {
        e(100, "Inner Fire", 1), e(101, "Inner Fire", 2),
        e(200, "Inner Fire", 1, true), e(201, "Inner Fire", 3, true),
    };
    const std::vector<uint32_t> m = filter(mixed, false);
    CHECK(m.size() == 2 && has(m, 101) && has(m, 201), "active and passive groups collapse separately");

    // similar names are different spells: no collapsing across names
    const std::vector<Entry> similar = {
        e(1, "Fireball", 1), e(2, "Fire Blast", 1), e(3, "Fireball", 2), e(4, "Fire Blast", 2),
    };
    const std::vector<uint32_t> s = filter(similar, false);
    CHECK(s.size() == 2 && has(s, 3) && has(s, 4), "Fireball and Fire Blast keep their own top rank");

    // an unranked spell beside ranked ones of the same name: the ranked top wins
    const std::vector<Entry> unranked = {e(1, "Renew"), e(2, "Renew", 1), e(3, "Renew", 2)};
    const std::vector<uint32_t> u = filter(unranked, false);
    CHECK(u.size() == 1 && has(u, 3), "unranked copy drops under the highest rank");

    // order is preserved (the caller sorted by name, then rank)
    CHECK(top[1] == 13262 && top[2] == 10151 && top[3] == 116, "order preserved after filtering");

    std::printf("spellbook_filter_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
