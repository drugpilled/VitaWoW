#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Data compatibility - build 1258", "The client warns when converted world data is outdated. The warning can be dismissed for the session."},
    {"Ranged combat and ammunition", "Ammunition selection and thrown weapon consumption have been improved, including stack counts and durability."},
    {"Regional companion recruitment", "Innkeepers recruit companions from local races, following faction and class restrictions."},
    {"Companion equipment", "Updated equipment and inventory controls, including slot locking and item selection."},
    {"World lighting", "Improved indoor lighting and authored colors on buildings and scenery."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
