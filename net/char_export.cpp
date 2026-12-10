// char_export.cpp — "/export": a snapshot of the online character in a text file the offline mode imports.
//
// Everything the client knows about its own character while connected: look, level, xp, money, worn gear and bags
// (with wear and enchantments), the spell book, the action bar, skills, reputation, the quest log and where it stands.
// The server's own database is never touched or needed. The file is plain text, one record per line:
//   WCHAR 1
//   name Foo            race 1 class 1 gender 0
//   look skin face hairStyle hairColor facialHair
//   level 60            xp N     money N     pos map x y z o
//   eq slot entry durLost perm temp tempMsLeft charges   (worn, slot 0..18)
//   wbag n entry                             (the worn bags, n 0..3)
//   bag entry count durLost perm temp vslot tempMsLeft charges   (vslot: 0..15 the backpack, 16 + 36 * bag + slot in a worn bag)
//   wbank n entry   bankslots n   bank entry count durLost perm temp vslot tempMsLeft charges   (vslot: 0..23, 24 + 36 * bank bag + slot)
//   rest xp   explored k word   bind map x y z   taxi w0..w7 (the flight paths the last flight master showed)
//   bank entry count durLost perm temp
//   spell id            bar slot action type   skill id value max   rep id standing flags known
//   quest id k0 k1 k2 k3 complete
// <name>.wchar is written to sdmc:/3ds/w3dproto/export/ and the name is added to export/index.txt, which the offline
// character screen reads (the game has no folder listing).
#include <algorithm>
#include <cstdio>
#include <string>
#include <sys/stat.h>

#include "game.hpp"
#include "objects.hpp"

namespace w3n {

namespace {
const char* kExportDir = "sdmc:/3ds/w3dproto/export";
}

bool GameSession::exportCharacter(std::string* outName, uint32_t nowMs) {
    const WorldObject* me = selfObject();
    if (!me || selfName.empty()) { addLocal("Export: no character in the world yet.", nowMs); return false; }
    std::string t = "WCHAR 1\n";
    char b[256];
    const uint32_t b0 = me->field(UF::UNIT_BYTES_0), pb = me->field(UF::PLAYER_BYTES), pb2 = me->field(UF::PLAYER_BYTES_2);
    snprintf(b, sizeof b, "name %s\nrace %u class %u gender %u\n", selfName.c_str(), b0 & 0xFF, (b0 >> 8) & 0xFF, (b0 >> 16) & 0xFF);
    t += b;
    snprintf(b, sizeof b, "look %u %u %u %u %u\n", pb & 0xFF, (pb >> 8) & 0xFF, (pb >> 16) & 0xFF, (pb >> 24) & 0xFF, pb2 & 0xFF);
    t += b;
    snprintf(b, sizeof b, "level %u\nxp %u\nmoney %u\n", me->field(UF::UNIT_LEVEL), me->field(UF::PLAYER_XP), money());
    t += b;
    if (me->hasPos) {
        snprintf(b, sizeof b, "pos %u %.2f %.2f %.2f %.3f\n", mapId(), me->mv.x, me->mv.y, me->mv.z, me->mv.o);
        t += b;
    }
    int vslot = 0;
    auto itemLine = [&](const char* tag, const InvItem& it, bool withSlot) {
        const uint32_t lost = it.maxDurability > it.durability ? it.maxDurability - it.durability : 0;
        const uint32_t left = (uint32_t)std::max<int32_t>(0, it.enchant[1].leftMs);
        const uint32_t chg = it.enchant[1].charges ? it.enchant[1].charges : it.enchant[0].charges;
        if (withSlot) snprintf(b, sizeof b, "%s %u %u %u %u %u %u %u\n", tag, it.slot, it.entry, lost, it.enchant[0].id, it.enchant[1].id, left, chg);
        else snprintf(b, sizeof b, "%s %u %u %u %u %u %u %u %u\n", tag, it.entry, it.count, lost, it.enchant[0].id, it.enchant[1].id,
                      (unsigned)vslot, left, chg);
        t += b;
    };
    for (const InvItem& it : inventory()) {
        if (!it.entry) continue;
        if (it.equipped()) { vslot = 0; itemLine("eq", it, true); }
        else if (it.isBagSlot()) { snprintf(b, sizeof b, "wbag %u %u\n", (unsigned)(it.slot - kSlotBagFirst), it.entry); t += b; }
        else {
            vslot = it.bag == kBagSelf ? (int)it.slot - (int)kSlotBackpackFirst : 16 + 36 * ((int)it.bag - (int)kSlotBagFirst) + (int)it.slot;
            itemLine("bag", it, false);
        }
    }
    snprintf(b, sizeof b, "bankslots %u\n", (me->field(UF::PLAYER_BYTES_2) >> 16) & 0xFFu);
    t += b;
    for (const InvItem& it : bankItems()) {
        if (!it.entry) continue;
        if (it.bag == kBagSelf && it.slot >= kSlotBankBagFirst) {   // a bank bag
            snprintf(b, sizeof b, "wbank %u %u\n", (unsigned)(it.slot - kSlotBankBagFirst), it.entry);
            t += b;
            continue;
        }
        vslot = it.bag == kBagSelf ? (int)it.slot - (int)kSlotBankFirst : 24 + 36 * ((int)it.bag - (int)kSlotBankBagFirst) + (int)it.slot;
        itemLine("bank", it, false);
    }
    snprintf(b, sizeof b, "rest %u\n", me->field(UF::PLAYER_REST_STATE_EXPERIENCE));
    t += b;
    for (int k = 0; k < 64; ++k) {   // PLAYER_EXPLORED_ZONES_1 (UNIT_END + 0x39B)
        const uint32_t word = me->field((uint16_t)(1111 + k));
        if (word) { snprintf(b, sizeof b, "explored %d %u\n", k, word); t += b; }
    }
    if (bindInfo.set) { snprintf(b, sizeof b, "bind %u %.2f %.2f %.2f %u\n", bindInfo.map, bindInfo.x, bindInfo.y, bindInfo.z, bindInfo.area); t += b; }
    if (knownTaxiSet) {
        t += "taxi";
        for (uint32_t m : knownTaxi) { snprintf(b, sizeof b, " %u", m); t += b; }
        t += "\n";
    }
    for (uint32_t s : spells) { snprintf(b, sizeof b, "spell %u\n", s & 0x00FFFFFFu); t += b; }
    for (size_t i = 0; i < actionBar.size(); ++i)
        if (actionBar[i].action) { snprintf(b, sizeof b, "bar %u %u %u\n", (unsigned)i, actionBar[i].action, actionBar[i].type); t += b; }
    for (const SkillState& s : playerSkills()) { snprintf(b, sizeof b, "skill %u %u %u\n", s.id, s.value, s.max); t += b; }
    for (size_t i = 0; i < rep.list.size(); ++i) {
        const auto& r = rep.list[i];
        if (r.known || r.standing) { snprintf(b, sizeof b, "rep %u %d %u %u\n", (unsigned)i, r.standing, r.flags, r.known ? 1 : 0); t += b; }
    }
    for (const QuestLogEntry& q : questLog()) {
        snprintf(b, sizeof b, "quest %u %u %u %u %u %u\n", q.id, q.kills[0], q.kills[1], q.kills[2], q.kills[3], q.complete ? 1 : 0);
        t += b;
    }
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/w3dproto", 0777);
    mkdir(kExportDir, 0777);
    const std::string file = selfName + ".wchar";
    FILE* f = fopen((std::string(kExportDir) + "/" + file).c_str(), "wb");
    if (!f) { addLocal("Export: cannot write the file.", nowMs); return false; }
    fwrite(t.data(), 1, t.size(), f);
    fclose(f);
    // the index the offline character screen reads: add the file once
    const std::string ip = std::string(kExportDir) + "/index.txt";
    std::string idx;
    if (FILE* r = fopen(ip.c_str(), "rb")) {
        char buf[512];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, r)) > 0) idx.append(buf, n);
        fclose(r);
    }
    if (idx.find(file + "\n") == std::string::npos) {
        if (FILE* w = fopen(ip.c_str(), "ab")) { fputs((file + "\n").c_str(), w); fclose(w); }
    }
    if (outName) *outName = file;
    addLocal("Exported " + selfName + " (level " + std::to_string(me->field(UF::UNIT_LEVEL)) + ") to export/" + file +
             ". Start offline mode and it appears on the character screen.", nowMs);
    return true;
}

}  // namespace w3n
