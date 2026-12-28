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
//   bag entry count durLost perm temp vslot tempMsLeft charges prop   (vslot: 0..15 the backpack, 16 + 36 * bag + slot in a worn bag)
//   wbank n entry   bankslots n   bank entry count durLost perm temp vslot tempMsLeft charges   (vslot: 0..23, 24 + 36 * bank bag + slot)
//   rest xp   explored k word   bind map x y z   taxi w0..w7 (the flight paths the last flight master showed)
//   bank entry count durLost perm temp
//   spell id            bar slot action type   skill id value max   rep id standing flags known
//   quest id k0 k1 k2 k3 complete
//   (WCHAR 2) hp N   power TYPE N   done id id id ...   pet entry level xp happiness loyalty name   petspell id   pethp percent   demon entry
//             cd spell leftMs   catcd category leftMs
// <name>.wchar is written to saves/<version>/export/ (saves/classic/export/ for classic, the
// only version with an offline world to import into) and the name is added to that folder's
// index.txt, which the offline character screen reads (the game has no folder listing). The
// rewarded-quest and known-taxi side files beside it are <name>.rewarded and <name>.taxi.
#include <algorithm>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "game.hpp"
#include "../common/identity_sanitize.h"
#include "../common/save_paths.h"
#include "objects.hpp"

namespace w3n {

namespace {
std::string exportDirPath() { return savepaths::versionExportDir(); }   // per-version: saves/classic/export/ (offline imports)
const char* kLegacyExportDir = "sdmc:/3ds/w3dproto/export";
// The export file stem for a (server-supplied) character name: inside the export
// folder by construction, or "" when the name has nothing usable in it.
std::string exportStem(const std::string& name) { return identity::safeFileStem(name); }
// Adopt this character's older export files (rewarded quests, known taxi paths, the export
// itself) at the use site: flat saves/export/ first (pre-split), then the legacy root
// export/. This must not rely on index.txt listing the character — <name>.rewarded/.taxi can
// exist with no .wchar and no index entry, and the index names are <name>.wchar, so an
// index-driven "<entry>.rewarded" would look for a file that never existed. Legacy files are
// classic's: only a classic run adopts them.
void migrateExportFiles(const std::string& rawName) {
    const std::string name = exportStem(rawName);
    if (name.empty()) return;
    savepaths::ensureVersionExportDir();
    if (!savepaths::runningClassic()) return;
    for (const char* ext : {".rewarded", ".taxi", ".wchar", ".wchar.done", ".wchar.bad"}) {
        savepaths::migrateSaveFile(exportDirPath() + "/" + name + ext,
                                   savepaths::exportDir() + "/" + name + ext);
        savepaths::migrateSaveFile(exportDirPath() + "/" + name + ext,
                                   std::string(kLegacyExportDir) + "/" + name + ext);
    }
}
std::string rewardedPath(const std::string& name) { return exportDirPath() + "/" + exportStem(name) + ".rewarded"; }
std::string taxiPath(const std::string& name) { return exportDirPath() + "/" + exportStem(name) + ".taxi"; }
}

std::vector<uint32_t> GameSession::rewardedQuestIds() const {
    std::vector<uint32_t> out;
    if (exportStem(selfName).empty()) return out;
    migrateExportFiles(selfName);
    if (FILE* f = fopen(rewardedPath(selfName).c_str(), "rb")) {
        unsigned v = 0;
        while (fscanf(f, "%u", &v) == 1) if (v) out.push_back(v);
        fclose(f);
    }
    return out;
}

void GameSession::noteRewardedQuest(uint32_t id) {
    if (!id || exportStem(selfName).empty()) return;
    const std::vector<uint32_t> have = rewardedQuestIds();
    if (std::find(have.begin(), have.end(), id) != have.end()) return;
    savepaths::ensureVersionExportDir();
    if (FILE* f = fopen(rewardedPath(selfName).c_str(), "ab")) {
        fprintf(f, "%u\n", id);
        fflush(f);
        fclose(f);
    }
}

std::vector<std::pair<uint32_t, uint32_t>> GameSession::activeSpellCooldowns(uint32_t nowMs) const {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (const auto& kv : cooldownEnd_) if (kv.second > nowMs) out.emplace_back(kv.first, kv.second - nowMs);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::pair<uint32_t, uint32_t>> GameSession::activeCategoryCooldowns(uint32_t nowMs) const {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (const auto& kv : categoryEnd_) if (kv.second > nowMs) out.emplace_back(kv.first, kv.second - nowMs);
    std::sort(out.begin(), out.end());
    return out;
}

// the flight paths are only ever told to the client by a flight master's window: kept per character so a relog does not lose them
void GameSession::saveKnownTaxi() {
    if (!knownTaxiSet || exportStem(selfName).empty()) return;
    savepaths::ensureVersionExportDir();
    std::string text;
    for (uint32_t m : knownTaxi) text += std::to_string(m) + " ";
    text += "\n";
    savepaths::writeFileAtomic(taxiPath(selfName), text);
}

bool GameSession::loadKnownTaxi() {
    if (exportStem(selfName).empty()) return false;
    migrateExportFiles(selfName);
    bool any = false;
    if (FILE* f = fopen(taxiPath(selfName).c_str(), "rb")) {
        uint32_t m[8] = {};
        int n = 0;
        while (n < 8 && fscanf(f, "%u", &m[n]) == 1) ++n;
        fclose(f);
        if (n == 8) { for (int k = 0; k < 8; ++k) knownTaxi[k] |= m[k]; knownTaxiSet = true; any = true; }
    }
    return any;
}

bool GameSession::exportCharacter(std::string* outName, uint32_t nowMs) {
    const WorldObject* me = selfObject();
    if (!me || selfName.empty()) { addLocal("Export: no character in the world yet.", nowMs); return false; }
    const std::string stem = exportStem(selfName);
    if (stem.empty()) { addLocal("Export: the character name cannot be used as a file name.", nowMs); return false; }
    std::string t = "WCHAR 2\n";
    char b[256];
    const uint32_t b0 = me->field(UF::UNIT_BYTES_0), pb = me->field(UF::PLAYER_BYTES), pb2 = me->field(UF::PLAYER_BYTES_2);
    // One token, no newline: the name line can never inject import records (money/items/pos).
    snprintf(b, sizeof b, "name %s\nrace %u class %u gender %u\n",
             identity::sanitizeTokenName(selfName, identity::kMaxCharacterNameBytes).c_str(),
             b0 & 0xFF, (b0 >> 8) & 0xFF, (b0 >> 16) & 0xFF);
    t += b;
    snprintf(b, sizeof b, "look %u %u %u %u %u\n", pb & 0xFF, (pb >> 8) & 0xFF, (pb >> 16) & 0xFF, (pb >> 24) & 0xFF, pb2 & 0xFF);
    t += b;
    snprintf(b, sizeof b, "level %u\nxp %u\nmoney %u\n", me->field(UF::UNIT_LEVEL), me->field(UF::PLAYER_XP), money());
    t += b;
    {   // current health and the power of the form it is in (the offline side restores what fits the class)
        const uint32_t cls = (b0 >> 8) & 0xFF;
        const uint32_t ptype = (me->field(UF::UNIT_BYTES_0) >> 24) & 0xFF;
        (void)cls;
        snprintf(b, sizeof b, "hp %u\npower %u %u\n", me->field(UF::UNIT_HEALTH), ptype, me->field((uint16_t)(UF::UNIT_POWER1 + std::min<uint32_t>(ptype, 4u))));
        t += b;
    }
    if (me->hasPos && validPose(me->mv.x, me->mv.y, me->mv.z, me->mv.o)) {   // a poisoned pose is omitted, never written as "pos nan"
        snprintf(b, sizeof b, "pos %u %.2f %.2f %.2f %.3f\n", mapId(), me->mv.x, me->mv.y, me->mv.z, me->mv.o);
        t += b;
    }
    int vslot = 0;
    auto itemLine = [&](const char* tag, const InvItem& it, bool withSlot) {
        const uint32_t lost = it.maxDurability > it.durability ? it.maxDurability - it.durability : 0;
        const uint32_t left = (uint32_t)std::max<int32_t>(0, it.enchant[1].leftMs);
        const uint32_t chg = it.enchant[1].charges ? it.enchant[1].charges : it.enchant[0].charges;
        if (withSlot) snprintf(b, sizeof b, "%s %u %u %u %u %u %u %u %u\n", tag, it.slot, it.entry, lost, it.enchant[0].id, it.enchant[1].id, left, chg, it.randomProp);
        else snprintf(b, sizeof b, "%s %u %u %u %u %u %u %u %u %u\n", tag, it.entry, it.count, lost, it.enchant[0].id, it.enchant[1].id,
                      (unsigned)vslot, left, chg, it.randomProp);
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
    for (const InvItem& it : keyringItems()) {   // the keys: the keyring (auto slot)
        snprintf(b, sizeof b, "bag %u %u 0 0 0 65535 0 0 0\n", it.entry, it.count);
        t += b;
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
    if (bindInfo.set && validPosition(bindInfo.x, bindInfo.y, bindInfo.z)) { snprintf(b, sizeof b, "bind %u %.2f %.2f %.2f %u\n", bindInfo.map, bindInfo.x, bindInfo.y, bindInfo.z, bindInfo.area); t += b; }
    loadKnownTaxi();   // (the last window of an earlier session, when this one has not opened a flight master)
    if (!knownTaxiSet) addLocal("Export: flight paths are not in it - open any flight master once and export again.", nowMs);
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
    {   // the quests handed in that this client saw (the protocol has no list of them; the offline side adds each one's chain)
        const std::vector<uint32_t> done = rewardedQuestIds();
        if (!done.empty()) {
            t += "done";
            for (uint32_t id : done) { snprintf(b, sizeof b, " %u", id); t += b; }
            t += "\n";
        }
    }
    {   // the hunter's pet (or the warlock's demon): what the offline pet needs to be the same one
        const WorldObject* po = petObject();
        const bool hunterPet = po && classId() == 3 && po->field((uint16_t)(UF::UNIT_MAXPOWER1 + 4)) != 0;
        if (po && hunterPet) {
            std::string nm = identity::sanitizeDisplayName(petName(), identity::kMaxCharacterNameBytes);
            snprintf(b, sizeof b, "pet %u %u %u %u %u ", po->entry(), po->field(UF::UNIT_LEVEL), po->field((uint16_t)141),
                     po->field((uint16_t)(UF::UNIT_POWER1 + 4)), (po->field(UF::UNIT_BYTES_1) >> 8) & 0xFF);
            t += b;
            t += nm.empty() ? "?" : nm;
            t += "\n";
            for (uint32_t ps : pet.spells) { snprintf(b, sizeof b, "petspell %u\n", PetState::spellOf(ps)); t += b; }
            if (const uint32_t mh = po->field(UF::UNIT_MAXHEALTH)) { snprintf(b, sizeof b, "pethp %u\n", (unsigned)std::min<uint64_t>(100, (uint64_t)po->field(UF::UNIT_HEALTH) * 100 / mh)); t += b; }
        } else if (po && classId() == 9) {
            snprintf(b, sizeof b, "demon %u\n", po->entry());
            t += b;
        }
    }
    {   // the cooldowns running
        // (active buffs are not carried: they came from other players' gear and talents, and end on their own)
        for (const auto& c : activeSpellCooldowns(nowMs)) { snprintf(b, sizeof b, "cd %u %u\n", c.first, c.second); t += b; }
        for (const auto& c : activeCategoryCooldowns(nowMs)) { snprintf(b, sizeof b, "catcd %u %u\n", c.first, c.second); t += b; }
    }
    savepaths::ensureVersionExportDir();
    const std::string file = stem + ".wchar";
    // Checked and atomic: a failed export never truncates the previous good one, and
    // success is only reported once the file is actually in place.
    if (!savepaths::writeFileAtomic(exportDirPath() + "/" + file, t)) {
        addLocal("Export: cannot write the file.", nowMs);
        return false;
    }
    // the index the offline character screen reads: add the file once, as an exact line
    // (a substring match would treat "Ann.wchar" as listed by "Joann.wchar"), keeping a
    // missing trailing newline from gluing the new entry onto the last line
    const std::string ip = exportDirPath() + "/index.txt";
    savepaths::recoverAtomicWrite(ip);
    std::string idx;
    const bool haveIndex = savepaths::readWholeFile(ip, idx);
    bool listed = false;
    if (haveIndex)
        for (const std::string& entry : savepaths::exportIndexEntries(idx)) listed |= entry == file;
    if (!listed) {
        std::string next = haveIndex ? idx : "";
        if (!next.empty() && next.back() != '\n') next += '\n';
        next += file + "\n";
        if (!savepaths::writeFileAtomic(ip, next)) {
            addLocal("Export: the file was written but could not be listed in index.txt.", nowMs);
            return false;
        }
    }
    if (outName) *outName = file;
    addLocal("Exported " + identity::sanitizeDisplayName(selfName, identity::kMaxCharacterNameBytes) + " (level " + std::to_string(me->field(UF::UNIT_LEVEL)) + ") to saves/" +
             savepaths::chosenVersionWord() + "/export/" + file +
             ". Start offline mode and it appears on the character screen.", nowMs);
    return true;
}

}  // namespace w3n
