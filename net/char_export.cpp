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
// <name>__<identity>.wchar is written to saves/<version>/export/ (saves/classic/export/
// for classic, the only version with an offline world to import into) and the name is
// added to that folder's index.txt, which the offline character screen reads (the game
// has no folder listing). The identity suffix scopes every per-character file — the
// export, the rewarded-quest list and the known-taxi mask — by mode/server/realm/
// account/race/class (Tier0 G03, S4-B05, as hotbars were scoped in #151), so a
// same-name character on another realm (or offline) neither merges its rewarded
// quests/taxi paths into this one's nor overwrites its export awaiting import.
// Name-only files from before the scoping are adopted once by the first online
// character of that name (their true owner is unknowable — they were shared); an
// unscoped .wchar already listed in the index still imports as before.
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
// The unscoped stem older builds used, for adopting their files.
std::string legacyStem(const std::string& name) { return identity::safeFileStem(name); }

// The scoped stem: readable name plus a hash of the full identity, short enough
// for an export-index line (80 chars) whatever the server/realm/account lengths.
// Case-only differences hash the same, as the hotbar key treats them.
std::string scopedStem(const GameSession& gs) {
    const std::string name = legacyStem(gs.selfName);
    if (name.empty()) return std::string();
    uint8_t race = gs.selfRace_, cls = gs.selfCls_;
    if ((!race || !cls) && gs.selfObject()) {
        const uint32_t b0 = gs.selfObject()->field(UF::UNIT_BYTES_0);
        if (!race) race = (uint8_t)(b0 & 0xFF);
        if (!cls) cls = (uint8_t)((b0 >> 8) & 0xFF);
    }
    std::string identityKey = gs.exportOffline_ ? "offline" : "online";
    auto add = [&](const std::string& part) {
        identityKey += '\x1f';
        for (unsigned char c : part)
            identityKey += (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    };
    add(gs.exportServer_);
    add(gs.exportRealm_);
    add(gs.exportAccount_);
    add(gs.selfName);
    identityKey += '\x1f';
    identityKey += std::to_string(race) + "/" + std::to_string(cls);
    uint32_t h = 2166136261u;
    for (unsigned char c : identityKey) { h ^= c; h *= 16777619u; }
    char suffix[16];
    snprintf(suffix, sizeof suffix, "__%08x", h);
    return name + suffix;
}

// Adopt this character's older export files (rewarded quests, known taxi paths, the export
// itself) at the use site: flat saves/export/ first (pre-split), then the legacy root
// export/. This must not rely on index.txt listing the character — <name>.rewarded/.taxi can
// exist with no .wchar and no index entry, and the index names are <name>.wchar, so an
// index-driven "<entry>.rewarded" would look for a file that never existed. Legacy files are
// classic's: only a classic run adopts them.
void migrateExportFiles(const std::string& rawName) {
    const std::string name = legacyStem(rawName);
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

// The scoped stem for this character, with its legacy files migrated into the
// export folder and the name-only side files adopted (online only: an offline
// character must not claim the online character's rewarded/taxi files, and the
// legacy export itself stays listed under its old name for import). "" when the
// name has nothing usable in it.
std::string sideFileStem(const GameSession& gs) {
    const std::string stem = scopedStem(gs);
    if (stem.empty()) return stem;
    migrateExportFiles(gs.selfName);
    savepaths::ensureVersionExportDir();
    if (!gs.exportOffline_) {
        const std::string legacy = legacyStem(gs.selfName);
        for (const char* ext : {".rewarded", ".taxi"}) {
            const std::string scoped = exportDirPath() + "/" + stem + ext;
            const std::string old = exportDirPath() + "/" + legacy + ext;
            if (!savepaths::fileExists(scoped) && savepaths::fileExists(old))
                rename(old.c_str(), scoped.c_str());
        }
    }
    return stem;
}
std::string rewardedPath(const std::string& stem) { return exportDirPath() + "/" + stem + ".rewarded"; }
std::string taxiPath(const std::string& stem) { return exportDirPath() + "/" + stem + ".taxi"; }

// S6-C08 bounds: 1.12 has a few thousand quests; the save's done list caps at
// 16000, and so does this file. The read is byte-capped too, so a huge or
// hostile side file cannot stall a quest hand-in.
constexpr size_t kMaxRewarded = 16000;
constexpr size_t kMaxRewardedBytes = 256u << 10;
constexpr uint32_t kMaxQuestId = 0xFFFFFFu;

void writeRewardedFile(const std::string& stem, const std::unordered_set<uint32_t>& ids) {
    std::vector<uint32_t> sorted(ids.begin(), ids.end());
    std::sort(sorted.begin(), sorted.end());
    std::string text;
    for (uint32_t id : sorted) text += std::to_string(id) + "\n";
    savepaths::writeFileAtomic(rewardedPath(stem), text);
}
}  // namespace

void GameSession::setExportIdentity(bool offline, const std::string& server,
                                    const std::string& realm, const std::string& account) {
    if (exportOffline_ == offline && exportServer_ == server && exportRealm_ == realm &&
        exportAccount_ == account)
        return;
    exportOffline_ = offline;
    exportServer_ = server;
    exportRealm_ = realm;
    exportAccount_ = account;
    // A different character's side-file state must not leak into this one.
    rewardedCache_.clear();
    rewardedLoaded_ = false;
    rewardedStem_.clear();
    for (uint32_t& m : knownTaxi) m = 0;
    knownTaxiSet = false;
    bindInfo = BindInfo();
}

std::vector<uint32_t> GameSession::rewardedQuestIds() const {
    // Cache hit first: a quest hand-in must not probe the card at all (S6-C08).
    std::string stem = scopedStem(*this);
    if (stem.empty()) return {};
    if (!rewardedLoaded_ || rewardedStem_ != stem) {
        stem = sideFileStem(*this);   // migration/adoption once, on first load
        rewardedCache_.clear();
        rewardedStem_ = stem;
        rewardedLoaded_ = true;
        bool dirty = false;   // duplicates/invalid/over-cap: compact the file once
        if (FILE* f = fopen(rewardedPath(stem).c_str(), "rb")) {
            std::string text;
            char buf[8192];
            size_t n;
            while (text.size() < kMaxRewardedBytes &&
                   (n = fread(buf, 1, std::min(sizeof buf, kMaxRewardedBytes - text.size()), f)) > 0)
                text.append(buf, n);
            if (!feof(f)) dirty = true;   // past the byte cap: the tail is not read
            fclose(f);
            size_t at = 0;
            while (at < text.size()) {
                while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' ||
                                            text[at] == '\t'))
                    ++at;
                if (at >= text.size()) break;
                size_t end = at;
                uint64_t v = 0;
                bool digits = true;
                while (end < text.size() && text[end] != ' ' && text[end] != '\n' &&
                       text[end] != '\r' && text[end] != '\t') {
                    if (text[end] < '0' || text[end] > '9') digits = false;
                    else if (v <= kMaxQuestId) v = v * 10 + (uint64_t)(text[end] - '0');
                    ++end;
                }
                at = end;
                if (!digits || v == 0 || v > kMaxQuestId) { dirty = true; continue; }
                if (rewardedCache_.size() >= kMaxRewarded) { dirty = true; continue; }
                if (!rewardedCache_.insert((uint32_t)v).second) dirty = true;
            }
        }
        if (dirty) writeRewardedFile(stem, rewardedCache_);
    }
    std::vector<uint32_t> out(rewardedCache_.begin(), rewardedCache_.end());
    std::sort(out.begin(), out.end());
    return out;
}

void GameSession::noteRewardedQuest(uint32_t id) {
    if (!id || id > kMaxQuestId) return;
    rewardedQuestIds();   // loads the cache once; later hand-ins are a set lookup
    if (rewardedStem_.empty() || rewardedCache_.count(id)) return;
    if (rewardedCache_.size() >= kMaxRewarded) return;
    rewardedCache_.insert(id);
    savepaths::ensureVersionExportDir();
    if (FILE* f = fopen(rewardedPath(rewardedStem_).c_str(), "ab")) {
        const std::string line = std::to_string(id) + "\n";
        const bool ok = fwrite(line.data(), 1, line.size(), f) == line.size() && fflush(f) == 0;
        fclose(f);
        if (!ok) writeRewardedFile(rewardedStem_, rewardedCache_);   // a torn append: rewrite whole
    } else {
        writeRewardedFile(rewardedStem_, rewardedCache_);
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
    const std::string stem = sideFileStem(*this);
    if (!knownTaxiSet || stem.empty()) return;
    std::string text;
    for (uint32_t m : knownTaxi) text += std::to_string(m) + " ";
    text += "\n";
    savepaths::writeFileAtomic(taxiPath(stem), text);
}

bool GameSession::loadKnownTaxi() {
    const std::string stem = sideFileStem(*this);
    if (stem.empty()) return false;
    bool any = false;
    if (FILE* f = fopen(taxiPath(stem).c_str(), "rb")) {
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
    const std::string stem = sideFileStem(*this);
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
    // S6-D23: absent and unreadable are different. An index that is there but
    // cannot be read (card hiccup, a folder in its place, absurdly large) must
    // never be replaced by a fresh one listing only this export — that unlists
    // every previously exported character while reporting success. The export
    // file itself is written; listing it can be retried.
    struct stat ist {};
    const bool indexPresent = stat(ip.c_str(), &ist) == 0;
    std::string idx;
    const bool haveIndex = indexPresent && S_ISREG(ist.st_mode) && ist.st_size <= (64 << 10) &&
                           savepaths::readWholeFile(ip, idx);
    if (indexPresent && !haveIndex) {
        addLocal("Export: the file was written, but index.txt could not be read, so it was left "
                 "untouched and this export is not listed yet. Check the SD card and export again.",
                 nowMs);
        return false;
    }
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
