// The on-screen chat (Settings > Interface > Show on screen > Chat): which lines it shows, where, and that the made texts
// follow new lines. Also writes pictures of the HUD and of the settings page.   screen_chat_test outdir
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#define private public
#define protected public
#include "game_ui.hpp"
#include "ui_raster.hpp"
#include "ui_style.hpp"
#undef private
#undef protected

void uiWriteFileAsync(const char*, const std::string&) {}
namespace perf { void event(const char*, ...) {} }

using namespace w3n;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void say(GameSession& s, uint8_t type, const char* name, const char* text) {
    ChatLine l;
    l.ms = 1000; l.type = type; l.name = name; l.text = text;
    s.addLine(l);
}

// What the option adds to the HUD: the quads drawn with it on and not with it off (they are one run in the list).
static std::vector<HudQuad> added(HudInput in) {
    HudList off, on;
    in.screenChat = false; hudBuildGame(off, in);
    in.screenChat = true; hudBuildGame(on, in);
    size_t a = 0;
    while (a < off.q.size() && !memcmp(&off.q[a], &on.q[a], sizeof(HudQuad))) ++a;
    return {on.q.begin() + (long)a, on.q.begin() + (long)(a + on.q.size() - off.q.size())};
}
struct Box { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; };
static Box boxOf(const std::vector<HudQuad>& q) {
    Box b;
    for (const HudQuad& k : q) {
        b.x0 = std::min(b.x0, k.x0 / (float)kHudSub); b.y0 = std::min(b.y0, k.y0 / (float)kHudSub);
        b.x1 = std::max(b.x1, k.x1 / (float)kHudSub); b.y1 = std::max(b.y1, k.y1 / (float)kHudSub);
    }
    return b;
}
static bool same(const std::vector<HudQuad>& a, const std::vector<HudQuad>& b) {
    return a.size() == b.size() && (a.empty() || !memcmp(a.data(), b.data(), a.size() * sizeof(HudQuad)));
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    GameSession s;
    s.selfName = "Tennsur";
    {
        WorldObject me;
        me.guid = 1; me.type = ObjType::Player; me.self = true; me.hasPos = true;
        me.fields.assign(UF::PLAYER_END, 0);
        me.fields[UF::UNIT_HEALTH] = me.fields[UF::UNIT_MAXHEALTH] = 235;
        me.fields[UF::UNIT_LEVEL] = 9;
        s.objects.objs_[1] = me;
        s.objects.setSelf(1);
        s.self_ = 1;
    }
    HudPadView pv;
    pv.show = true;
    HudInput in;
    in.game = &s; in.nowMs = 1000; in.selfName = "Tennsur"; in.pad = &pv; in.l2r2 = 2; in.microMenu = 8; in.compass = true;
    in.durParts[0] = in.durParts[2] = in.durParts[6] = 10;   // the figure on the right, to compare the height with
    auto shot = [&](const char* name) {
        HudInput p = in;
        p.screenChat = true;
        HudList l, t;
        hudBuildGame(l, p);
        hudBuildTouch(t, p);
        Canvas c(hudW() * kHudSub, hudH() * kHudSub);
        c.backdrop();
        c.draw(l);
        if (hudScale() == hudTouchScale()) c.draw(t);
        c.png(dir + "/screen_chat_" + name + ".png");
    };

    CHECK(added(in).empty(), "no messages: nothing drawn");
    say(s, Chat::Say, "Old", "this line is the seventh from the end");
    say(s, Chat::Say, "Old", "this line is the sixth from the end");
    say(s, Chat::ChannelNotice, "", "Joined Channel: [2. LocalDefense - The Barrens]");
    say(s, Chat::Guild, "Morga", "anyone for Wailing Caverns tonight?");
    say(s, Chat::Whisper, "Ponuno", "hi");
    say(s, Chat::Loot, "", "You receive loot: |cffffffff|Hitem:769:0:0:0|h[Chunk of Boar Meat]|h|r.");
    say(s, Chat::System, "", "Discovered The Rolling Plains: 85 experience gained and a very long tail");

    const float lh = (float)HudList::lineHeight();
    for (float scale : {1.0f, 0.75f, 0.6f, 1.2f}) {
        hudSetScale(scale); hudSetTouchScale(scale);
        const Box b = boxOf(added(in));
        CHECK(b.y1 <= hudH() - 71 && b.y1 > hudH() - 73 - lh, "scale %.2f: ends just above the D-pad cluster (%.1f of %d)", scale, b.y1, hudH());
        CHECK(b.y0 >= hudH() - 73 - 5 * lh - 1 && b.y0 < hudH() - 73 - 4 * lh, "scale %.2f: five rows (%.1f)", scale, b.y0);
        CHECK(b.x0 >= 0 && b.x1 <= hudW() * 0.38f, "scale %.2f: stays on the left (%.1f of %d)", scale, b.x1, hudW());
    }
    hudSetScale(0.75f); hudSetTouchScale(0.75f);
    shot("alone");

    const std::vector<HudQuad> before = added(in);
    CHECK(same(before, added(in)), "the same lines draw the same");
    {   // the two oldest lines are not among the shown
        const std::string t = s.chat[1].text;
        s.chat[1].text = "changed"; ++s.chatCount;
        CHECK(same(before, added(in)), "only the latest five are shown");
        s.chat[1].text = t;
    }
    say(s, Chat::Party, "Morga", "ready");
    CHECK(!same(before, added(in)), "a new line shows at once");

    // companions: their frames come down the left side, the chat moves beside them
    hudSetScale(1.0f); hudSetTouchScale(1.0f);
    const float alone = boxOf(added(in)).x0;
    s.party.inGroup = true;
    for (int i = 0; i < 4; ++i) {
        PartyMember m;
        m.guid = 100u + (unsigned)i; m.name = "Companion"; m.status = 1;
        s.party.members.push_back(m);
    }
    CHECK(alone < 12 && boxOf(added(in)).x0 > 104, "beside the party frames (%.1f)", boxOf(added(in)).x0);
    shot("party");

    // the settings page: every language's page is drawn for looking at, the button toggles the setting
    PadConfig cfg;
    ActionLayout bars;
    float pos[3] = {0, 0, 0};
    GameUi ui;
    GameUi::Input ui_in{0, false, 0, 0, pos, 0.0f, 1000, "Testone", nullptr, &cfg, &bars};
    ui.tab_ = GameUi::Tab::Settings; ui.subSettings_ = 2;
    for (int lang = 0; lang < 2; ++lang) {
        cfg.lang = lang;
        ui_in.nowMs += 300;
        ui.draw(s, ui_in, 30.0f, 85);
        Canvas c(kTouchW * 4, kTouchH * 4);
        c.draw(ui.screen());
        c.png(dir + "/screen_chat_settings_" + (lang ? "ru" : "en") + ".png");
    }
    int found = 0;
    for (const auto& b : ui.buttons_) found += b.act == GameUi::Act::Setting && b.arg == 285;
    CHECK(found == 1, "one Chat button on the Interface page (%d)", found);

    printf(fails ? "%d FAILED\n" : "screen chat: all passed\n", fails);
    return fails ? 1 : 0;
}
