#include "../src/conv.h"
#include <cassert>
#include <iostream>
using namespace w3d;
// Isolated test accessor for synthetic in-memory DBC records.
uint32_t DbcTable::u32(uint32_t r, uint32_t f) const {
    uint32_t v;
    std::memcpy(&v, b.data()+20+r*recSize+4*f, 4);
    return v;
}
int main() {
    const uint32_t raw[6][41] = {
        {1, 257, 38, 39, 40, 0, 25, 2362, 117, 6948, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 9891, 9892, 10141, 0xffffffffu, 1542, 18730, 2473, 6418, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 4, 7, 8, 0xffffffffu, 21, 14, 0, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0},
        {79, 513, 45, 43, 44, 6948, 2361, 159, 2070, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 3265, 10272, 9937, 6418, 8690, 18084, 6353, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 4, 8, 7, 0, 17, 0, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0},
        {9, 1025, 49, 47, 48, 2947, 2092, 2070, 0, 6948, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 9906, 9915, 9913, 16754, 6442, 6353, 0xffffffffu, 6418, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 4, 8, 7, 25, 13, 0, 0xffffffffu, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0},
        {11, 1281, 6098, 52, 53, 51, 36, 159, 2070, 0, 6948, 0xffffffffu, 0xffffffffu, 0xffffffffu, 12679, 9945, 9944, 9946, 5194, 18084, 6353, 0xffffffffu, 6418, 0xffffffffu, 0xffffffffu, 0xffffffffu, 20, 7, 4, 8, 21, 0, 0, 0xffffffffu, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0},
        {10, 2049, 56, 1395, 55, 35, 6096, 2070, 159, 0, 6948, 0xffffffffu, 0, 0xffffffffu, 12647, 9924, 9929, 472, 2163, 6353, 18084, 0xffffffffu, 6418, 0xffffffffu, 0xffffffffu, 0xffffffffu, 20, 7, 8, 17, 4, 0, 0, 0xffffffffu, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0},
        {12, 2305, 57, 6097, 1396, 2092, 59, 0, 4604, 159, 6948, 0xffffffffu, 0xffffffffu, 0xffffffffu, 12645, 2470, 3260, 6442, 3261, 0xffffffffu, 15852, 18084, 6418, 0xffffffffu, 0xffffffffu, 0xffffffffu, 20, 4, 7, 13, 8, 0xffffffffu, 0, 0, 0, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0, 0}
    };
    const std::vector<std::pair<uint32_t,uint32_t>> expected[] = {
        {{9891,4},{9892,7},{10141,8},{1542,21},{18730,14}},
        {{3265,4},{10272,8},{9937,7},{8690,17}},
        {{9906,4},{9915,8},{9913,7},{16754,25},{6442,13}},
        {{12679,20},{9945,7},{9944,4},{9946,8},{5194,21}},
        {{12647,20},{9924,7},{9929,8},{472,17},{2163,4}},
        {{12645,20},{2470,4},{3260,7},{6442,13},{3261,8}}
    };
    for (unsigned fields : {38u,41u}) for (bool poison : {false,true}) {
        DbcTable t; t.fields=fields; t.records=6; t.recSize=fields*4;
        t.b.resize(20+t.records*t.recSize);
        for (unsigned r=0;r<6;++r) {
            auto* dst=t.b.data()+20+r*t.recSize;
            std::memcpy(dst,raw[r],t.recSize);
            if (fields==41 && poison) {
                const uint32_t tail[]={7,9892,8};
                std::memcpy(dst+38*4,tail,sizeof tail);
            }
        }
        assert(startOutfitLayout(t));
        for (unsigned r=0;r<6;++r) {
            std::vector<std::pair<uint32_t,uint32_t>> actual;
            for (unsigned k=0;k<12;++k) {
                StartOutfitItem e{};
                if (startOutfitItem(t,r,k,e)) {
                    assert(e.item==raw[r][2+k]);
                    actual.emplace_back(e.display,e.inventory);
                }
            }
            assert(actual==expected[r]);
            StartOutfitItem e{};
            assert(!startOutfitItem(t,r,12,e));
        }
        StartOutfitItem e{};
        assert(!startOutfitItem(t,6,0,e));
        std::cout << fields << " fields, poison=" << poison << ": six outfits PASS\n";
    }
    DbcTable bad; bad.fields=40; bad.records=1;
    StartOutfitItem e{};
    assert(!startOutfitLayout(bad));
    assert(!startOutfitItem(bad,0,0,e));
}
