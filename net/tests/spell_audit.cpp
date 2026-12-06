// Audit: which (effect, aura) pairs do the player classes' spells and talents use? (class skill lines of the pack)
#include "offline/offline_core.hpp"
#include "offline/offline_data.hpp"
#include <map>
#include <set>
#include <cstdio>
using namespace w3n; using namespace w3n::offline;
int main(int argc, char** argv) {
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { printf("load: %s\n", err.c_str()); return 1; }
    const std::set<int> cls = {26,256,257,594,267,184,50,163,51,253,38,39,56,613,78,373,374,375,237,8,6,355,354,593,573,574,134};
    std::set<uint32_t> spells;
    for (auto& [sp, ab] : data.skillBySpell) if (ab.classMask && cls.count(ab.skill)) spells.insert(sp);
    printf("class spells %zu\n", spells.size());
    std::map<std::pair<uint32_t,uint32_t>, std::vector<std::string>> pairs;
    for (uint32_t id : spells) {
        auto it = data.spellInfoIndex.find(id); if (it == data.spellInfoIndex.end()) continue;
        const SpellInfo& s = data.spellInfos[it->second];
        for (int k = 0; k < 3; ++k) if (s.effect[k]) {
            auto& v = pairs[{s.effect[k], s.effect[k] == 6 || s.effect[k] == 35 || s.effect[k]==27 ? s.aura[k] : 0}];
            if (v.size() < 4) v.push_back(s.name + " " + s.rank + " #" + std::to_string(id));
            else if (v.size() == 4) v.push_back("...");
        }
    }
    for (auto& [pr, v] : pairs) { printf("E%u A%u (n):", pr.first, pr.second); for (auto& n : v) printf(" | %s", n.c_str()); printf("\n"); }
}
