#include <algorithm>
// w3dvita core (portable, tested on Linux by tests/vita_core_test.cpp): what each button of the WoWVita converter window runs.
// The steps are the ones of tools/windows/*.cmd, so the window and the scripts make the same files.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "gui_core.h"
#include "gui_text.h"

namespace w3vita {

enum class Preset { Test, All, Texts, GrassSky, Maps, Language, Horizon, UpdateCreatures, UpdateGrass, UpdatePlants, UpdateWater, UpdateSpells };

struct PresetInfo { Preset id; const char* button; const char* what; };
inline const std::vector<PresetInfo>& presets() {
    static const std::vector<PresetInfo> v = {
        {Preset::Test, "Quick test", "Elwynn Forest and Northshire, interface and sound. Start with this one."},
        {Preset::All, "Whole game", "Every map and dungeon, interface and sound (about 5 GB of disk space)."},
        {Preset::Texts, "Update texts", "Only the text files (spells, descriptions ...) again."},
        {Preset::GrassSky, "Update grass and sky", "Grass and animated skies, for a pack made before them."},
        {Preset::Maps, "Update map pictures", "Only the world map pictures (ui_maps.w3dp)."},
        {Preset::Language, "Update language only", "Add the picked language to an existing conversion (lang/<locale>/). Run again per language."},
        {Preset::Horizon, "Horizon meshes", "After a whole-game conversion: far buildings as one light mesh (a few minutes). The slow city visibility lists are an option below."},
        {Preset::UpdateCreatures, "Update creatures", "Small update for revision 23 data only: creature animation variations (commonu-creatures.w3dp)."},
        {Preset::UpdateGrass, "Update grass (Silverpine)", "Small update for revision 25 data only: Eastern Kingdoms grass (map0u-grass.w3dp + commonu-grass.w3dp, copy both)."},
        {Preset::UpdatePlants, "Update grass (all zones)", "Small update for revision 26 data only: the right plants in every zone (map*u-plants.w3dp + commonu-plants.w3dp, copy all)."},
        {Preset::UpdateWater, "Update water", "Small update for revision 27 data only: the water's own colours over the day and its opacity (commonu-water.w3dp)."},
        {Preset::UpdateSpells, "Update spell effects", "Small update for revision 28 data only: the spell effects that were missing (commonu-spells.w3dp)."},
    };
    return v;
}

// The Data folder the user meant, from whatever was dropped or typed: the folder itself, the client folder above it, or a
// folder / file inside it. Empty = not found. `exists` answers for a file path.
inline std::string stripSlash(std::string p) {
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    return p;
}
inline std::string parentOf(const std::string& p) {
    const size_t c = p.find_last_of("\\/");
    return c == std::string::npos ? std::string() : p.substr(0, c);
}
inline std::string findDataDir(const std::string& dropped, const std::function<bool(const std::string&)>& exists) {
    std::string p = stripSlash(dropped);
    for (int up = 0; up < 3 && !p.empty(); ++up) {   // the dropped item, then its parents (a file or a Data\enUS folder)
        if (exists(w3gui::joinPath(p, "terrain.MPQ"))) return p;
        if (exists(w3gui::joinPath(w3gui::joinPath(p, "Data"), "terrain.MPQ"))) return w3gui::joinPath(p, "Data");
        p = parentOf(p);
    }
    return "";
}

// The lang/<locale> folder name for a locale: one of the six known codes, English for
// anything else, so a stray locale string can never become a path of its own.
inline std::string languageFolderName(const std::string& locale) {
    for (const auto& l : languages())
        if (locale == l.locale) return locale;
    return "enUS";
}

// Whether the output folder already holds a conversion to add a language to (the
// shared pool, a map pack, or the quick-test pack — a test-only install reads its
// lang/ folder beside test.w3dp the same way). "Update language only" refuses
// without one: a lone lang/ folder with no packs beside it would be copied to the
// Vita and do nothing.
inline bool hasBaseConversion(const std::string& out, const std::function<bool(const std::string&)>& exists) {
    return exists(w3gui::joinPath(out, "common.w3dp")) || exists(w3gui::joinPath(out, "map0.w3dp")) ||
           exists(w3gui::joinPath(out, "test.w3dp"));
}

// The steps of a preset. `exists` tells whether a file is there (the horizon / visibility steps need the world packs).
// `locale` is the game language of the conversion (gui_text.h gameLocale()): every w3dconv step gets it as --locale,
// English included - explicit enUS, never w3dconv's auto fallback of reading every locale archive. The horizon /
// visibility steps read the converted packs only, so they get no --locale.
inline std::vector<w3gui::Step> steps(Preset pr, const std::string& data, const std::string& out, bool horizonAfter, bool pvs,
                                      const std::function<bool(const std::string&)>& exists, bool uncappedPlayers = false, bool uncappedAnimations = false,
                                      const std::string& locale = "enUS", const std::string& exeDir = "") {
    using w3gui::Step;
    using w3gui::joinPath;
    std::vector<Step> v;
    auto conv = [&](const char* title, const char* log, std::vector<std::string> a) {
        Step s;
        s.title = title;
        s.logFile = log;
        s.args = {"--data", data, "--locale", locale.empty() ? "enUS" : locale};
        for (auto& x : a) s.args.push_back(x);
        if (uncappedPlayers && (pr == Preset::All || (pr == Preset::Test && std::find(a.begin(), a.end(), "--players") != a.end()))) {
            s.args.push_back("--player-tris");
            s.args.push_back("0");
        }
        if (uncappedAnimations && (pr == Preset::All || (pr == Preset::Test && std::find(a.begin(), a.end(), "--players") != a.end()))) {
            s.args.push_back("--player-anim-kb");
            s.args.push_back("0");
        }
        return s;
    };
    auto horizon = [&](bool onlyExisting) {
        for (int c : {0, 1}) {
            const std::string name = "map" + std::to_string(c) + ".w3dp";
            const std::string pack = joinPath(out, name);
            if (onlyExisting && !exists(pack)) continue;
            v.push_back(w3gui::hlodStep(pack, name));
            if (pvs) v.push_back(w3gui::pvsStep(pack, name, c));
        }
    };
    auto offlineTexts = [&](const std::string& destDir) {
        // Bundled open-source offline translations for the picked language, copied in
        // beside the conversion; English needs none. A missing payload fails the step:
        // the player must not be told the language is in when it is not.
        if (locale.empty() || locale == "enUS" || locale == "enGB") return;
        v.push_back(conv("Offline translations", "log_language_offline.txt",
                         {"--offline-texts", joinPath(exeDir, "offline_texts_" + languageFolderName(locale) + ".ltxtz"),
                          "-o", joinPath(destDir, "offline_texts.ltxtz")}));
    };
    switch (pr) {
        case Preset::Test:
            v.push_back(conv("Interface and texts", "log_ui.txt", {"--ui", "-o", joinPath(out, "ui.w3dp")}));
            v.push_back(conv("Sound and music", "log_sound.txt", {"--sound", "-o", joinPath(out, "sound")}));
            v.push_back(conv("Elwynn Forest and Northshire", "log_map.txt",
                             {"--map", "Azeroth", "--tiles", "30", "46", "34", "50", "--creatures", "--players", "--transports", "--vita",
                              "-o", joinPath(out, "test.w3dp")}));
            offlineTexts(out);
            break;
        case Preset::All:
            v.push_back(conv("The whole game (interface, sound, every map and dungeon)", "log_all.txt", {"--all", "--vita", "-o", out}));
            offlineTexts(out);
            if (horizonAfter) horizon(false);
            break;
        case Preset::Texts:
            v.push_back(conv("Text files", "log_texts.txt", {"--texts-only", "-o", joinPath(out, "texts.w3dp")}));
            offlineTexts(out);
            break;
        case Preset::GrassSky:
            v.push_back(conv("Grass and animated skies", "log_extras.txt", {"--vita", "--extras", "-o", out}));
            break;
        case Preset::Maps:
            v.push_back(conv("Map pictures", "log_maps.txt", {"--ui", "--ui-maps-only", "-o", joinPath(out, "ui_maps.w3dp")}));
            break;
        case Preset::Language: {
            // One more language beside the existing conversion: its texts and interface
            // (ui.w3dp and the map pictures ui_maps.w3dp, whose names are baked in) into
            // lang/<locale>/ under the output folder; the shared packs, maps and sound
            // are not remade. The picked language is the locale, so repeating this with
            // another language adds it side by side. --ui also writes the text files
            // beside ui.w3dp (safelocs.txt included, which --texts-only alone misses);
            // the texts step runs first so a failed interface step still leaves fresh
            // texts. w3dconv creates lang/<locale>/ when it is not there yet.
            const std::string langDir = joinPath(joinPath(out, "lang"), languageFolderName(locale));
            v.push_back(conv("Text files", "log_language_texts.txt", {"--texts-only", "-o", joinPath(langDir, "texts.w3dp")}));
            v.push_back(conv("Interface and texts", "log_language_ui.txt", {"--ui", "-o", joinPath(langDir, "ui.w3dp")}));
            v.push_back(conv("Map pictures", "log_language_maps.txt", {"--ui", "--ui-maps-only", "-o", joinPath(langDir, "ui_maps.w3dp")}));
            offlineTexts(langDir);
            break;
        }
        case Preset::Horizon:
            horizon(true);
            break;
        case Preset::UpdateCreatures:
            // The same small update as updates/update-spells-r29-vita.cmd: its own slot file, so it
            // composes with the grass update instead of overwriting it. Exact base revision
            // 23 -> 24; the converter refuses any other --from-revision.
            v.push_back(conv("Creature update (revision 23 to 24)", "log_update_creatures.txt",
                             {"--vita", "--update-creatures", "--from-revision", "23", "-o", out}));
            break;
        case Preset::UpdateGrass:
            // The same small update as updates/update-grass-r26-vita.cmd: a pair of slot files, both
            // copied beside the packs; neither half works alone. Exact base 25 -> 26.
            v.push_back(conv("Grass update (revision 25 to 26)", "log_update_grass.txt",
                             {"--vita", "--update-grass", "--from-revision", "25", "-o", out}));
            break;
        case Preset::UpdatePlants:
            // The same small update as updates/update-plants-r27-vita.cmd: one file per map with grass and the
            // common one, all copied beside the packs. Exact base 26 -> 27.
            v.push_back(conv("Plants update (revision 26 to 27)", "log_update_plants.txt",
                             {"--vita", "--update-plants", "--from-revision", "26", "-o", out}));
            break;
        case Preset::UpdateWater:
            // The same small update as updates/update-water-r28-vita.cmd: one file, copied beside the packs. Exact base 27 -> 28.
            v.push_back(conv("Water update (revision 27 to 28)", "log_update_water.txt",
                             {"--vita", "--update-water", "--from-revision", "27", "-o", out}));
            break;
        case Preset::UpdateSpells:
            // The same small update as updates/update-spells-r29-vita.cmd: one file, copied beside the packs. Exact base 28 -> 29.
            v.push_back(conv("Spell effects update (revision 28 to 29)", "log_update_spells.txt",
                             {"--vita", "--update-spells", "--from-revision", "28", "-o", out}));
            break;
    }
    return v;
}

// The last component of a path ("D:\\out\\classic" -> "classic"), for completion messages.
// This converter makes CLASSIC data only, so only an output folder actually named classic may
// be copied into ux0:data/wowvita/ as-is. A folder named wrath must never be blessed as the
// wrath folder (the game would take classic packs for Wrath data): warn and say rename it to
// classic. Any other name's CONTENTS belong in ux0:data/wowvita/classic/.
inline std::string outputBasename(const std::string& out) {
    const std::string p = stripSlash(out);
    const size_t c = p.find_last_of("\\/");
    return c == std::string::npos ? p : p.substr(c + 1);
}
inline std::string outputBasenameLower(const std::string& out) {
    std::string b = outputBasename(out);
    for (char& ch : b) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    return b;
}
inline bool isClassicFolderName(const std::string& out) { return outputBasenameLower(out) == "classic"; }
inline bool isWrathFolderName(const std::string& out) { return outputBasenameLower(out) == "wrath"; }

// A partial update makes only some of the files of a classic install (texts, grass/sky, map
// pictures, horizon meshes). Its output folder must be merged into the classic folder already
// on the Vita, never copied over it as a replacement folder, which would drop the rest.
inline bool isPartialUpdatePreset(Preset pr) {
    return pr == Preset::Texts || pr == Preset::GrassSky || pr == Preset::Maps || pr == Preset::Language || pr == Preset::Horizon ||
           pr == Preset::UpdateCreatures || pr == Preset::UpdateGrass || pr == Preset::UpdatePlants ||
           pr == Preset::UpdateWater || pr == Preset::UpdateSpells;
}

// The completion message (English key for gui_text.h, %1 = elapsed time) for a finished preset.
inline const char* completionMessage(Preset pr, const std::string& out) {
    if (pr == Preset::Language) {
        if (isWrathFolderName(out))
            return "Done in %1. Language added under lang/ in a folder named wrath, but this is classic data: merge the "
                   "lang folder into your existing ux0:data/wowvita/classic/ folder, then pick the language in "
                   "Settings > Interface and restart; do not copy it as wrath or replace the classic folder.";
        return "Done in %1. Language added under lang/ in the output folder: merge the lang folder (except log_*.txt) "
               "into your existing ux0:data/wowvita/classic/ folder (or beside your packs in ux0:data/wowvita/ itself "
               "for an older loose-file install), then pick the language in Settings > Interface and restart. Run this "
               "again with another language to add it beside this one; do not replace that folder.";
    }
    if (isPartialUpdatePreset(pr)) {
        if (isWrathFolderName(out))
            return "Done in %1. Partial update in a folder named wrath, but this is classic data: merge its contents "
                   "(except log_*.txt) into your existing ux0:data/wowvita/classic/ folder; do not copy it as wrath "
                   "or replace the classic folder.";
        return "Done in %1. Partial update: merge the contents of the output folder (except log_*.txt) into your "
               "existing ux0:data/wowvita/classic/ folder (or beside your packs in ux0:data/wowvita/ itself for an older loose-file install; partial files anywhere else are ignored); do not replace that folder.";
    }
    if (isClassicFolderName(out))
        return "Done in %1. Copy the output folder itself (classic, except log_*.txt inside it) into ux0:data/wowvita/ on the Vita.";
    if (isWrathFolderName(out))
        return "Done in %1. WARNING: the output folder is named wrath, but this converter made classic data. "
               "Rename it to classic, then copy it into ux0:data/wowvita/; do not copy it as the wrath folder.";
    return "Done in %1. Copy the contents of the output folder (except log_*.txt) into ux0:data/wowvita/classic/ on the Vita (older loose-file installs: into ux0:data/wowvita/ itself, and delete stale commonu*.w3dp/map*u*.w3dp overlays after a full reconvert).";
}
// Saved output from before the version folders: "...\\wowvita" was the old drop-in folder
// name. Point it at the sibling "classic" folder instead, so the next conversion lands in a
// folder that can be copied as-is. Only that exact basename is rewritten; a folder the user
// named anything else is left alone.
inline std::string migrateSavedOutput(const std::string& out) {
    std::string b = outputBasename(out);
    for (char& ch : b) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    if (b != "wowvita") return out;
    const std::string p = stripSlash(out);
    return p.substr(0, p.size() - outputBasename(out).size()) + "classic";
}

// Whether a preset needs the game's Data folder (the horizon step reads the packs only).
inline bool needsData(Preset pr) { return pr != Preset::Horizon; }

}  // namespace w3vita
