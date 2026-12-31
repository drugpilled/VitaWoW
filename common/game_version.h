// game_version.h — which game the supplied data belongs to, and what hangs off that answer.
//
// One VPK, either game's converted data: classic era (1.12.1, online + offline) today, Wrath of
// the Lich King (3.3.5a, online) as that side merges in. The data itself says which it is — every
// pack carries a W3dGameVersion tag in its PINF (reserved[1]; untagged legacy packs are classic).
// At startup the client probes the data folder, picks the version profile below, and everything
// version-shaped (protocol build, offline availability, minimum data revision, data subfolder)
// reads from the profile instead of being hard-coded classic. See docs/GAME_VERSIONS.md.
//
// This header is pure logic (no IO) so the PC tests drive it directly; the probing itself lives
// in game/source/main.cpp (findPack) and pack-set validation in PackIndex::open.
#pragma once
#include "w3d_format.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace gamever {

// Which protocol shape a system speaks. Looting, trading, NPC gossip and questing are the four
// systems the Wrath side had to change when it switched to 3.3.5a, so each carries its own
// variant in the profile: the Wrath implementation of a system plugs in behind its flag without
// touching the classic path, and the systems can land one at a time. Item data (the item query
// response every window displays items through, item push results, vendor lists) is a fifth,
// cross-cutting system for the same reason: its layout grew by 3.3.5a, so a classic item parser
// fed Wrath answers desyncs loot, trade and quest windows alike. What is known to differ, and
// what still has to be verified against the Wrath fork, is in docs/GAME_VERSIONS.md
// ("Protocol differences: looting, trading, gossip, questing").
enum class SystemProtocol : uint8_t { Classic, Wrath };

struct Systems {
    SystemProtocol loot = SystemProtocol::Classic;
    SystemProtocol trade = SystemProtocol::Classic;
    SystemProtocol gossip = SystemProtocol::Classic;
    SystemProtocol quest = SystemProtocol::Classic;
    SystemProtocol item = SystemProtocol::Classic;   // item query / push / vendor (cross-cutting)
};

// Everything that differs per game version, in one place. Adding a version (or turning Wrath on
// when its code lands) is one row here plus the code behind the flags.
struct Profile {
    uint32_t id;                 // W3dGameVersion
    const char* name;            // player-facing, e.g. "Wrath of the Lich King"
    const char* clientVersion;   // "1.12.1" / "3.3.5a"
    uint16_t clientBuild;        // login/world protocol build: 5875 / 12340
    const char* subfolder;       // canonical data subfolder under ux0:data/wowvita/ ("classic",
                                 // "wrath"): both versions installed side by side live there.
                                 // Classic also accepts the data root itself (legacy layout,
                                 // every existing install); root wins over classic/ (below)
    uint32_t dataRevision;       // revision the converter stamps for this version
    uint32_t minDataRevision;    // oldest revision accepted without the reconvert notice.
                                 // Per-version numbering: classic continues from 24, wrath
                                 // starts at 1 — numbers never collide across versions
    bool offlineSupported;       // the built-in offline world (classic only for now)
    bool supportedInBuild;       // false: data is recognised and named, but this build cannot run
                                 // it yet — the player gets a plain message, not garbage or a crash
    Systems systems;             // per-system protocol variants (see SystemProtocol above)
};

inline const Profile* profile(uint32_t id) {
    static const Profile kClassic = {W3D_GAME_CLASSIC, "Classic", "1.12.1", 5875, "classic",
                                     W3D_CLASSIC_DATA_REVISION, W3D_CLASSIC_MIN_DATA_REVISION,
                                     true, true, {}};
    // Wrath: recognised, detected and validated today; gameplay arrives with the Wrath side's
    // merge, which fills in its protocol/offline answers and flips supportedInBuild LAST, once
    // login/world routing and every system are in (docs/GAME_VERSIONS.md). Its changed systems
    // already declare the Wrath variant, so a Wrath-shaped packet can never be fed to a classic
    // parser by accident while that code is being merged.
    static const Profile kWrath = {W3D_GAME_WRATH, "Wrath of the Lich King", "3.3.5a", 12340, "wrath",
                                   W3D_WRATH_DATA_REVISION, W3D_WRATH_MIN_DATA_REVISION,
                                   false, false,
                                   {SystemProtocol::Wrath, SystemProtocol::Wrath, SystemProtocol::Wrath,
                                    SystemProtocol::Wrath, SystemProtocol::Wrath}};
    return id == W3D_GAME_CLASSIC ? &kClassic : id == W3D_GAME_WRATH ? &kWrath : nullptr;
}

// The word saves/game_version.txt holds for a version (nullptr: not a version we know).
inline const char* preferenceText(uint32_t id) {
    return id == W3D_GAME_CLASSIC ? "classic" : id == W3D_GAME_WRATH ? "wrath" : nullptr;
}

// Canonical layout: ux0:data/wowvita/classic/<data files> and ux0:data/wowvita/wrath/<data
// files>, both installed side by side, the login picker chooses. Classic data in the data root
// itself is the legacy layout (every existing install) and keeps working untouched — nobody is
// forced to move anything. Wrath data in the root is likewise recognised when it is the only
// data copied over. The tag inside the packs, not the folder, is the authority: a folder only
// says where to look.
enum class Slot : uint8_t { None, Root, ClassicFolder, WrathFolder, Bundled };

struct Found {
    bool classic = false;        // a classic map pack was found (root or classic/)
    bool wrath = false;          // a wrath map pack was found (root or wrath/)
    Slot classicSlot = Slot::None;   // where the classic set that will run sits
    Slot wrathSlot = Slot::None;     // where the wrath set that will run sits
    bool unknown = false;        // a map pack tagged with a game version this build does not know
    uint32_t unknownTag = 0;
    Slot unknownSlot = Slot::None;
    bool classicShadowed = false;  // classic in BOTH root and classic/: root runs, folder copy
                                   // is shadowed (startup says so instead of hiding it)
    bool rootUnreadable = false;   // root map0.w3dp exists but cannot be read (corrupt/truncated).
                                   // Not a hard error by itself: usable data elsewhere runs
                                   // instead, with a notice naming the broken root pack; it is
                                   // an error only when nothing usable remains
    bool folderUnreadable = false; // classic/map0.w3dp or wrath/map0.w3dp exists but unreadable
    Slot unreadableSlot = Slot::None;
    // Every copy that did not win its version, so startup can name it instead of silently
    // shadowing it: a second classic/wrath copy, a second unknown tag, a second unreadable
    // folder pack. (Root+classic/ classic is classicShadowed above, the documented case;
    // these cover wrath in classic/+wrath/, classic in wrath/ beside another classic, and
    // duplicates generally.) Capped at the three probe slots.
    struct Shadow { uint32_t version = 0; Slot slot = Slot::None; Slot winnerSlot = Slot::None; };
    Shadow shadowed[3];
    size_t shadowedCount = 0;
    struct UnknownCopy { uint32_t tag = 0; Slot slot = Slot::None; };
    UnknownCopy unknowns[3];
    size_t unknownCount = 0;
    Slot unreadableSlots[3];       // every present-but-unreadable probe slot, root included
    size_t unreadableCount = 0;
    bool rootPresent = false;      // a root map pack was there at all (readable or not)
    uint32_t rootTag = 0;          // its game-version tag when readable (legacy reads classic;
                                   // an unknown tag stays raw); 0 when absent or unreadable.
                                   // Side-file borrowing keys on this (common/save_paths.h)
};

// One probed map0.w3dp: where it sat, whether it was there at all, whether it could be read,
// and the game-version tag inside it (meaningful only when readable).
struct Probe {
    Slot slot;
    uint32_t tag = 0;
    bool present = true;
    bool readable = true;
};

// Which copy of a version runs first when several are on the card. Classic keeps the
// documented legacy rule (root wins over classic/, so existing installs behave exactly as
// before; a copy misplaced in wrath/ is last). Wrath has no legacy root install to
// protect, so its canonical folder wins over a copy in classic/ or loose in the root —
// first-probe-wins there would run whichever folder happened to be probed first.
inline int slotRank(uint32_t version, Slot slot) {
    if (version == W3D_GAME_WRATH)
        return slot == Slot::WrathFolder ? 0 : slot == Slot::Root ? 1 : slot == Slot::ClassicFolder ? 2 : 3;
    return slot == Slot::Root ? 0 : slot == Slot::ClassicFolder ? 1 : slot == Slot::WrathFolder ? 2 : 3;
}

// Fold probe results into what is installed. Precedence, plainly: each version's canonical
// copy wins (slotRank above; startup probes root, then classic/, then wrath/) — so a legacy
// root classic install keeps running exactly as before even if a classic/ copy also exists
// (delete the root packs to switch to the foldered copy), Wrath in wrath/ wins over a copy
// in classic/, and foldered classic/ + wrath/ with no root data is the both-versions
// install the picker chooses between. Every losing copy is recorded in shadowed[].
inline Found resolveProbes(const Probe* probes, size_t count) {
    Found found;
    bool classicInRoot = false, classicInFolder = false;
    for (size_t i = 0; i < count; ++i) {
        if (!probes[i].present) continue;
        if (probes[i].slot == Slot::Root) {
            found.rootPresent = true;
            if (probes[i].readable) found.rootTag = probes[i].tag;
        }
        if (!probes[i].readable) {
            if (found.unreadableCount < 3) found.unreadableSlots[found.unreadableCount++] = probes[i].slot;
            if (probes[i].slot == Slot::Root) found.rootUnreadable = true;
            else if (!found.folderUnreadable) {
                found.folderUnreadable = true;
                found.unreadableSlot = probes[i].slot;
            }
            continue;
        }
        const uint32_t v = probes[i].tag;
        if (v == W3D_GAME_CLASSIC || v == W3D_GAME_WRATH) {
            if (v == W3D_GAME_CLASSIC) {
                if (probes[i].slot == Slot::Root) classicInRoot = true;
                if (probes[i].slot == Slot::ClassicFolder) classicInFolder = true;
            }
            bool& have = v == W3D_GAME_CLASSIC ? found.classic : found.wrath;
            Slot& winner = v == W3D_GAME_CLASSIC ? found.classicSlot : found.wrathSlot;
            if (!have) {
                have = true;
                winner = probes[i].slot;
            } else {
                // A duplicate copy of a version already found: the canonical copy wins
                // (slotRank), the other is recorded — never silently shadowed.
                Slot loser = probes[i].slot;
                if (slotRank(v, probes[i].slot) < slotRank(v, winner)) {
                    loser = winner;
                    winner = probes[i].slot;
                }
                if (found.shadowedCount < 3)
                    found.shadowed[found.shadowedCount++] = {v, loser, winner};
            }
        } else if (!w3d_game_version_known(v)) {
            if (found.unknownCount < 3) found.unknowns[found.unknownCount++] = {v, probes[i].slot};
            if (!found.unknown) {
                found.unknown = true;
                found.unknownTag = v;
                found.unknownSlot = probes[i].slot;
            }
        }
    }
    found.classicShadowed = classicInRoot && classicInFolder;
    return found;
}

// The preference file's first token, exactly "classic" or "wrath" (case-sensitive).
// A UTF-8 BOM and a UTF-16 file (what Notepad writes) are read as the word they hold;
// anything else non-empty — wrong case, garbage — is reported as unrecognised so startup
// can name the file instead of silently defaulting. Returns the version, or 0 with
// *unrecognised set when the file held something that is not a version word. An empty
// file is unrecognised too (it holds no choice); no file at all is the caller's case.
inline uint32_t parsePreference(const char* data, size_t size, bool* unrecognised) {
    if (unrecognised) *unrecognised = false;
    char token[32] = {0};
    size_t n = 0;
    auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; };
    if (size >= 2 && (((unsigned char)data[0] == 0xFF && (unsigned char)data[1] == 0xFE) ||
                      ((unsigned char)data[0] == 0xFE && (unsigned char)data[1] == 0xFF))) {
        const bool littleEndian = (unsigned char)data[0] == 0xFF;
        bool junk = false;
        for (size_t i = 2; i + 1 < size; i += 2) {
            const unsigned char lo = (unsigned char)data[littleEndian ? i : i + 1];
            const unsigned char hi = (unsigned char)data[littleEndian ? i + 1 : i];
            if (hi != 0 || lo == 0) { junk = n > 0; break; }   // "classic" + a non-ASCII/NUL tail is not the exact word
            const char c = (char)lo;
            if (!n && blank(c)) continue;
            if (blank(c)) break;
            if (n + 1 >= sizeof token) { junk = true; break; }   // cut short by the buffer: not the exact word
            token[n++] = c;
        }
        if (junk) n = 0;
    } else {
        size_t i = 0;
        if (size >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB &&
            (unsigned char)data[2] == 0xBF)
            i = 3;   // UTF-8 BOM
        while (i < size && blank(data[i])) ++i;
        while (i < size && !blank(data[i]) && data[i] && n + 1 < sizeof token) token[n++] = data[i++];
        // A token cut short by the buffer, or one ending at a NUL (UTF-16 without a
        // BOM, or "classic\0junk"), is not the exact word: unrecognised, not guessed.
        if (i < size && !blank(data[i])) n = 0;
    }
    token[n] = 0;
    if (!strcmp(token, "classic")) return W3D_GAME_CLASSIC;
    if (!strcmp(token, "wrath")) return W3D_GAME_WRATH;
    if (unrecognised) *unrecognised = true;
    return 0;
}

// Pick which version to run. A saved preference (saves/game_version.txt: exactly "classic" or
// "wrath", case-sensitive; anything else is ignored) wins when that version's data is present
// AND this build can run it. A preference this build cannot honour — the preferred data is
// absent, or present but unsupported (Wrath before its code merges, e.g. after a downgrade) —
// falls back to a supported version that is present instead of trapping the player on an error
// screen; the fallback is reported (preferenceFellBack) so startup can say so and name the
// preference file as the way back. With no supported version present the present-but-
// unsupported version is still chosen, so its plain "not in this build yet" message shows.
// Otherwise classic when present (existing installs behave exactly as before), else wrath.
// Returns 0 when no usable data was found.
struct Choice {
    uint32_t version = 0;
    uint32_t preferred = 0;          // version the preference file named (0: none/unrecognised)
    bool preferenceFellBack = false; // preferred was named but another version will run
};
// The supported flags are parameters so the tests can drive the both-versions-supported
// future (and the fallback ordering below) before supportedInBuild flips; the overload
// without them reads the profiles, which is what startup uses.
inline Choice chooseWithFallback(const Found& found, const char* preference,
                                 bool classicSupported, bool wrathSupported) {
    Choice c;
    if (preference) {
        if (!strcmp(preference, "classic")) c.preferred = W3D_GAME_CLASSIC;
        else if (!strcmp(preference, "wrath")) c.preferred = W3D_GAME_WRATH;
    }
    auto present = [&](uint32_t id) { return id == W3D_GAME_CLASSIC ? found.classic : found.wrath; };
    auto supported = [&](uint32_t id) { return id == W3D_GAME_CLASSIC ? classicSupported : wrathSupported; };
    if (c.preferred && present(c.preferred) && supported(c.preferred)) {
        c.version = c.preferred;
        return c;
    }
    // Supported-and-present first (classic before wrath: the existing-install default), then
    // present-but-unsupported so the player gets that version's named message, not "no data".
    for (uint32_t id : {W3D_GAME_CLASSIC, W3D_GAME_WRATH})
        if (present(id) && supported(id)) { c.version = id; break; }
    if (!c.version)
        for (uint32_t id : {W3D_GAME_CLASSIC, W3D_GAME_WRATH})
            if (present(id)) { c.version = id; break; }
    c.preferenceFellBack = c.preferred && c.version && c.version != c.preferred;
    return c;
}
inline Choice chooseWithFallback(const Found& found, const char* preference) {
    return chooseWithFallback(found, preference, profile(W3D_GAME_CLASSIC)->supportedInBuild,
                              profile(W3D_GAME_WRATH)->supportedInBuild);
}
inline uint32_t choose(const Found& found, const char* preference) {
    return chooseWithFallback(found, preference).version;
}

// Broken data must not brick startup when usable data is also on the card: if only one
// version's data is present it runs regardless of a stale preference (chooseWithFallback
// above), and when the chosen set turns out unusable — its map pack unreadable, its pack
// set refused at open (mixed/corrupt pool), or its side files in the wrong folder —
// startup tries the next candidate in this order and says plainly what was skipped and
// why. The order: every readable copy of the chosen version first, in probe order (so a
// broken loose root classic falls back to the classic/ copy before switching versions),
// then every readable copy of the other version, but only when this build can run it —
// an unsupported version is never a fallback, it only gets its named message when it is
// the sole data present (then it is the chosen version and its copies are the candidates).
// Unreadable and unknown-tagged packs are never candidates; they are reported from Found.
struct Candidate {
    uint32_t version = 0;
    Slot slot = Slot::None;
    size_t probeIndex = 0;   // index into the probes passed in (startup keeps the paths)
};
struct CandidateOrder {
    Choice choice;
    Candidate candidates[8];
    size_t count = 0;
};
inline CandidateOrder orderCandidates(const Probe* probes, size_t count, const char* preference,
                                      bool classicSupported, bool wrathSupported) {
    CandidateOrder order;
    order.choice = chooseWithFallback(resolveProbes(probes, count), preference,
                                      classicSupported, wrathSupported);
    if (!order.choice.version) return order;
    auto supported = [&](uint32_t id) { return id == W3D_GAME_CLASSIC ? classicSupported : wrathSupported; };
    for (int pass = 0; pass < 2; ++pass)
        for (int rank = 0; rank < 4; ++rank)
            for (size_t i = 0; i < count && order.count < 8; ++i) {
                if (!probes[i].present || !probes[i].readable) continue;
                const uint32_t v = probes[i].tag;
                if (v != W3D_GAME_CLASSIC && v != W3D_GAME_WRATH) continue;
                if (slotRank(v, probes[i].slot) != rank) continue;
                const bool chosenVersion = v == order.choice.version;
                if (pass == 0 ? !chosenVersion : (chosenVersion || !supported(v))) continue;
                order.candidates[order.count++] = {v, probes[i].slot, i};
            }
    return order;
}
inline CandidateOrder orderCandidates(const Probe* probes, size_t count, const char* preference) {
    return orderCandidates(probes, count, preference, profile(W3D_GAME_CLASSIC)->supportedInBuild,
                           profile(W3D_GAME_WRATH)->supportedInBuild);
}

// The login-screen picker (above the Changelog button): a version is selectable only when its
// data is on the card AND this build can run it. Wrath data present before the Wrath code
// merges therefore shows as a disabled button — visible, named, not clickable into a dead end.
// The version already running is shown selected; picking the other writes the preference file
// and applies on the next start (the version is chosen once, before the packs open).
inline bool selectable(const Found& found, uint32_t id) {
    const Profile* p = profile(id);
    if (!p || !p->supportedInBuild) return false;
    return id == W3D_GAME_CLASSIC ? found.classic : found.wrath;
}

}  // namespace gamever
