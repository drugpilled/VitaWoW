#pragma once
// WoWVita (#175): what the spellbook's Book tab lists.
//
// Two rules, both plain:
//  - Crafting recipes never show in the Book tab: they already live in the Crafting tab, so listing
//    them in both just buries the real spells. A spell counts as a recipe exactly when the Crafting
//    tab lists it (recipes.txt), so profession spells that are not recipes - Disenchant, the
//    profession openers - stay in the Book, as in the original game. If recipes.txt is missing the
//    Crafting tab is empty and nothing is hidden: a recipe must stay reachable somewhere.
//  - With "All ranks" off, each spell shows only its highest known rank, like the later games'
//    spellbook; with it on, every rank shows, like the original. Ranks are grouped by exact name
//    (and passive-ness: a passive never swallows an active spell of the same name), because the
//    converted spell data carries name + rank text but no spell-chain table. Spells that share a
//    name and the top rank (two different "Shoot"s, say) all stay: only strictly lower ranks go.
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace spellbook {

// "Rank 10" -> 10, "Ранг 3" -> 3, "" / "Apprentice" -> 0. The number is the trailing integer of the
// rank text, whatever language the text is in.
inline int rankNumber(const std::string& rank) {
    size_t end = rank.size();
    while (end > 0 && (rank[end - 1] == ' ' || rank[end - 1] == '\t')) --end;
    size_t begin = end;
    while (begin > 0 && rank[begin - 1] >= '0' && rank[begin - 1] <= '9') --begin;
    if (begin == end) return 0;
    int n = 0;
    for (size_t i = begin; i < end; ++i) n = n * 10 + (rank[i] - '0');
    return n;
}

struct Entry {
    uint32_t id = 0;
    std::string name;
    int rank = 0;          // rankNumber() of the rank text; 0 = no numbered rank
    bool passive = false;
    bool recipe = false;   // listed in the Crafting tab
    bool pinned = false;   // always shown first (Attack): never grouped, never hidden
};

// The Book tab's list, in the order given (the caller sorts by name, then rank).
inline std::vector<uint32_t> filter(const std::vector<Entry>& entries, bool showAllRanks) {
    std::unordered_map<std::string, int> topRank;   // name + passive flag -> highest known rank
    if (!showAllRanks)
        for (const Entry& e : entries) {
            if (e.pinned || e.recipe) continue;
            std::string key = e.name;
            key.push_back(e.passive ? '\1' : '\0');
            auto it = topRank.find(key);
            if (it == topRank.end() || e.rank > it->second) topRank[key] = e.rank;
        }
    std::vector<uint32_t> out;
    for (const Entry& e : entries) {
        if (e.recipe && !e.pinned) continue;
        if (!showAllRanks && !e.pinned) {
            std::string key = e.name;
            key.push_back(e.passive ? '\1' : '\0');
            auto it = topRank.find(key);
            if (it != topRank.end() && e.rank < it->second) continue;
        }
        out.push_back(e.id);
    }
    return out;
}

}  // namespace spellbook
