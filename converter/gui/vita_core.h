// w3dvita core (portable, tested on Linux by tests/vita_core_test.cpp): what each button of the WoWVita converter window runs.
// The steps are the ones of tools/windows/*.cmd, so the window and the scripts make the same files.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "gui_core.h"

namespace w3vita {

enum class Preset { Test, All, Texts, GrassSky, Maps, Horizon };

struct PresetInfo { Preset id; const char* button; const char* what; };
inline const std::vector<PresetInfo>& presets() {
    static const std::vector<PresetInfo> v = {
        {Preset::Test, "Quick test", "Elwynn Forest and Northshire, interface and sound. Start with this one."},
        {Preset::All, "Whole game", "Every map and dungeon, interface and sound (about 5 GB of disk space)."},
        {Preset::Texts, "Update texts", "Only the text files (spells, descriptions ...) again."},
        {Preset::GrassSky, "Update grass and sky", "Grass and animated skies, for a pack made before them."},
        {Preset::Maps, "Update map pictures", "Only the world map pictures (ui_maps.w3dp)."},
        {Preset::Horizon, "Horizon meshes", "After a whole-game conversion: far buildings as one light mesh (a few minutes). The slow city visibility lists are an option below."},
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

// The languages of the language button (bottom corner of the window): label and --locale code. The client must carry them
// (a Data\<code>\ folder, or that is the language the client was installed in).
struct LangInfo { const char* label; const char* code; };
inline const std::vector<LangInfo>& languages() {
    static const std::vector<LangInfo> v = {{"English", "enUS"}, {"Deutsch", "deDE"}, {"Français", "frFR"}, {"Español", "esES"}, {"Русский", "ruRU"}};
    return v;
}

// The steps of a preset. `exists` tells whether a file is there (the horizon / visibility steps need the world packs).
inline std::vector<w3gui::Step> steps(Preset pr, const std::string& data, const std::string& out, bool horizonAfter, bool pvs,
                                      const std::function<bool(const std::string&)>& exists, const std::string& locale = "enUS") {
    using w3gui::Step;
    using w3gui::joinPath;
    std::vector<Step> v;
    auto conv = [&](const char* title, const char* log, std::vector<std::string> a) {
        Step s;
        s.title = title;
        s.logFile = log;
        s.args = {"--data", data};
        for (auto& x : a) s.args.push_back(x);
        if (!locale.empty() && locale != "enUS") { s.args.push_back("--locale"); s.args.push_back(locale); }   // the game language of the texts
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
    switch (pr) {
        case Preset::Test:
            v.push_back(conv("Interface and texts", "log_ui.txt", {"--ui", "-o", joinPath(out, "ui.w3dp")}));
            v.push_back(conv("Sound and music", "log_sound.txt", {"--sound", "-o", joinPath(out, "sound")}));
            v.push_back(conv("Elwynn Forest and Northshire", "log_map.txt",
                             {"--map", "Azeroth", "--tiles", "30", "46", "34", "50", "--creatures", "--players", "--transports", "--vita",
                              "-o", joinPath(out, "test.w3dp")}));
            break;
        case Preset::All:
            v.push_back(conv("The whole game (interface, sound, every map and dungeon)", "log_all.txt", {"--all", "--vita", "-o", out}));
            if (horizonAfter) horizon(false);
            break;
        case Preset::Texts:
            v.push_back(conv("Text files", "log_texts.txt", {"--texts-only", "-o", joinPath(out, "texts.w3dp")}));
            break;
        case Preset::GrassSky:
            v.push_back(conv("Grass and animated skies", "log_extras.txt", {"--vita", "--extras", "-o", out}));
            break;
        case Preset::Maps:
            v.push_back(conv("Map pictures", "log_maps.txt", {"--ui", "--ui-maps-only", "-o", joinPath(out, "ui_maps.w3dp")}));
            break;
        case Preset::Horizon:
            horizon(true);
            break;
    }
    return v;
}

// Whether a preset needs the game's Data folder (the horizon step reads the packs only).
inline bool needsData(Preset pr) { return pr != Preset::Horizon; }

}  // namespace w3vita
