// Stage 5.29: the glue screens on the PC. Draws login, realm list, character list and creation (both screens) with the
// PC rasteriser and drives them with simulated buttons and taps: every control must lead to its action, dialogs must be
// modal, the look must stay inside what the race has.
//   glue_test <outdir> [ui.w3dp] [glue.txt] [lang]
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "glue_ui.hpp"
#include "ui_raster.hpp"
#include "ui_style.hpp"
#include "w3d_character.h"

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

constexpr uint32_t A = 1, B = 2, SEL = 4, START = 8, RIGHT = 16, LEFT = 32, UP = 64, DOWN = 128, R = 256, L = 512, X = 1024,
                   Y = 2048;

static std::vector<std::pair<std::string, Canvas>> g_shots;

struct Rig {
    GlueUi ui;
    GlueModel m;
    HudList top, bottom;
    std::string dir;
    GlueAction step(uint32_t down = 0, int tx = -1, int ty = -1, uint32_t held = 0, float dt = 1.0f / 30) {
        GlueInput in;
        in.down = down;
        in.held = held | down;
        in.dt = dt;
        if (tx >= 0) { in.touchDown = true; in.touching = true; in.tx = tx; in.ty = ty; }
        GlueAction a = ui.update(m, in);
        ui.buildTop(top, m);
        ui.buildBottom(bottom, m);
        return a;
    }
    void settle() { step(); step(); }   // a new screen takes a frame to build its widgets
    void shot(const std::string& name) {
        Canvas t(kHudW, kHudH), b(kTouchW, kTouchH);
        t.backdrop();
        t.draw(top);
        b.draw(bottom);
        Canvas both(kHudW, kHudH + kTouchH, 0xFF000000u);
        both.blit(t, 0, 0);
        both.blit(b, (kHudW - kTouchW) / 2, kHudH);
        both.png(dir + "/glue_" + name + ".png");
        g_shots.push_back({name, both});
    }
};

// A CHRS blob with a few looks: skins 0..2, faces 0..3 for skin 0 and 0..1 for the others, hair styles 0..4 with colours
// (style 2: colours 0..1 only), facial 0..2.
static std::vector<uint8_t> fakeChrs() {
    std::vector<W3dCharSection> sec;
    for (uint8_t sk = 0; sk < 3; ++sk) sec.push_back({W3D_CSEC_SKIN, 0, sk, 0, {0, 0}});
    for (uint8_t f = 0; f < 4; ++f) sec.push_back({W3D_CSEC_FACE, f, 0, 0, {0, 0}});
    for (uint8_t sk = 1; sk < 3; ++sk)
        for (uint8_t f = 0; f < 2; ++f) sec.push_back({W3D_CSEC_FACE, f, sk, 0, {0, 0}});
    for (uint8_t hs = 0; hs < 5; ++hs)
        for (uint8_t hc = 0; hc < (hs == 2 ? 2 : 6); ++hc) sec.push_back({W3D_CSEC_HAIR, hs, hc, 0, {0, 0}});
    std::vector<W3dCharStyle> st;
    for (uint8_t v = 0; v < 3; ++v) st.push_back({1, v, {0, 0, 0}});
    W3dCharHeader h{};
    h.race = 1;
    h.sectionCount = (uint32_t)sec.size();
    h.styleCount = (uint32_t)st.size();
    h.offSections = sizeof h;
    h.offStyles = (uint32_t)(sizeof h + sec.size() * sizeof(W3dCharSection));
    std::vector<uint8_t> b(h.offStyles + st.size() * sizeof(W3dCharStyle));
    memcpy(b.data(), &h, sizeof h);
    memcpy(b.data() + h.offSections, sec.data(), sec.size() * sizeof(W3dCharSection));
    memcpy(b.data() + h.offStyles, st.data(), st.size() * sizeof(W3dCharStyle));
    return b;
}

int main(int argc, char** argv) {
    Rig r;
    r.dir = argc > 1 ? argv[1] : ".";
    if (argc > 2 && argv[2][0]) {
        char err[160] = "";
        if (!ui::assets().open(argv[2], err, sizeof err)) std::printf("ui pack: %s (stub skin)\n", err);
    }
    glue::Texts texts;
    if (argc > 3 && argv[3][0]) texts.load(argv[3]);
    {   // 7.18: glue.txt's L line is the game language the client announces to the server
        const std::string p = r.dir + "/glue_locale.txt";
        FILE* f = fopen(p.c_str(), "w");
        CHECK(f != nullptr);
        if (f) { fputs("L\truRU\nT\tKEY\tValue\n", f); fclose(f); }
        glue::Texts t;
        CHECK(t.load(p.c_str()) && t.gameLocale() == "ruRU");
    }
    texts.addZone(12, "Elwynn Forest");
    texts.addZone(141, "Teldrassil");
    ui::g_lang = argc > 4 ? std::atoi(argv[4]) : 0;
    r.m.texts = &texts;

    // ------------------------------------------------------------ login
    r.m.screen = GlueScreen::Login;
    r.m.server = "logon.example.org:3724";
    r.m.account = "TESTACCOUNT";
    r.settle();
    r.shot("login");
    CHECK(r.step(A) == GlueAction::EditAccount);                    // the account field has the focus first
    r.step(UP);
    CHECK(r.step(A) == GlueAction::EditServer);
    r.step(DOWN); r.step(DOWN);
    CHECK(r.step(A) == GlueAction::EditPassword);
    r.m.havePassword = true;
    r.step(DOWN);
    CHECK(r.step(A) == GlueAction::Login);
    r.step(RIGHT);
    CHECK(r.step(A) == GlueAction::Offline || r.step(A) == GlueAction::Quit);
    CHECK(r.step(START) == GlueAction::Quit);
    CHECK(r.step(0, 160, 24 + 2 * 34 + 10) == GlueAction::EditPassword);   // tap the password row
    CHECK(r.step(0, 160, 140) == GlueAction::Login);
    CHECK(r.step(0, 160, 220) == GlueAction::Offline);   // bottom row, middle slot (the picker took its old place)
    CHECK(r.step(0, 274, 145) == GlueAction::ToggleProtocol);   // beside Login now (the language picker took its slot)
    CHECK(r.step(0, 160, 184) == GlueAction::ToggleLog);
    // The version picker above the Changelog button: placement, disabled states, selection.
    {
        Rig vp;
        vp.dir = r.dir;
        vp.m.screen = GlueScreen::Login;
        vp.settle();
        int vx, vy, vw, vh, cx, cy, cw, ch;
        CHECK(vp.ui.versionRectForTest(1, vx, vy, vw, vh) && vp.ui.changelogRectForTest(cx, cy, cw, ch));
        CHECK(vy + vh <= cy && vx >= cx && vx + vw <= cx + cw);   // above Changelog, same column, unoccluded
        int wx, wy, ww, wh;
        CHECK(vp.ui.versionRectForTest(2, wx, wy, ww, wh) && wy == vy && wx + ww <= cx + cw);
        // Classic only on the card: Wrath is shown but not selectable. Tapping the running
        // Classic still selects it: that writes Classic over a stale/changed-mind preference
        // (the fallback notice's remedy), so it must not be a dead button.
        CHECK(vp.step(0, 83, 184) == GlueAction::None);            // tap Wrath (bottom picker, right half)
        CHECK(vp.step(0, 32, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 1);
        vp.shot("login_picker_classic_only");
        // Wrath data present but this build cannot run it yet: still disabled, and tapping the
        // running Classic is how a saved Wrath preference is undone.
        vp.m.wrathData = true;
        vp.step();
        CHECK(vp.step(0, 83, 184) == GlueAction::None);
        CHECK(vp.step(0, 32, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 1);
        vp.shot("login_picker_wrath_unsupported");
        // Both present and supported: picking Wrath asks for the switch (applies next start),
        // and picking the running Classic again undoes that choice before restarting.
        vp.m.wrathSupported = true;
        vp.step();
        CHECK(vp.step(0, 83, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 2);
        CHECK(vp.step(0, 32, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 1);
        vp.shot("login_picker_both");
        // Running Wrath: Classic is selectable, tapping Wrath re-saves Wrath (undo), and
        // Offline is disabled (classic-only, driven by the profile's offlineSupported,
        // which login fills from the profile).
        vp.m.gameVersion = 2;
        vp.m.offlineSupported = false;
        vp.step();
        CHECK(vp.step(0, 83, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 2);
        CHECK(vp.step(0, 32, 184) == GlueAction::SelectGameVersion && vp.ui.versionChoice == 1);
        CHECK(vp.step(0, 160, 220) == GlueAction::None);           // Offline tap does nothing under Wrath
    }
    // The language picker above the version picker: placement on both screens, tap cycling through
    // en/ru/es/de/fr/ptBR and wrapping, pad Left/Right cycling while focused, A cycling forward.
    // (login.cpp applies each pick with ui::setLanguage and persists it; here the rig plays that
    // part by feeding the choice back into the model, as fillModel does from ui::g_lang.)
    {
        Rig lp;
        lp.dir = r.dir;
        lp.m.screen = GlueScreen::Login;
        lp.m.language = 0;
        lp.settle();
        int lx, ly, lw, lh2, vx, vy, vw, vh;
        CHECK(lp.ui.languageRectForTest(true, lx, ly, lw, lh2) && lp.ui.versionRectForTest(1, vx, vy, vw, vh));
        CHECK(ly + lh2 <= vy && lx == vx && lw == 100);   // directly above the version picker, same column
        int bx, by, bw, bh;
        CHECK(lp.ui.languageRectForTest(false, bx, by, bw, bh));
        CHECK(bx + bw <= 90 && by == 130 && bh == 30);    // touch target flanking Login, full height
        lp.shot("login_language_en");
        for (int want = 1; want <= 6; ++want) {
            CHECK(lp.step(0, bx + bw / 2, by + bh / 2) == GlueAction::CycleLanguage);
            CHECK(lp.ui.languageChoice == want % 6);
            lp.m.language = lp.ui.languageChoice;          // login.cpp applies the pick at once
            lp.step();
            if (want == 1) lp.shot("login_language_ru");
            if (want == 5) lp.shot("login_language_ptbr");
        }
        CHECK(lp.m.language == 0);                         // wrapped back to English
        // Pad: Left from the account field reaches the picker; Right/Left cycle, A cycles forward,
        // Down moves off it again (to the Changelog button below).
        lp.step(LEFT);
        CHECK(lp.step(RIGHT) == GlueAction::CycleLanguage && lp.ui.languageChoice == 1);
        lp.m.language = 1; lp.step();
        CHECK(lp.step(LEFT) == GlueAction::CycleLanguage && lp.ui.languageChoice == 0);
        lp.m.language = 0; lp.step();
        CHECK(lp.step(A) == GlueAction::CycleLanguage && lp.ui.languageChoice == 1);
        lp.m.language = 1; lp.step();
        lp.step(DOWN);
        CHECK(lp.step(A) != GlueAction::CycleLanguage && lp.ui.changelogOpenForTest());
        CHECK(lp.step(B) == GlueAction::None && !lp.ui.changelogOpenForTest());
        // The real installed list (main.cpp, from base + lang/<locale>/): what cycles, and the
        // pick carries both the UI index and the locale code. esMX data rides the Spanish UI;
        // the current selection is found by code, not by the shared UI index. A language with
        // no converted data (deDE here) still cycles, shown marked UI-only.
        std::vector<GlueLanguageOption> installed = {
            {0, "enUS", "English", true}, {2, "esMX", "Español (MX)", true},
            {3, "deDE", "Deutsch", false}, {5, "ptBR", "Português", true}};
        lp.m.languages = &installed;
        lp.m.language = 0;
        lp.m.languageCode = "enUS";
        lp.step();
        CHECK(lp.step(0, bx + bw / 2, by + bh / 2) == GlueAction::CycleLanguage);
        CHECK(lp.ui.languageChoice == 2 && lp.ui.languageChoiceCode == "esMX");
        lp.m.language = lp.ui.languageChoice;
        lp.m.languageCode = lp.ui.languageChoiceCode;
        lp.step();
        CHECK(lp.step(0, bx + bw / 2, by + bh / 2) == GlueAction::CycleLanguage);
        CHECK(lp.ui.languageChoice == 3 && lp.ui.languageChoiceCode == "deDE");   // UI-only, marked
        lp.m.language = lp.ui.languageChoice;
        lp.m.languageCode = lp.ui.languageChoiceCode;
        lp.step();
        lp.shot("login_language_ui_only");
        CHECK(lp.step(0, bx + bw / 2, by + bh / 2) == GlueAction::CycleLanguage);
        CHECK(lp.ui.languageChoice == 5 && lp.ui.languageChoiceCode == "ptBR");
        lp.m.language = lp.ui.languageChoice;
        lp.m.languageCode = lp.ui.languageChoiceCode;
        lp.step();
        CHECK(lp.step(0, bx + bw / 2, by + bh / 2) == GlueAction::CycleLanguage);
        CHECK(lp.ui.languageChoice == 0 && lp.ui.languageChoiceCode == "enUS");   // wraps the list
        lp.shot("login_language_installed");
    }
    // Changelog: modal input, scroll bounds, scrollbar and reopening.
    {
        Rig cl;
        cl.dir = r.dir;
        cl.settle();
        CHECK(cl.step(0,50,220) == GlueAction::None && cl.ui.changelogOpenForTest());
        CHECK(cl.ui.changelogScrollForTest() == 0 && cl.ui.changelogMaxForTest() > 0);
        cl.shot("changelog");
        CHECK(cl.step(START) == GlueAction::None && cl.ui.changelogOpenForTest());
        CHECK(cl.step(0,160,140) == GlueAction::None && cl.ui.changelogOpenForTest());
        cl.step();
        for (int i=0;i<100;++i) cl.step(DOWN);
        CHECK(cl.ui.changelogScrollForTest() == cl.ui.changelogMaxForTest());
        cl.shot("changelog_end");
        for (int i=0;i<100;++i) cl.step(UP);
        CHECK(cl.ui.changelogScrollForTest() == 0);
        GlueInput drag;
        drag.touchDown = drag.touching = true; drag.tx=100; drag.ty=180;
        CHECK(cl.ui.update(cl.m,drag) == GlueAction::None);
        drag.touchDown=false; drag.ty=80;
        CHECK(cl.ui.update(cl.m,drag) == GlueAction::None && cl.ui.changelogScrollForTest()>0);
        cl.step();
        CHECK(cl.step(0,kTouchW-14,kTouchH-37) == GlueAction::None);
        CHECK(cl.ui.changelogScrollForTest() == cl.ui.changelogMaxForTest());
        CHECK(cl.step(B) == GlueAction::None && !cl.ui.changelogOpenForTest());
        CHECK(cl.step(0,50,220) == GlueAction::None && cl.ui.changelogScrollForTest()==0);
        CHECK(cl.step(0,kTouchW/2,kTouchH-18) == GlueAction::None && !cl.ui.changelogOpenForTest());
        CHECK(cl.step(0,160,140) == GlueAction::Login);
    }
    // waiting and errors
    r.m.wait = "Connecting...";
    r.step();
    r.shot("login_wait");
    CHECK(r.step(0, 160, 140) == GlueAction::CancelWait);            // the dialog is modal: the tap is its Cancel
    r.step();                                                        // (the caller clears it; still up here, seen again)
    CHECK(r.step(A) == GlueAction::CancelWait);
    r.m.wait.clear();
    r.m.message = "Unable to connect. Please check your Internet connection and try again.";
    r.step();
    r.shot("login_error");
    CHECK(r.step(0, 160, 140) == GlueAction::DismissMessage);        // modal: the tap is its Okay, not Login
    r.step();
    CHECK(r.step(B) == GlueAction::DismissMessage);
    r.m.message.clear();

    // ------------------------------------------------------------ realm list
    std::vector<w3n::Realm> realms(3);
    realms[0].name = "Stonetavern"; realms[0].icon = 1; realms[0].population = 1.6f; realms[0].characters = 2;
    realms[1].name = "Test Realm (RP)"; realms[1].icon = 6; realms[1].population = 0.4f;
    realms[2].name = "Closed Realm"; realms[2].flags = 2;
    r.m.realms = &realms;
    r.m.screen = GlueScreen::RealmList;
    r.settle();
    r.shot("realms");
    r.step(DOWN);
    CHECK(r.ui.realm == 1);
    CHECK(r.step(A) == GlueAction::RealmAccept);
    CHECK(r.step(B) == GlueAction::RealmCancel);
    CHECK(r.step(0, 100, 22 + 2 * 30 + 5) == GlueAction::None && r.ui.realm == 2);   // a tap chooses ...
    CHECK(r.step(0, 100, 22 + 2 * 30 + 5) == GlueAction::RealmAccept);              // ... a second one accepts
    CHECK(r.step(0, 60, 210) == GlueAction::RealmAccept);
    CHECK(r.step(0, 200, 210) == GlueAction::RealmCancel);

    // ------------------------------------------------------------ character list
    std::vector<w3n::Character> chars(2);
    chars[0].name = "Ponuno"; chars[0].race = 1; chars[0].cls = 2; chars[0].level = 12; chars[0].zone = 12;
    chars[1].name = "Thrallson"; chars[1].race = 2; chars[1].cls = 7; chars[1].level = 60; chars[1].zone = 141;
    r.m.chars = &chars;
    r.m.realmName = "Stonetavern";
    r.m.screen = GlueScreen::CharSelect;
    r.settle();
    r.shot("chars");
    r.step(DOWN);
    CHECK(r.ui.character == 1);
    r.step(0, -1, -1, L, 0.5f);
    CHECK(r.ui.modelYaw > 0.5f);                                                     // L turns the model
    CHECK(r.step(A) == GlueAction::EnterWorld);
    CHECK(r.step(X) == GlueAction::CreateNew);
    CHECK(r.step(SEL) == GlueAction::ChangeRealm);
    CHECK(r.step(B) == GlueAction::Back);
    r.step(Y);                                                                       // delete: asks first
    r.shot("chars_delete");
    CHECK(r.step(B) == GlueAction::None);
    r.step(Y);
    CHECK(r.step(A) == GlueAction::DeleteCharacter);
    CHECK(r.step(0, 40, 225) == GlueAction::None);                                   // the touch Delete asks too ...
    CHECK(r.step(0, 160 - 92 + 20, 120 + 10) != GlueAction::EnterWorld);             // (modal)
    r.step(B);
    CHECK(r.step(0, 100, 2 + 5) == GlueAction::None && r.ui.character == 0);         // tap a row
    CHECK(r.step(0, 100, 2 + 5) == GlueAction::EnterWorld);                          // again: enter the world
    CHECK(r.step(0, 230, 195) == GlueAction::CreateNew);
    CHECK(r.step(0, 150, 225) == GlueAction::ChangeRealm);
    std::vector<w3n::Character> none;
    r.m.chars = &none;
    r.step();
    r.shot("chars_empty");
    CHECK(r.step(A) == GlueAction::None);
    r.m.chars = &chars;

    // ------------------------------------------------------------ character creation
    std::vector<uint8_t> chrs = fakeChrs();
    glue::appearanceFrom(chrs.data(), (uint32_t)chrs.size(), 0, 0, r.m.appearance);
    CHECK(r.m.appearance.skins.size() == 3 && r.m.appearance.faces.size() == 4 && r.m.appearance.hairStyles.size() == 5 &&
          r.m.appearance.hairColors.size() == 6 && r.m.appearance.facials.size() == 3);
    glue::Appearance a2;
    glue::appearanceFrom(chrs.data(), (uint32_t)chrs.size(), 1, 2, a2);
    CHECK(a2.faces.size() == 2 && a2.hairColors.size() == 2);                        // faces per skin, colours per style
    r.m.appearanceKnown = true;
    r.m.screen = GlueScreen::CharCreate;
    r.settle();
    r.ui.startCreate(1, 0, r.m);
    r.ui.create.name = "Newhero";
    r.step();
    r.shot("create_race");
    CHECK(r.ui.create.race == 1 && r.ui.create.cls == 1);                            // Human, the first class: Warrior
    // the race grid: Human -> Horde column (Orc), select it
    r.step(RIGHT);
    r.step(A);
    CHECK(r.ui.create.race == 2);
    r.step(DOWN); r.step(DOWN); r.step(A);                                           // Tauren
    CHECK(r.ui.create.race == 6);
    CHECK(glue::allowed(6, r.ui.create.cls));
    r.ui.create.cls = 11;                                                            // a druid
    for (int i = 0; i < 3; ++i) r.step(UP);
    r.step(A);                                                                       // Orc: no druids -> the first Orc class
    CHECK(r.ui.create.race == 2 && r.ui.create.cls == 1);
    // the look rows: focus one with the D-pad and turn it with left / right
    for (int i = 0; i < 12; ++i) r.step(RIGHT);                                     // to the right column
    for (int i = 0; i < 4; ++i) r.step(DOWN);
    const GlueCreate before = r.ui.create;
    r.step(RIGHT);
    const GlueCreate after = r.ui.create;
    const bool changed = before.skin != after.skin || before.face != after.face || before.hairStyle != after.hairStyle ||
                         before.hairColor != after.hairColor || before.facial != after.facial;
    CHECK(changed);
    for (int i = 0; i < 40; ++i) r.step(i & 1 ? RIGHT : LEFT);
    r.ui.clampLook(r.m.appearance);
    CHECK(std::find(r.m.appearance.skins.begin(), r.m.appearance.skins.end(), r.ui.create.skin) != r.m.appearance.skins.end());
    r.step(X);                                                                      // randomize
    CHECK(r.step(Y) == GlueAction::EditName);
    CHECK(r.step(START) == GlueAction::CreateAccept);
    CHECK(r.step(B) == GlueAction::CreateBack);
    r.step(0, -1, -1, R, 0.5f);
    CHECK(r.ui.modelYaw < 0.0f);
    r.step(0, 240, 10);                                                             // the Class tab
    r.shot("create_class");
    r.step(0, 80, 10);
    r.ui.startCreate(8, 1, r.m);
    r.step();
    r.shot("create_troll");
    // drag the description
    GlueInput in;
    in.touchDown = true; in.touching = true; in.tx = 160; in.ty = 200;
    r.ui.update(r.m, in);
    in.touchDown = false; in.ty = 120;
    r.ui.update(r.m, in);
    r.ui.buildBottom(r.bottom, r.m);
    r.m.appearanceKnown = false;
    r.step();
    r.shot("create_loading");
    r.m.appearanceKnown = true;
    r.m.wait = "Creating character...";
    r.m.waitFixed = true;
    r.step();
    r.shot("create_wait");
    CHECK(r.step(A) == GlueAction::None);                                           // cannot be cancelled
    r.m.wait.clear();
    r.m.waitFixed = false;
    r.m.message = "That name is unavailable";
    r.step();
    CHECK(r.step(A) == GlueAction::DismissMessage);
    r.m.message.clear();

    // ------------------------------------------------------------ button chords
    // Same-frame presses are arbitrated at the input entry: Back wins outright, and a
    // direction plus an action button (or a tap) moves only, activating nothing.
    {
        Rig lg;
        lg.settle();                                                // account field focused
        CHECK(lg.step(B | A) == GlueAction::None);                  // Back beats confirm: no edit
        CHECK(lg.step(B | START) == GlueAction::None);              // ... and beats Start: no quit
        CHECK(lg.step(B, 160, 140) == GlueAction::None);            // ... and beats a tap on Login
        CHECK(lg.step(DOWN | A) == GlueAction::None);               // moves only, activates neither field
        CHECK(lg.step(A) == GlueAction::EditPassword);              // the move landed on the password
        CHECK(lg.step(DOWN | START) == GlueAction::None);           // moves only, does not quit
        CHECK(lg.step(A) == GlueAction::Login);
        CHECK(lg.step(UP | DOWN | A) == GlueAction::None);          // opposite directions cancel
        CHECK(lg.step(A) == GlueAction::Login);                     // focus never moved
    }
    {
        Rig rl;
        rl.m.screen = GlueScreen::RealmList;
        rl.m.realms = &realms;
        rl.settle();
        CHECK(rl.step(DOWN | A) == GlueAction::None && rl.ui.realm == 1);   // moves only, no accept
        CHECK(rl.step(A) == GlueAction::RealmAccept);
        CHECK(rl.step(A | B) == GlueAction::RealmCancel);           // Back beats accept
        CHECK(rl.step(DOWN | B) == GlueAction::RealmCancel && rl.ui.realm == 1);   // Back only, no move
        CHECK(rl.step(UP | DOWN | A) == GlueAction::None && rl.ui.realm == 1);
    }
    {
        Rig cs;
        cs.m.screen = GlueScreen::CharSelect;
        cs.m.chars = &chars;
        cs.settle();
        CHECK(cs.step(DOWN | A) == GlueAction::None && cs.ui.character == 1);   // moves only, no enter
        CHECK(cs.step(A) == GlueAction::EnterWorld);
        CHECK(cs.step(A | B) == GlueAction::Back);                  // Back beats Enter ...
        CHECK(cs.step(START | B) == GlueAction::Back);              // ... Start ...
        CHECK(cs.step(X | B) == GlueAction::Back);                  // ... and Create
        CHECK(cs.step(DOWN | START) == GlueAction::None && cs.ui.character == 0);   // moves only (wraps)
        cs.step(Y);                                                 // delete: asks first
        CHECK(cs.step(A | B) == GlueAction::None);                  // confirm + Back cancels, never deletes
        CHECK(cs.step(A) == GlueAction::EnterWorld);                // the question is closed
        cs.step(Y);
        CHECK(cs.step(DOWN | A) == GlueAction::None && cs.ui.character == 0);   // no delete, no move
        CHECK(cs.step(B) == GlueAction::None);                      // still open: Back cancels it
        CHECK(cs.step(A) == GlueAction::EnterWorld);
        cs.step(Y);
        CHECK(cs.step(B, 88, 149) == GlueAction::None);             // Back beats a tap on Okay
        CHECK(cs.step(A) == GlueAction::EnterWorld);                // cancelled, not re-asked or deleted
        CHECK(cs.step(Y, 40, 225) == GlueAction::None);             // Y + tap Delete: Y arms, the tap is dropped
        CHECK(cs.step(A) == GlueAction::DeleteCharacter);           // the question was seen: A answers it
    }
    {
        Rig cc;
        cc.m.screen = GlueScreen::CharCreate;
        cc.settle();
        cc.ui.startCreate(1, 0, cc.m);
        cc.ui.create.name = "Newhero";
        cc.step();
        CHECK(cc.step(RIGHT | A) == GlueAction::None && cc.ui.create.race == 1);   // moves only
        CHECK(cc.step(A) == GlueAction::None && cc.ui.create.race == 2);           // focus had moved
        CHECK(cc.step(START | B) == GlueAction::CreateBack);        // Back beats accept
        CHECK(cc.step(A | B) == GlueAction::CreateBack);            // Back beats confirm
        CHECK(cc.step(DOWN | Y) == GlueAction::None);               // moves only, no name edit
        CHECK(cc.step(DOWN | START) == GlueAction::None);           // moves only, no accept
        CHECK(cc.step(X | Y) == GlueAction::None);                  // X randomizes only: no name edit with it
        CHECK(cc.step(Y) == GlueAction::EditName);                  // Y alone still edits
        CHECK(cc.step(X | START) == GlueAction::None);              // X randomizes only: never accept the unseen look
        CHECK(cc.step(START) == GlueAction::CreateAccept);          // Start alone still accepts
        CHECK(cc.step(X) == GlueAction::None);                      // X alone still randomizes
    }

    {   // A message / wait dialog is answered only once seen: A / B / a tap on its
        // arrival frame is dropped (it was meant for the screen underneath), the
        // same press next frame answers it.
        Rig dg;
        dg.settle();                                                // login screen
        dg.m.message = "That account is banned";
        CHECK(dg.step(A) == GlueAction::None);                      // arrival: A does not dismiss unseen
        CHECK(dg.step(A) == GlueAction::DismissMessage);            // seen: A dismisses
        dg.m.message = "That account is banned";                    // same words again at once: a new dialog
        CHECK(dg.step(B) == GlueAction::None);
        CHECK(dg.step(B) == GlueAction::DismissMessage);
        dg.m.message.clear(); dg.step();
        dg.m.message = "Server is down";
        CHECK(dg.step(0, 160, 140) == GlueAction::None);            // arrival tap: not Login underneath, not Okay
        CHECK(dg.step(0, 160, 130) == GlueAction::DismissMessage);  // seen: the Okay tap lands
        dg.m.message = "Server is down";
        dg.step();                                                  // seen
        dg.m.message = "Server is still down";                      // a new message replaces the old
        CHECK(dg.step(A) == GlueAction::None);
        CHECK(dg.step(A) == GlueAction::DismissMessage);
        dg.m.message.clear(); dg.step();
        dg.m.wait = "Connecting...";
        CHECK(dg.step(A) == GlueAction::None);                      // arrival: A does not cancel unseen
        dg.m.wait = "Authenticating...";                            // text changes, Cancel already seen
        CHECK(dg.step(A) == GlueAction::CancelWait);
        dg.m.wait = "Connecting...";                                // same words again at once: a new wait
        CHECK(dg.step(B) == GlueAction::None);
        CHECK(dg.step(B) == GlueAction::CancelWait);
        dg.m.wait.clear(); dg.step();
        dg.m.wait = "Connecting...";
        CHECK(dg.step(0, 160, 140) == GlueAction::None);            // arrival tap dropped
        CHECK(dg.step(0, 160, 130) == GlueAction::CancelWait);      // seen: the Cancel tap lands
        dg.m.wait.clear(); dg.step();
        dg.m.wait = "Entering world...";
        dg.m.waitFixed = true;
        CHECK(dg.step(A) == GlueAction::None);                      // fixed: cannot be cancelled
        dg.m.waitFixed = false;                                     // Cancel newly offered, unseen
        CHECK(dg.step(A) == GlueAction::None);
        CHECK(dg.step(A) == GlueAction::CancelWait);
        dg.m.wait = "Connecting...";
        dg.step();                                                  // seen
        dg.m.wait.clear();
        dg.m.message = "Connection lost";                           // a message replaces the wait
        CHECK(dg.step(A) == GlueAction::None);
        CHECK(dg.step(A) == GlueAction::DismissMessage);
    }

    // the start outfits and zones of glue.txt
    uint32_t disp[19];
    uint8_t inv[19];
    texts.addOutfit(1, 1, 0, {{7101, 5}, {7002, 8}, {1234, 18}, {55, 13}});
    CHECK(texts.outfit(1, 1, 0, disp, inv) && disp[4] == 7101 && disp[7] == 7002 && disp[15] == 55);
    CHECK(glue::slotForInventoryType(18) < 0 && glue::slotForInventoryType(20) == 4 && glue::slotForInventoryType(17) == 15);
    // a sheet of every screenshot (2 per row)
    const int cw = kHudW, ch = kHudH + kTouchH;
    Canvas sheet(cw * 2 + 6, (int)((g_shots.size() + 1) / 2) * (ch + 6), 0xFF202020u);
    for (size_t i = 0; i < g_shots.size(); ++i) sheet.blit(g_shots[i].second, (int)(i % 2) * (cw + 6), (int)(i / 2) * (ch + 6));
    sheet.png(r.dir + "/glue_sheet.png");
    std::printf("GLUE SCREENS: %s (%zu screenshots in %s)\n", g_bad ? "FAIL" : "PASS", g_shots.size(), r.dir.c_str());
    return g_bad != 0;
}
