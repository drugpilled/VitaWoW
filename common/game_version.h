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
// in game/source/main.cpp (findGameData) and pack-set validation in PackIndex::open.
#pragma once
#include "w3d_format.h"
#include <stdint.h>
#include <string.h>

namespace gamever {

// Everything that differs per game version, in one place. Adding a version (or turning Wrath on
// when its code lands) is one row here plus the code behind the flags.
struct Profile {
    uint32_t id;                 // W3dGameVersion
    const char* name;            // player-facing, e.g. "Wrath of the Lich King"
    const char* clientVersion;   // "1.12.1" / "3.3.5a"
    uint16_t clientBuild;        // login/world protocol build: 5875 / 12340
    const char* subfolder;       // data subfolder under ux0:data/wowvita/ ("classic", "wrath");
                                 // classic also accepts the data root itself (every existing install)
    uint32_t minDataRevision;    // per-version revision numbering: classic continues from 24,
                                 // wrath starts at 1 — numbers never collide across versions
    bool offlineSupported;       // the built-in offline world (classic only for now)
    bool supportedInBuild;       // false: data is recognised and named, but this build cannot run
                                 // it yet — the player gets a plain message, not garbage or a crash
};

inline const Profile* profile(uint32_t id) {
    static const Profile kClassic = {W3D_GAME_CLASSIC, "Classic", "1.12.1", 5875, "classic",
                                     W3D_MIN_DATA_REVISION, true, true};
    // Wrath: recognised, detected and validated today; gameplay arrives with the Wrath side's
    // merge, which flips supportedInBuild and fills in its protocol/offline answers.
    static const Profile kWrath = {W3D_GAME_WRATH, "Wrath of the Lich King", "3.3.5a", 12340, "wrath",
                                   1u, false, false};
    return id == W3D_GAME_CLASSIC ? &kClassic : id == W3D_GAME_WRATH ? &kWrath : nullptr;
}

// What startup found on the card. Classic may sit in the data root (legacy layout, every existing
// install) and/or in classic/; wrath sits in wrath/ — or in the root, if that is the only data a
// player copied over. The tag inside the packs, not the folder, is the authority: a folder only
// says where to look.
struct Found {
    bool classic = false;        // a classic map pack was found (root or classic/)
    bool wrath = false;          // a wrath map pack was found (root or wrath/)
    bool unknown = false;        // a map pack tagged with a game version this build does not know
    uint32_t unknownTag = 0;
};

// Pick which version to run. A saved preference (saves/game_version.txt: "classic" / "wrath")
// wins when that version's data is present; otherwise classic when present (existing installs
// behave exactly as before), else wrath. Returns 0 when no usable data was found.
inline uint32_t choose(const Found& found, const char* preference) {
    if (preference) {
        if (!strcmp(preference, "wrath") && found.wrath) return W3D_GAME_WRATH;
        if (!strcmp(preference, "classic") && found.classic) return W3D_GAME_CLASSIC;
    }
    if (found.classic) return W3D_GAME_CLASSIC;
    if (found.wrath) return W3D_GAME_WRATH;
    return 0;
}

}  // namespace gamever
