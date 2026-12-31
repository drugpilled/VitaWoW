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

    const float lh = (float)HudList::lineHeight();
    auto rowsOf = [&](const Box& b) { return (int)lroundf((b.y1 - b.y0) / lh); };
    auto scaleTo = [&](float k) { hudSetScale(k); hudSetTouchScale(k); };
    auto party = [&](int n) {
        s.party.inGroup = n > 0;
        s.party.members.clear();
        for (int i = 0; i < n; ++i) {
            PartyMember m;
            m.guid = 100u + (unsigned)i; m.name = "Companion"; m.status = 1;
            s.party.members.push_back(m);
        }
    };

    CHECK(added(in).empty(), "no messages: nothing drawn");
    for (int i = 0; i < 7; ++i) say(s, Chat::Say, "Old", "hi");
    CHECK(rowsOf(boxOf(added(in))) == 5, "five short messages of seven (%d rows)", rowsOf(boxOf(added(in))));

    // the block keeps its place and grows with the HUD
    s.chat.clear();
    say(s, Chat::Guild, "Morga", "anyone for Wailing Caverns tonight?");
    say(s, Chat::Whisper, "Ponuno", "hi");
    say(s, Chat::Loot, "", "You receive loot: |cffffffff|Hitem:769:0:0:0|h[Chunk of Boar Meat]|h|r.");
    say(s, Chat::System, "", "Discovered The Rolling Plains: 85 experience gained");
    float w1 = 0;
    for (float k : {1.0f, 0.75f, 0.6f, 1.2f}) {
        scaleTo(k);
        const Box b = boxOf(added(in));
        if (k == 1.0f) w1 = b.x1 - b.x0;
        CHECK(b.y1 <= hudH() - 71 && b.y1 > hudH() - 73 - lh, "scale %.2f: ends just above the D-pad cluster (%.1f of %d)", k, b.y1, hudH());
        CHECK(b.x0 >= 0 && b.x1 <= hudW() * 0.51f, "scale %.2f: stays on the left (%.1f of %d)", k, b.x1, hudW());
        CHECK(fabsf((b.x1 - b.x0) - w1) < 0.6f, "scale %.2f: the same block in HUD units, so it scales with the HUD", k);
    }
    scaleTo(0.75f);
    shot("alone");
    const std::vector<HudQuad> before = added(in);
    CHECK(same(before, added(in)), "the same lines draw the same");

    // fading: whole for half a minute, then gone within three seconds
    in.nowMs = 1000 + 29000;
    CHECK(same(before, added(in)), "not faded after 29 s");
    in.nowMs = 1000 + 31500;
    const std::vector<HudQuad> half = added(in);
    CHECK(half.size() == before.size() && (half[1].color >> 24) < (before[1].color >> 24), "fading after 31.5 s");
    in.nowMs = 1000 + 33000;
    CHECK(added(in).empty(), "gone after 33 s");
    in.nowMs = 1000;

    // a long message is wrapped, not cut; one longer than the whole block keeps its beginning
    s.chat.clear();
    say(s, Chat::Party, "Morga", "meet at the entrance, bring water and a few potions, we go in together");
    CHECK(rowsOf(boxOf(added(in))) >= 3, "a long message takes several rows (%d)", rowsOf(boxOf(added(in))));
    say(s, Chat::Party, "Morga", std::string(400, 'x').c_str());
    CHECK(rowsOf(boxOf(added(in))) == 8, "never more than eight rows (%d)", rowsOf(boxOf(added(in))));

    // the frames win: never an overlap at any size and party, and no chat at all when there is no room
    s.chat.clear();
    say(s, Chat::Guild, "Morga", "anyone for Wailing Caverns tonight? we still need a healer");
    say(s, Chat::Say, "Ponuno", "hello there");
    say(s, Chat::Party, "Morga", "ready when you are");
    for (float k : {0.6f, 0.75f, 0.9f, 1.0f, 1.2f})
        for (int n = 0; n <= 4; ++n) {
            scaleTo(k);
            party(n);
            const std::vector<HudQuad> q = added(in);   // (also lays the frames out: g_partyBtn)
            uint64_t who = 0;
            int end = 0;   // the lowest point of the frames and their fold button
            for (int y = 0; y < hudH(); ++y) if (hudPartyTap(40, y, &who) == 1) end = y;
            CHECK(!n || end > 0, "the party frames are there");
            CHECK(q.empty() || boxOf(q).y0 > end, "scale %.2f, %d companions: no overlap (%.1f, frames to %d)", k, n, boxOf(q).y0, end);
            if (n == 0) CHECK(!q.empty(), "scale %.2f alone: shown", k);
            if (k == 1.0f && n == 4) CHECK(q.empty(), "a full party at 100%%: no chat");
            if (k == 0.6f && n == 4) CHECK(!q.empty(), "a full party at 60%%: there is room");
        }
    scaleTo(0.75f); party(2);
    shot("party");
    scaleTo(1.0f); party(4);
    shot("party_full");
    party(0);

    // the settings page: every language's page is drawn for looking at, the button toggles the setting
    PadConfig cfg;
    ActionLayout bars;
    float pos[3] = {0, 0, 0};
    GameUi ui;
    GameUi::Input ui_in{0, false, 0, 0, pos, 0.0f, 1000, "Testone", nullptr, &cfg, &bars};
    ui.tab_ = GameUi::Tab::Settings; ui.subSettings_ = 3;   // Interface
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
