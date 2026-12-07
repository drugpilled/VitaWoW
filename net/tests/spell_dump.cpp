// Dump: class spells (and talents) using a given aura/effect:  spell_dump pack.w3do A<aura> | E<effect>
#include "offline/offline_core.hpp"
#include "offline/offline_data.hpp"
#include <set>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace w3n; using namespace w3n::offline;
int main(int argc, char** argv) {
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { printf("load: %s\n", err.c_str()); return 1; }
    const std::set<int> cls = {26,256,257,594,267,184,50,163,51,253,38,39,56,613,78,373,374,375,237,8,6,355,354,593,573,574,134};
    for (int a = 2; a < argc; ++a) {
        if (!strncmp(argv[a],"ALLE:",5)) { const uint32_t n = (uint32_t)atoi(argv[a]+5); for (auto& s : data.spellInfos) for (int k=0;k<3;++k) if (s.effect[k]==n) printf("%u %s %s k%d a%u b%d m%d t%u\n", s.id, s.name.c_str(), s.rank.c_str(), k, s.aura[k], s.basePoints[k], s.miscValue[k], s.triggerSpell[k]); continue; }
        if (!strncmp(argv[a],"N:",2)) { printf("== %s\n", argv[a]); for (auto& s : data.spellInfos) if (s.name == argv[a]+2) { printf("%u %s %s fam%u fl%llx proc%x ch%u:", s.id, s.name.c_str(), s.rank.c_str(), s.family, (unsigned long long)s.familyFlags, s.procFlags, s.procChance); for (int k=0;k<3;++k) if (s.effect[k]) printf(" [e%u a%u b%d m%d t%u tA%u tB%u]", s.effect[k], s.aura[k], s.basePoints[k], s.miscValue[k], s.triggerSpell[k], s.targetA[k], s.targetB[k]); printf("\n"); } continue; }
        const bool isA = argv[a][0] == 'A'; const uint32_t n = (uint32_t)atoi(argv[a] + 1);
        printf("== %s\n", argv[a]);
        for (auto& [sp, ab] : data.skillBySpell) {
            if (!ab.classMask || !cls.count(ab.skill)) continue;
            auto it = data.spellInfoIndex.find(sp); if (it == data.spellInfoIndex.end()) continue;
            const SpellInfo& s = data.spellInfos[it->second];
            for (int k = 0; k < 3; ++k) if (isA ? (s.effect[k] == 6 && s.aura[k] == n) : (s.effect[k] == n))
                printf("%u %s %s k%d eff%u aura%u base%d misc%d trig%u fam%u fl%llx\n", s.id, s.name.c_str(), s.rank.c_str(), k, s.effect[k], s.aura[k], s.basePoints[k], s.miscValue[k], s.triggerSpell[k], s.family, (unsigned long long)s.familyFlags);
        }
    }
}
