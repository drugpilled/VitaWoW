// companion_keys_test.cpp — emotes bind to the L2/R2 companion key slots like orders,
// persist in the same file format, and old saves (orders only) still load.
#include "../source/companion_keys.hpp"

#include <cstdio>
#include <string>

int main() {
    unsigned count = 0, failed = 0;
    auto check = [&](bool ok, const char* msg) {
        ++count;
        if (!ok) { ++failed; std::printf("FAIL %s\n", msg); }
    };
    const char* path = "companion_keys_test.txt";

    // The Emotes page list round-trips through ids, including the Stand button binding Sit.
    check(companionEmoteId(companionEmoteIndexForId(101)) == 101, "wave id round-trips");
    check(companionEmoteId(companionEmoteIndexForId(999)) == 1000, "Stand button binds Sit");
    check(companionEmoteIndexForId(12345) == -1, "unknown emote not bindable");
    check(std::string(companionEmoteName(companionEmoteIndexForId(34))) == "Dance", "dance named");

    // Bind an order and two emotes, save, reload: all three survive with labels.
    CompanionKeys keys;
    CompanionKey order; order.cmd = 4; order.filter = 2;   // Come: Healer
    keys.bind(0, order);
    CompanionKey wave; wave.cmd = (int8_t)(kCompCmdCount + companionEmoteIndexForId(101));
    keys.bind(9, wave);                                    // R2 set
    CompanionKey sit; sit.cmd = (int8_t)(kCompCmdCount + companionEmoteIndexForId(1000));
    keys.bind(23, sit);                                    // L2+R2 set
    check(keys.at(9).emote() && !keys.at(0).emote(), "emote flag only on emote slots");
    check(companionKeyLabel(keys.at(9)) == "Wave", "emote label");
    check(companionKeyLabel(keys.at(23)) == "Sit", "sit label");
    check(keys.save(path), "save");
    CompanionKeys loaded;
    check(loaded.load(path), "load");
    check(loaded.at(0).cmd == 4 && loaded.at(0).filter == 2, "order survives round-trip");
    check(loaded.at(9).cmd == wave.cmd && loaded.at(23).cmd == sit.cmd, "emotes survive round-trip");

    // Back-compat: a pre-emote save (orders only, same header) loads unchanged.
    {
        FILE* f = fopen(path, "wb");
        fputs("companionkeys 1\n0 0 0\n5 18 8\n", f);
        fclose(f);
        CompanionKeys old;
        check(old.load(path), "old save loads");
        check(old.at(0).cmd == 0 && old.at(5).cmd == 18 && old.at(5).filter == 8, "old orders intact");
        check(old.at(9).empty(), "no phantom emotes from old save");
    }
    // Out-of-range cmd values are dropped, not crashed on.
    {
        FILE* f = fopen(path, "wb");
        fputs("companionkeys 1\n1 99 0\n2 -3 0\n", f);
        fclose(f);
        CompanionKeys bad;
        check(bad.load(path) && bad.empty(), "invalid cmds dropped");
    }
    std::remove(path);
    std::printf("Companion keys: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
