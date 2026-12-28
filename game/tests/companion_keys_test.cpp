// companion_keys_test.cpp — emotes bind to the rear key-section slots like orders (#267: spells/items/pet actions
// too, across L2/R2 and L3/R3), persist, and old saves (orders only, 24 slots) still load.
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
    // #267: spells, items and pet actions bind to any rear set, including L3/R3 (slots 24..47).
    {
        CompanionKeys gen;
        CompanionKey spell; spell.kind = 1; spell.id = 133;          // Fireball on L3
        gen.bind(24, spell);
        CompanionKey item; item.kind = 2; item.id = 6948;            // Hearthstone on R3
        gen.bind(39, item);
        CompanionKey pet; pet.kind = 3; pet.id = 1;                  // pet attack on L3+R3
        gen.bind(46, pet);
        CompanionKey petSpell; petSpell.kind = 4; petSpell.id = 2649;
        gen.bind(5, petSpell);                                       // and on L2
        check(!gen.at(24).empty() && gen.at(24).kind == 1 && gen.at(24).id == 133, "spell binds to L3");
        check(companionKeyLabel(gen.at(24)).empty(), "spell label is the caller's to name");
        check(gen.save(path), "generalized save");
        CompanionKeys back;
        check(back.load(path), "generalized load");
        check(back.at(24).kind == 1 && back.at(24).id == 133, "spell survives round-trip");
        check(back.at(39).kind == 2 && back.at(39).id == 6948, "item survives round-trip");
        check(back.at(46).kind == 3 && back.at(46).id == 1, "pet command survives round-trip");
        check(back.at(5).kind == 4 && back.at(5).id == 2649, "pet spell survives round-trip");
        CompanionKey badKind; badKind.kind = 9; badKind.id = 133;
        gen.bind(0, badKind);
        CompanionKey badPet; badPet.kind = 3; badPet.id = 99;
        gen.bind(1, badPet);
        check(gen.at(0).empty() && gen.at(1).empty(), "invalid kinds dropped");
        check(std::string(companionSetName(4)) == "L3" && std::string(companionSetName(6)) == "L3+R3", "L3/R3 set names");
    }
    // Out-of-range cmd values are dropped, not crashed on.
    {
        FILE* f = fopen(path, "wb");
        fputs("companionkeys 1\n1 99 0\n2 -3 0\n", f);
        fclose(f);
        CompanionKeys bad;
        check(bad.load(path) && bad.empty(), "invalid cmds dropped");
    }
    // Tier0 G11: a huge/overlong config is capped plainly on the boot path. Lines past the
    // cap are not read, and an overlong line's tail is never parsed as a binding.
    {
        FILE* f = fopen(path, "wb");
        fputs("companionkeys 2\n", f);
        for (int i = 0; i < 5000; ++i) fputs("junk line here\n", f);
        fputs("0 0 4 0\n", f);   // past the 4096-line cap: never reached
        fclose(f);
        CompanionKeys capped;
        check(capped.load(path) && capped.empty(), "lines past the config cap are not read");
        f = fopen(path, "wb");
        fputs("companionkeys 2\n", f);
        for (int i = 0; i < 200; ++i) fputc('x', f);
        fputs(" 0 0 4 0\n1 0 4 0\n", f);   // the tail of the overlong line is not a binding; the next line is
        fclose(f);
        CompanionKeys over;
        check(over.load(path) && over.at(0).empty() && !over.at(1).empty(), "overlong config line skipped whole");
    }
    std::remove(path);
    std::printf("Companion keys: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
