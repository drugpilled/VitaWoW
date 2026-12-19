#include "../source/terrain_selftest.hpp"
#include <cstdio>

int main() {
    const auto result=terrain_guard::runSelfTest([](const char* name){std::printf("FAIL: %s\n",name);});
    std::printf("Terrain readiness: %d checks, %d failures\n",result.checks,result.failures);
    return result.failures!=0;
}
