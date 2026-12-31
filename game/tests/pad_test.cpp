// PC check of the controller schemes (stage 5.11): pad.cpp against the New 3DS layout described in
// pad.hpp, and the Old 3DS layout of stages 5.1-5.10 (7.23: the D-pad is the hotbar).
#include <math.h>
#include <cstdio>

#include "movement.hpp"
#include "companion_keys.hpp"
#include "nameplates.hpp"
#include "pad.hpp"
#include "minimap_zoom.hpp"
#include "stick_cal.hpp"

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace w3n;

static PadOut press(Pad& p, const PadConfig& c, u32 held, u32 down, float lx = 0, float ly = 0, float rx = 0, float ry = 0,
                    bool combat = false, float camYaw = 0, u32 up = 0) {
    PadInput in;   // (the checks name the 3DS's places; padPlaces turns them into the raw keys of a Cross-enter Vita)
    in.held = padPlaces(held | down);
    in.down = padPlaces(down);
    in.up = padPlaces(up);
    in.lx = lx; in.ly = ly; in.rx = rx; in.ry = ry;
    return p.update(in, c, combat, camYaw, 1.0f / 30);
}

int main() {
    PadConfig f;   // New 3DS defaults
    Pad p;
    // fixed face buttons in set 0
    CHECK(press(p, f, 0, KEY_B).jump, "B jumps");
    CHECK(press(p, f, 0, KEY_A).cancel, "A cancels");
    CHECK(press(p, f, 0, KEY_Y).interact, "Y interacts");
#if !defined(W3D_COMPAT)
    // Triangle tap: next enemy on release (the target menu is SELECT's tap, below)
    CHECK(!press(p, f, 0, KEY_X).cycle && press(p, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X).cycle, "X cycles on release");
    press(p, f, 0, KEY_SELECT);
    CHECK(press(p, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context, "SELECT context on release");
#endif
    {   // WoWVita: X held 2 s clears the target (and opens no menu)
        Pad px;
        press(px, f, 0, KEY_X);
        bool cleared = false, menu = false;
        for (int k = 0; k < 70; ++k) { PadOut o = press(px, f, KEY_X, 0); cleared = cleared || o.clearTarget; menu = menu || o.context; }
        PadOut rel = press(px, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(cleared && !menu && !rel.context, "X held 2 s: target cleared, no menu");
    }
    CHECK(press(p, f, 0, KEY_B).slot < 0, "B is not a slot in set 0");
    // D-pad set 0, triggers select sets 1..3
    CHECK(press(p, f, 0, KEY_DUP).slot == 0, "D-up slot 0");
    CHECK(press(p, f, 0, KEY_DLEFT).slot == 3, "D-left slot 3");
    CHECK(press(p, f, KEY_ZL, KEY_DRIGHT).slot == 8 + 1, "ZL+D-right");
    CHECK(press(p, f, KEY_ZR, KEY_X).slot == 16 + 4, "ZR+X");
    CHECK(press(p, f, KEY_ZR, KEY_B).slot == 16 + 6 && !press(p, f, KEY_ZR, KEY_B).jump, "ZR+B is a slot, not a jump");
    CHECK(press(p, f, KEY_ZL | KEY_ZR, KEY_Y).slot == 24 + 7, "ZL+ZR+Y");
    CHECK(press(p, f, KEY_ZL | KEY_ZR, 0).set == 3, "both triggers: set 3");
    int bindable = 0;
    for (int s = 0; s < kPadSlots; ++s) bindable += padSlotBindable(s);
    CHECK(bindable == 28, "28 bindable slots, got %d", bindable);
    // press-to-toggle modifiers
    PadConfig t = f;
    t.toggleModifiers = true;
    Pad pt;
    press(pt, t, 0, KEY_ZR);
    CHECK(press(pt, t, 0, KEY_A).slot == 16 + 5, "toggled ZR: A is slot 21");
    press(pt, t, 0, KEY_ZR);
    CHECK(press(pt, t, 0, KEY_A).cancel, "toggled off again");
#if defined(W3D_COMPAT)
    {   // Toggle governs the physical shoulders too: tap L1, the set stays; tap again, off.
        // (It used to follow the held shoulder whatever the setting said.)
        Pad ps;
        press(ps, t, 0, KEY_L);
        CHECK(press(ps, t, 0, KEY_DUP).slot == 8, "toggle: tap L1, set 1 stays after release");
        press(ps, t, 0, KEY_L);
        CHECK(press(ps, t, 0, KEY_DUP).slot == 0, "toggle: tap L1 again, set 0");
        // Circle + D-pad in set 0: one meaning, the cancel; no slot rides along
        PadOut both = press(ps, t, 0, KEY_A | KEY_DUP);
        CHECK(both.cancel && both.slot < 0, "Circle + D-pad: cancel only");
    }
#endif
    {   // holding Square alone toggles auto-run; holding a bound Square slot (shoulder held, or a
        // toggled-on section) must not - the shoulders arrive as ZL / ZR on the Vita
        Pad pa;
        PadOut o;
        for (int k = 0; k < 40; ++k) o = press(pa, f, KEY_ZL | KEY_Y, 0);
        CHECK(o.dir == 0, "ZL+Square held: no auto-run");
        Pad pb;
        press(pb, f, 0, KEY_Y);   // pressed alone, then held
        for (int k = 0; k < 40; ++k) o = press(pb, f, KEY_Y, 0);
        CHECK(o.dir == MoveFlag::Forward, "Square alone held: auto-run");
        Pad pc;
        press(pc, t, 0, KEY_ZL);   // toggle the L1 section on, then hold Square with nothing else down
        press(pc, t, 0, 0);
        for (int k = 0; k < 40; ++k) o = press(pc, t, KEY_Y, 0);
        CHECK(o.dir == 0, "toggled section + Square held: no auto-run");
    }
    // Targeting modes use L/R on 3DS. Vita deliberately reserves those shoulders for hotbar sets.
#if !defined(W3D_COMPAT)
    PadOut o = press(p, f, KEY_R, KEY_B);
    CHECK(o.mode == PadOut::Enemy && o.lastHostile && !o.jump, "R+B last hostile");
    CHECK(press(p, f, KEY_R, KEY_A).assist, "R+A assist");
    CHECK(press(p, f, KEY_R, KEY_Y).attack, "R+Y attack");
    CHECK(press(p, f, KEY_R, KEY_X).cycle && press(p, f, KEY_R, KEY_DDOWN).cycle, "R+X / R+D-pad next enemy");
    o = press(p, f, KEY_R, 0, 0, 0, 1.0f, 0.0f, false, 0.5f);
    CHECK(o.aiming && fabsf(remainderf(o.aimYaw - (0.5f - 1.5707963f), 6.2831853f)) < 1e-4f && o.camYaw == 0,
          "C-Stick right aims 90 deg right of the camera (%f)", o.aimYaw);
    o = press(p, f, 0, 0);
    CHECK(o.released == PadOut::Enemy, "releasing R takes the aimed unit");
    CHECK(press(p, f, 0, 0).released == PadOut::None, "release reported once");
    o = press(p, f, KEY_L, KEY_B);
    CHECK(o.mode == PadOut::Friend && o.selfTarget, "L+B yourself");
    o = press(p, f, KEY_L, KEY_DRIGHT);
    CHECK(o.partyPick == 1 && !o.cycle && o.slot < 0, "L+D-right party member 2 (stage 5.17)");
    CHECK(press(p, f, KEY_L, KEY_X).cycle, "L+X next friendly unit");
    press(p, f, 0, 0);
    o = press(p, f, KEY_L | KEY_R, KEY_DLEFT);
    CHECK(o.pageDelta == -1 && o.mode == PadOut::None && o.slot < 0, "L+R+D-left previous page");
    CHECK(press(p, f, KEY_L | KEY_R, KEY_A).centerCamera, "L+R+A centre camera");
    CHECK(press(p, f, KEY_L | KEY_R | KEY_DUP, 0).zoom < 0, "L+R+D-up zoom in");
    o = press(p, f, 0, 0);
    CHECK(o.released == PadOut::None, "L+R is not a targeting release");
#else
    PadOut o;
    CHECK(press(p, f, KEY_R, KEY_B).set == 2, "Vita R selects hotbar set 2");
    CHECK(press(p, f, KEY_L, KEY_B).set == 1, "Vita L selects hotbar set 1");
    CHECK(press(p, f, KEY_L | KEY_R, KEY_B).set == 3, "Vita L+R selects hotbar set 3");
#endif
    CHECK(press(p, f, 0, KEY_START).menu, "START menu");
    // UI stage 3: SELECT tapped = free camera (on release); SELECT + D-left/right = tabs, no camera, no hotbar slot
    CHECK(!press(p, f, 0, KEY_SELECT).freeCamera && !press(p, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).freeCamera,
          "SELECT tap: no free camera any more (stage 5.31)");
    press(p, f, 0, KEY_SELECT);
    o = press(p, f, KEY_SELECT, KEY_DRIGHT);
    CHECK(o.tabDelta == 1 && o.slot < 0, "SELECT + D-right: next tab");
    CHECK(press(p, f, KEY_SELECT, KEY_DLEFT).tabDelta == -1, "SELECT + D-left: previous tab");
    CHECK(!press(p, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).freeCamera, "...and no free camera after the combo");
    {
        PadConfig cl;
        cl.scheme = PadScheme::Old3DS;
        Pad pc;
        press(pc, cl, 0, KEY_SELECT);
        o = press(pc, cl, KEY_SELECT, KEY_DLEFT);
        CHECK(o.tabDelta == -1 && fabsf(o.camYaw) < 1e-6f, "old 3ds: SELECT + D-left is a tab, not a look");
    }
    {   // SELECT chords leak nothing: up/down, face buttons, D-pad-first, held-after-release
        Pad ps;
        press(ps, f, 0, KEY_SELECT);
        PadOut q = press(ps, f, KEY_SELECT, KEY_DUP);
        CHECK(q.tabDelta == 0 && q.slot < 0, "SELECT + D-up: no tab, no slot");
        CHECK(!press(ps, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context, "SELECT + D-up: no menu on release");
        press(ps, f, 0, KEY_SELECT);
        q = press(ps, f, KEY_SELECT, KEY_B);   // Cross (jump place) with SELECT held
        CHECK(!q.jump && q.slot < 0, "SELECT + Cross: no jump");
        q = press(ps, f, KEY_B, 0, 0, 0, 0, 0, false, 0, KEY_SELECT);   // SELECT let go, Cross still held
        CHECK(!q.jump && !q.ascend && !q.context, "Cross held past SELECT release: still dead, no menu");
        press(ps, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_B);
        CHECK(press(ps, f, 0, KEY_B).jump, "Cross fresh press after letting go: jumps again");
        q = press(ps, f, KEY_DRIGHT, KEY_DRIGHT);   // D-pad first, then SELECT joins it
        press(ps, f, KEY_DRIGHT | KEY_SELECT, KEY_SELECT);
        CHECK(!press(ps, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context, "D-pad first + SELECT: no menu on release");
        press(ps, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_DRIGHT);
        press(ps, f, 0, KEY_SELECT);
        q = press(ps, f, KEY_SELECT, KEY_START);
        CHECK(q.menu && q.tabDelta == 0, "START beats SELECT: the main menu only");
        CHECK(!press(ps, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context, "SELECT + START: no target menu either");
    }
    {   // a mode switch clears toggled sections; Square held with another button is not alone
        Pad pm;
#if defined(W3D_COMPAT)
        press(pm, t, 0, KEY_L);   // Toggle: set 1 on (the Vita's L1 is a set key)
#else
        press(pm, t, 0, KEY_ZL);   // Toggle: set 1 on (off the Vita, L is the friendly mode)
#endif
        CHECK(press(pm, t, 0, KEY_DUP).slot == 8, "toggle set on before the switch");
        press(pm, f, 0, 0);       // Hold mode for a frame
        CHECK(press(pm, t, 0, KEY_DUP).slot == 0, "mode switch: toggled set does not survive");
        Pad pq;
        PadOut q;
        for (int k = 0; k < 40; ++k) q = press(pq, f, KEY_Y | KEY_DUP, 0);
        CHECK(q.dir == 0, "Square + D-pad held: no auto-run");
        for (int k = 0; k < 40; ++k) q = press(pq, f, KEY_Y | KEY_B, 0);
        CHECK(q.dir == 0, "Square + Cross held: no auto-run");
    }
    {   // simultaneous buttons have one meaning: cancel > jump > interact, Triangle/Square chords leave nothing behind
        Pad pc;
        PadOut q = press(pc, f, 0, KEY_A | KEY_B | KEY_Y);
        CHECK(q.cancel && !q.jump && !q.interact, "Circle+Cross+Square: cancel only");
        q = press(pc, f, 0, KEY_B | KEY_Y);
        CHECK(q.jump && !q.interact, "Cross+Square: jump only");
        press(pc, f, 0, KEY_X | KEY_B);   // Triangle+Cross
        q = press(pc, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(!q.cycle, "Triangle pressed with Cross: no cycle on release");
        press(pc, f, 0, KEY_X);
        press(pc, f, KEY_X, KEY_B);       // Cross joins the Triangle hold
        q = press(pc, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(!q.cycle, "Cross joining a Triangle hold: no cycle on release");
        q = press(pc, f, 0, KEY_START | KEY_B);
        CHECK(q.menu && !q.jump, "START+Cross: menu only");
        q = press(pc, f, 0, KEY_START | KEY_DUP);
        CHECK(q.menu && q.slot < 0, "START+D-pad: menu only, no slot");
        // SELECT let go the frame another button lands: a chord, no context menu
        press(pc, f, 0, KEY_SELECT);
        q = press(pc, f, KEY_B, KEY_B, 0, 0, 0, 0, false, 0, KEY_SELECT);
        CHECK(!q.context, "SELECT released as Cross lands: no context menu");
        // Triangle held through a bind / the wardrobe: suppressHeld kills the armed
        // tap/hold too, so its release cycles nothing and its hold clears nothing
        Pad ptri;
        press(ptri, f, 0, KEY_X);
        ptri.suppressHeld(KEY_X);
        q = press(ptri, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(!q.cycle && !q.clearTarget, "Triangle suppressed held: no cycle on release");
        press(ptri, f, 0, KEY_X);
        ptri.suppressHeld(KEY_X);
        for (int k = 0; k < 30; ++k) q = press(ptri, f, KEY_X, 0);
        CHECK(!q.clearTarget, "Triangle suppressed held: no clear on hold");
        // Square chord restart: held with D-pad, then alone - the timer does not restart
        Pad psq;
        press(psq, f, 0, KEY_Y | KEY_DUP);
        for (int k = 0; k < 20; ++k) q = press(psq, f, KEY_Y | KEY_DUP, 0);
        for (int k = 0; k < 60; ++k) q = press(psq, f, KEY_Y, 0);
        CHECK(q.dir == 0, "Square chord then alone: no auto-run until re-pressed alone");
        press(psq, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        press(psq, f, 0, KEY_Y);
        for (int k = 0; k < 40; ++k) q = press(psq, f, KEY_Y, 0);
        CHECK(q.dir == MoveFlag::Forward, "Square alone a second: auto-run");
        psq.cancelAutoRun();
        q = press(psq, f, 0, 0);
        CHECK(q.dir == 0, "cancelAutoRun stops it (a window opened)");
        // D-pad + face: the face button only, whichever it is
        Pad pd;
        q = press(pd, f, 0, KEY_B | KEY_DUP);
        CHECK(q.jump && q.slot < 0, "Cross + D-pad: jump only");
        q = press(pd, f, 0, KEY_Y | KEY_DUP);
        CHECK(q.interact && q.slot < 0, "Square + D-pad: interact only");
        // Circle+Cross in the water: cancel wins, and Cross held out of the chord
        // does not start swimming up once Circle lets go
        Pad pw;
        q = press(pw, f, 0, KEY_A | KEY_B);
        CHECK(q.cancel && !q.jump && !q.ascend, "Circle+Cross: cancel only");
        q = press(pw, f, KEY_B, 0);
        CHECK(!q.ascend, "Cross held out of Circle+Cross: no swim-up residue");
        press(pw, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_B);
        press(pw, f, 0, KEY_B);
        q = press(pw, f, KEY_B, 0);
        CHECK(q.ascend, "Cross pressed on its own again: swim-up");
        // START+Cross held out: same, no swim-up after the menu chord
        Pad pm;
        press(pm, f, 0, KEY_START | KEY_B);
        q = press(pm, f, KEY_B, 0);
        CHECK(!q.ascend, "Cross held out of START+Cross: no swim-up residue");
        // START+shoulder toggles no section (the menu only), shoulder or ZL/ZR alike
        Pad pst;
        q = press(pst, t, 0, KEY_START | KEY_L);
        CHECK(q.menu && pst.toggledSet() == 0, "START+L1: menu only, no toggled section");
        q = press(pst, t, 0, KEY_START | KEY_ZR);
        CHECK(q.menu && pst.toggledSet() == 0, "START+ZR: menu only, no toggled section");
        press(pst, t, 0, KEY_ZL);
        CHECK(pst.toggledSet() == 1, "ZL on its own still toggles");
        // a modal notice zeroing the buttons: no Triangle cycle / SELECT menu on the fake release
        Pad pmod;
        press(pmod, f, 0, KEY_X);
        press(pmod, f, KEY_X, 0);
        pmod.cancelTransient();
        q = press(pmod, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(!q.cycle && !q.clearTarget, "modal zeroing: Triangle held into it cycles/clears nothing");
        press(pmod, f, 0, KEY_SELECT);
        pmod.cancelTransient();
        q = press(pmod, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT);
        CHECK(!q.context, "modal zeroing: SELECT held into it opens no menu");
        // a loading screen / portal / cinematic owns the buttons the same way
        // (main.cpp treats them as modal notices and calls cancelTransient):
        // Circle/Square/START held through one answer/open nothing on the way
        // out, and a fresh press after letting go works as usual
        Pad pscene;
        press(pscene, f, 0, KEY_A);   // Circle down as the loading screen lands
        pscene.cancelTransient();
        q = press(pscene, f, KEY_A, 0);
        CHECK(!q.cancel, "scene-owned: Circle held through loading cancels nothing");
        q = press(pscene, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_A);
        CHECK(!q.cancel, "scene-owned: Circle let go after loading cancels nothing");
        CHECK(press(pscene, f, 0, KEY_A).cancel, "scene-owned: Circle fresh after loading cancels again");
        press(pscene, f, 0, KEY_Y);   // Square down as the cinematic starts
        pscene.cancelTransient();
        for (int k = 0; k < 40; ++k) q = press(pscene, f, KEY_Y, 0);
        CHECK(!q.interact && q.dir == 0, "scene-owned: Square held through a cinematic interacts/auto-runs nowhere");
        q = press(pscene, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        CHECK(!q.interact, "scene-owned: Square let go after a cinematic interacts nowhere");
        CHECK(press(pscene, f, 0, KEY_Y).interact, "scene-owned: Square fresh after a cinematic interacts again");
        press(pscene, f, 0, KEY_START);
        pscene.cancelTransient();
        q = press(pscene, f, KEY_START, 0);
        CHECK(!q.menu, "scene-owned: START held through a portal opens no menu");
        q = press(pscene, f, KEY_START | KEY_B, KEY_B);
        CHECK(q.jump && !q.menu, "scene-owned: START held through a portal suppresses no fresh Cross");
        press(pscene, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_START | KEY_B);
        CHECK(press(pscene, f, 0, KEY_START).menu, "scene-owned: START fresh after a portal opens the menu again");
        // START held: later presses are START's too, and stay dead after it lets go
        Pad pstart;
        press(pstart, f, 0, KEY_START);
        q = press(pstart, f, KEY_START, KEY_B);
        CHECK(!q.jump && !q.ascend && q.slot < 0, "Cross pressed while START held: no jump");
        q = press(pstart, f, KEY_B, 0);
        CHECK(!q.ascend, "Cross held past START release: still dead");
        press(pstart, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_B);
        CHECK(press(pstart, f, 0, KEY_B).jump, "Cross fresh after letting go: jumps again");
        press(pstart, t, 0, KEY_START);
        q = press(pstart, t, KEY_START, KEY_L | KEY_DUP);
        CHECK(q.slot < 0 && pstart.toggledSet() == 0, "shoulder/D-pad while START held: no toggle, no slot");
        press(pstart, f, 0, 0);
        press(pstart, f, 0, KEY_START);
        q = press(pstart, f, KEY_START | KEY_SELECT, KEY_DRIGHT);
        CHECK(q.tabDelta == 0 && q.slot < 0, "SELECT+D-pad while START held: no tab turn");
        q = press(pstart, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT);
        CHECK(!q.context, "SELECT held with START: no menu on release");
        // modal held-state: everything held through a notice is dead until re-pressed,
        // and a fresh button beside a dead modifier acts on its own
        Pad pheld;
        pheld.cancelTransient();
        press(pheld, f, 0, 0);   // the notice's zeroed frame
        q = press(pheld, f, KEY_L | KEY_B, KEY_DUP);
        CHECK(q.set == 0 && q.slot == 0 && !q.ascend, "shoulder/Cross held through a notice: no set, no swim, fresh D-pad is its own");
        pheld.cancelTransient();
        press(pheld, f, 0, 0);
        q = press(pheld, f, KEY_SELECT, KEY_DRIGHT);
        CHECK(q.tabDelta == 0 && q.slot == 1, "SELECT held through a notice turns no tab");
        CHECK(!press(pheld, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context,
              "SELECT held through a notice: no menu on release");
        pheld.cancelTransient();
        press(pheld, f, 0, 0);
        q = press(pheld, f, KEY_START, KEY_B);
        CHECK(q.jump && !q.menu, "START held through a notice never opened the menu and suppresses nothing");
        // navigation/bind held-state, via suppressHeld
        Pad pnav;
        pnav.suppressHeld(padPlaces(KEY_B | KEY_L));
        q = press(pnav, f, KEY_B | KEY_L, KEY_DUP);
        CHECK(q.set == 0 && q.slot == 0 && !q.ascend, "Cross/shoulder held out of navigation: no set, no swim");
        press(pnav, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_B);
        q = press(pnav, f, 0, KEY_B);
        CHECK(q.jump && q.ascend, "Cross fresh after navigation: jump and swim-up again");
        // Cross as a set slot: no swim-up residue when the set lets go under it,
        // held shoulder or toggled set alike
        Pad pset;
        q = press(pset, f, KEY_ZL, KEY_B);
        CHECK(q.slot == 8 + 6 && !q.jump, "ZL+Cross is the set slot");
        q = press(pset, f, KEY_B, 0);
        CHECK(!q.ascend, "Cross held out of a held set: no swim-up residue");
        Pad ptog;
        press(ptog, t, 0, KEY_ZL);
        q = press(ptog, t, 0, KEY_B);
        CHECK(q.slot == 8 + 6, "toggled set + Cross is the set slot");
        press(ptog, t, KEY_B, KEY_ZL);   // toggle the set off under the held Cross
        q = press(ptog, t, KEY_B, 0);
        CHECK(!q.ascend, "Cross held out of a toggled set: no swim-up residue");
        // Cross as a rear-section slot, held or toggled: same
        for (int tog = 0; tog <= 1; ++tog) {
            PadConfig rc = tog ? t : f;
            rc.companionKeys = true;
            Pad prear;
            auto rearIn = [&](int rear, u32 held, u32 down) {
                PadInput in;
                in.rear = rear;
                in.held = padPlaces(held | down);
                in.down = padPlaces(down);
                return prear.update(in, rc, false, 0, 1.0f / 30);
            };
            q = rearIn(1, 0, KEY_B);
            CHECK(q.compSlot == 6 && !q.jump, "rear section + Cross is its slot (toggle %d)", tog);
            if (tog) rearIn(0, KEY_B, 0);   // toggled section stays on with Cross held
            q = rearIn(0, KEY_B, 0);
            if (tog) {   // tap the quadrant off under the held Cross, then let go
                rearIn(1, KEY_B, 0);
                q = rearIn(0, KEY_B, 0);
            }
            CHECK(!q.ascend, "Cross held out of a rear section: no swim-up residue (toggle %d)", tog);
        }
    }
    // movement: face movement out of combat
    o = press(p, f, 0, 0, 0.0f, 1.0f);
    CHECK(o.dir == MoveFlag::Forward && !o.walk && o.faceYaw && fabsf(o.yaw) < 1e-5f, "full up: run forward");
    o = press(p, f, 0, 0, 0.0f, 0.3f);
    CHECK(o.dir == MoveFlag::Forward && o.walk, "partly up: walk");
    o = press(p, f, 0, 0, 1.0f, 0.0f, 0, 0, false, 1.0f);
    CHECK(o.dir == MoveFlag::Forward && fabsf(remainderf(o.yaw - (1.0f - 1.5707963f), 6.2831853f)) < 1e-4f,
          "stick right out of combat: turn right of the camera and run (%f)", o.yaw);
    o = press(p, f, 0, 0, 0.0f, -1.0f, 0, 0, false, 0.0f);
    CHECK(o.dir == MoveFlag::Forward && fabsf(fabsf(o.yaw) - 3.14159265f) < 1e-4f, "stick down out of combat: turn round");
    // combat with face movement off: strafe / backpedal facing the camera
    PadConfig nf = f;
    nf.faceMovement = false;
    o = press(p, nf, 0, 0, 1.0f, 0.0f, 0, 0, true, 0.7f);
    CHECK(o.dir == MoveFlag::StrafeRight && o.faceYaw && fabsf(o.yaw - 0.7f) < 1e-5f, "combat: stick right strafes");
    o = press(p, nf, 0, 0, -0.7f, 0.7f, 0, 0, true);
    CHECK(o.dir == (MoveFlag::Forward | MoveFlag::StrafeLeft), "combat: diagonal");
    o = press(p, nf, 0, 0, 0.0f, -1.0f, 0, 0, true);
    CHECK(o.dir == MoveFlag::Backward, "combat: full back backpedals");
    o = press(p, nf, 0, 0, 0.0f, -0.4f, 0, 0, true);
    CHECK(o.dir == MoveFlag::Backward && o.walk, "combat: a slight pull backpedals slowly, not dead input (#339)");
    // combat with face movement on (default): the character turns to the stick and runs forward, as out of combat
    o = press(p, f, 0, 0, 1.0f, 0.0f, 0, 0, true, 0.7f);
    CHECK(o.dir == MoveFlag::Forward && o.faceYaw && fabsf(remainderf(o.yaw - (0.7f - 1.5707963f), 6.2831853f)) < 1e-4f,
          "combat: stick right turns the character (%f)", o.yaw);
    o = press(p, f, 0, 0, 0.05f, 0.05f, 0, 0, false);
    CHECK(o.dir == 0, "inside the dead zone");
    o = press(p, f, 0, 0, 0, 0, 0, 0, true, 2.0f);
    CHECK(o.faceYaw && o.yaw == 2.0f, "combat, standing: turn with the camera");
    CHECK(press(p, nf, 0, 0, 1.0f, 0.0f).dir == MoveFlag::StrafeRight, "face movement off: strafe out of combat too");
    o = press(p, nf, 0, 0, 0, 0, 0, 0, false, 2.0f);
    CHECK(o.faceYaw && o.yaw == 2.0f, "strafe, standing out of combat: right stick turns character with camera (#339)");
    o = press(p, f, 0, 0, 0, 0, 0, 0, false, 2.0f);
    CHECK(!o.faceYaw, "face movement, standing out of combat: camera still orbits freely");
    // camera
    o = press(p, f, 0, 0, 0, 0, 1.0f, 0.0f);
    CHECK(o.camYaw < 0 && !o.aiming, "C-Stick right turns the camera right");
    // Old 3DS scheme
    PadConfig c;
    c.scheme = PadScheme::Old3DS;
    CHECK(press(p, c, 0, KEY_B).jump && press(p, c, 0, KEY_L).nextTarget && press(p, c, 0, KEY_R).toggleAttack &&
          press(p, c, 0, KEY_A).interact, "old 3ds keys");
    {   // 7.25: X is the next set on a tap, the target's menu on a hold
        Pad px;
        press(px, c, 0, KEY_X);
        PadOut xo = press(px, c, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(xo.set == 1 && !xo.context, "old 3ds X tap: next set");
        Pad ph;
        press(ph, c, 0, KEY_X);
        bool menu = false;
        for (int k = 0; k < 14; ++k) { xo = press(ph, c, KEY_X, 0); menu = menu || xo.context; }
        CHECK(menu && xo.set == 0, "old 3ds X hold: target menu, no set change");
        xo = press(ph, c, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);
        CHECK(!xo.context && xo.set == 0, "...and the release does not change the set");
    }
    o = press(p, c, 0, 0, 0.0f, 1.0f);
    CHECK(o.dir == MoveFlag::Forward && !o.walk, "old 3ds forward runs");
    o = press(p, c, 0, 0, 1.0f, 0.0f);
    CHECK(o.dir == 0 && o.camYaw < 0, "old 3ds: stick right turns");
    Pad pd;
    CHECK(press(pd, c, 0, KEY_DDOWN).slot == 2, "old 3ds D-down is hotbar slot 2");
    // 7.23: the D-pad is always the hotbar; hold Y to look with the Circle Pad
    {
        PadConfig os;
        os.scheme = PadScheme::Old3DS;
        Pad ps;
        o = press(ps, os, 0, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        CHECK(!o.clearTarget, "old 3ds D-pad: a Y release without a press does not clear the target");
        CHECK(press(ps, os, 0, KEY_DUP).slot == 0 && press(ps, os, 0, KEY_DLEFT).slot == 3, "old 3ds D-pad: D-up / D-left");
        CHECK(press(ps, os, KEY_DUP, 0).zoom == 0, "old 3ds D-pad: the D-pad does not zoom by itself");
        press(ps, os, 0, KEY_X);
        press(ps, os, 0, 0, 0, 0, 0, 0, false, 0, KEY_X);   // a tap: the set changes on release
        CHECK(press(ps, os, 0, KEY_DDOWN).slot == 8 + 2, "old 3ds D-pad: X taps to the next set of slots");
        o = press(ps, os, KEY_Y, 0, 1.0f, 0.0f);
        CHECK(o.camYaw < 0 && o.dir == 0 && !o.clearTarget, "old 3ds D-pad: hold Y, stick looks around (no walking)");
        o = press(ps, os, 0, 0, 1.0f, 0.0f, 0, 0, false, 0, KEY_Y);
        CHECK(!o.clearTarget, "old 3ds D-pad: Y used for looking does not clear the target on release");
        o = press(ps, os, KEY_Y, KEY_DUP);
        CHECK(o.zoom < 0 && o.slot < 0, "old 3ds D-pad: hold Y + D-up zooms, it is not a slot");
        o = press(ps, os, KEY_Y, KEY_DLEFT);
        CHECK(o.camYaw > 0 && o.slot < 0 && o.dir == 0, "old 3ds D-pad: hold Y + D-left looks, it is not a slot");
        press(ps, os, 0, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        press(ps, os, 0, KEY_Y);
        o = press(ps, os, 0, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        CHECK(o.clearTarget, "old 3ds D-pad: a tap of Y clears the target");
        CHECK(press(ps, os, 0, KEY_L).nextTarget, "old 3ds D-pad: L is still next target");
        // 7.26: L + Y aims the target ring with the Circle Pad; releasing Y takes the aimed unit
        o = press(ps, os, KEY_L | KEY_Y, 0, 1.0f, 0.0f, 0, 0, false, 1.0f);
        CHECK(o.mode == PadOut::Enemy && o.aiming &&
              fabsf(remainderf(o.aimYaw - (1.0f - 1.5707963f), 6.2831853f)) < 1e-4f,
              "old 3ds L+Y aims the target ring with the Circle Pad (%f)", o.aimYaw);
        CHECK(!o.nextTarget && o.dir == 0 && o.turn == 0 && o.camYaw == 0 && o.camPitch == 0,
              "old 3ds L+Y: no next target, no walking, no camera turn");
        o = press(ps, os, KEY_L, 0, 0, 0, 0, 0, false, 0, KEY_Y);
        CHECK(o.mode == PadOut::None && o.released == PadOut::Enemy && !o.clearTarget && !o.nextTarget,
              "old 3ds L+Y release: take the aimed unit, no clear, no next target");
    }
    // #339: camera follow - eases behind the character, manual orbit overrides, snap for teleports
    {
        CameraFollow cf;
        float cam = 0;
        for (int i = 0; i < 90; ++i) cam = cf.update(cam, 1.0f, 1.0f / 30, false);
        CHECK(fabsf(remainderf(cam - 1.0f, 6.2831853f)) < 0.01f, "camera follow settles behind the character (%f)", cam);
        CameraFollow cf2;
        float step = cf2.update(0, 3.14159265f, 1.0f / 30, false);
        CHECK(step > 0 && step <= 6.0f / 30 + 1e-6f, "a 180-degree turn swings, never snaps (%f)", step);
        float wrap = cf2.update(3.0f, -3.0f, 1.0f / 30, false);
        CHECK(wrap > 3.0f, "follow takes the shortest way across the yaw wrap (%f)", wrap);
        CameraFollow cf3;
        CHECK(cf3.update(0.5f, 2.0f, 1.0f / 30, true) == 0.5f, "manual right-stick orbit overrides follow");
        CHECK(cf3.update(0.5f, 2.0f, 1.0f, false) == 0.5f, "override grace holds after release");
        float back = 0.5f;
        for (int i = 0; i < 180; ++i) back = cf3.update(back, 2.0f, 1.0f / 30, false);
        CHECK(fabsf(remainderf(back - 2.0f, 6.2831853f)) < 0.01f, "follow eases back behind after the grace (%f)", back);
        CHECK(cf3.update(0.5f, 2.0f, 1.0f / 30, false, true) == 2.0f, "teleport/zone snap puts the camera behind at once");
        PadConfig dflt;
        CHECK(!dflt.cameraFollow, "camera follow off by default");
    }
    {   // past the reader caps a known-key line never applied; a save keeps it as a
        // comment, so the next load cannot let it override the settings above it
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) {
            fputs("music 7\n", fp);
            for (int i = 0; i < 5000; ++i) fprintf(fp, "# filler %d\n", i);
            fputs("music 1\nskyhour 12.5\nskymodels 1\ndbgbldg 2\n# tail note\n", fp);
            fclose(fp);
        }
        PadConfig cap;
        cap.load("/tmp/w3d_pad_test2.txt");
        CHECK(cap.musicVol == 7, "cap-tail music line not read");
        CHECK(cap.text().find("# music 1") != std::string::npos, "cap-tail known line kept as a comment");
        CHECK(cap.text().find("# tail note") != std::string::npos, "cap-tail note kept whole");
        // a valid test key past the cap is hand-written only: not read this load,
        // but preserved verbatim (not commented dead), so the test survives a save
        CHECK(cap.skyHour == -1.0f && !cap.skyModels && cap.dbgBldg == 0, "cap-tail test keys not read");
        CHECK(cap.text().find("\nskyhour 12.5\n") != std::string::npos &&
              cap.text().find("\nskymodels 1\n") != std::string::npos &&
              cap.text().find("\ndbgbldg 2\n") != std::string::npos,
              "cap-tail test keys preserved verbatim, not commented");
        cap.save("/tmp/w3d_pad_test2.txt");
        PadConfig again;
        again.load("/tmp/w3d_pad_test2.txt");
        CHECK(again.musicVol == 7, "cap-tail line does not override after a save");
        // still past the cap in the saved file, so still unread - but still
        // verbatim, not commented dead: trimming the filler revives the test
        CHECK(again.text().find("\nskyhour 12.5\n") != std::string::npos &&
              again.text().find("# skyhour") == std::string::npos,
              "cap-tail test keys survive a save/reload verbatim");
    }
    // config round trip
    PadConfig w = f;
    w.scheme = PadScheme::Old3DS; w.runThreshold = 0.3f; w.faceMovement = false; w.toggleModifiers = true; w.invertY = true; w.cameraFollow = true;
    w.save("/tmp/w3d_pad_test.txt");
    PadConfig r;
    r.load("/tmp/w3d_pad_test.txt");
#if defined(W3D_COMPAT)
    CHECK(r.scheme == PadScheme::New3DS && r.l2r2 == 2 && r.layout == 3 && fabsf(r.runThreshold - 0.3f) < 1e-3f &&
          !r.faceMovement && r.toggleModifiers && r.invertY && r.cameraFollow, "Vita pad.txt round trip keeps supported controls");
#else
    CHECK(r.scheme == PadScheme::Old3DS && fabsf(r.runThreshold - 0.3f) < 1e-3f && !r.faceMovement && r.toggleModifiers &&
          r.invertY && r.cameraFollow, "pad.txt round trip");
#endif
    // 6.51: the doodad distance keys (defaults, round trip, out-of-range values clamped)
    {
        PadConfig d;
        CHECK(d.doodadRange == 45.0f && d.doodadWide == 1.0f, "doodad distance defaults");
        w.doodadRange = 30.0f; w.doodadWide = 0.7f;
        w.save("/tmp/w3d_pad_test.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test.txt");
        CHECK(fabsf(q.doodadRange - 30.0f) < 0.06f && fabsf(q.doodadWide - 0.7f) < 0.01f, "doodadrange / doodadwide round trip");
        CHECK(q.interiorFar, "interiors on by default (6.56d)");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("doodadrange 500\ndoodadwide 9\n", fp); fclose(fp); }
        PadConfig bad;
        bad.load("/tmp/w3d_pad_test2.txt");
        CHECK(bad.doodadRange == 120.0f && bad.doodadWide == 1.5f, "out-of-range doodad distance clamps to the end, not the default");
    }
    {   // 6.71: the frame pacer setting (default auto), round trip, bubbles round trip, an out-of-range value clamped
        PadConfig d;
        CHECK(d.pace == 2 && d.chatBubbles && d.autoDetail, "pace auto, bubbles and auto detail on by default");
        w.pace = 1; w.chatBubbles = false;
        w.save("/tmp/w3d_pad_test.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test.txt");
        CHECK(q.pace == 1 && !q.chatBubbles, "pace / bubbles round trip");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("pace 7\n", fp); fclose(fp); }
        PadConfig bad;
        bad.load("/tmp/w3d_pad_test2.txt");
        CHECK(bad.pace == 2, "out-of-range pace clamps to the last choice");
    }
    {   // #184: enlarged windows persist in pad.txt (default off, round trip, missing key stays off)
        PadConfig d;
        CHECK(!d.enlargedWindows, "enlarged windows off by default (#184)");
        w.enlargedWindows = true;
        w.save("/tmp/w3d_pad_test.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test.txt");
        CHECK(q.enlargedWindows, "bigwindows round trip (#184)");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("bigtext 1\n", fp); fclose(fp); }
        PadConfig old;
        old.load("/tmp/w3d_pad_test2.txt");
        CHECK(!old.enlargedWindows, "old pad.txt without bigwindows stays off (#184)");
    }
    {   // on-screen chat persists in pad.txt (default off, round trip, missing key stays off)
        PadConfig d;
        CHECK(!d.screenChat, "on-screen chat off by default");
        w.screenChat = true;
        w.save("/tmp/w3d_pad_test.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test.txt");
        CHECK(q.screenChat, "screenchat round trip");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("bigtext 1\n", fp); fclose(fp); }
        PadConfig old;
        old.load("/tmp/w3d_pad_test2.txt");
        CHECK(!old.screenChat, "old pad.txt without screenchat stays off");
    }
    {   // dark mode persists in pad.txt (default off = classic gold, round trip, missing key stays off)
        PadConfig d;
        CHECK(!d.darkMode, "dark mode off by default");
        w.darkMode = true;
        w.save("/tmp/w3d_pad_test.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test.txt");
        CHECK(q.darkMode, "darkmode round trip");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("bigtext 1\n", fp); fclose(fp); }
        PadConfig old;
        old.load("/tmp/w3d_pad_test2.txt");
        CHECK(!old.darkMode, "old pad.txt without darkmode stays off");
    }
    {   // a hand-edited pad.txt with non-numbers: language/effects fall back, never UB
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("language nan\neffects nan\ndist nan\n", fp); fclose(fp); }
        PadConfig bad;
        bad.lang = 3;
        bad.load("/tmp/w3d_pad_test2.txt");
        CHECK(bad.lang == 3 && bad.effects == PadConfig().effects, "nan language/effects keep current values, never UB");
        if (FILE* fp = fopen("/tmp/w3d_pad_test2.txt", "w")) { fputs("language 99\neffects 99\n", fp); fclose(fp); }
        PadConfig big;
        big.load("/tmp/w3d_pad_test2.txt");
        CHECK(big.lang == 5 && big.effects == 2, "oversized language/effects clamp");
    }
    // 6.57i: the C-Stick's learned rest position
    {
        StickCal c;
        int ox = 0, oy = 0;
        for (int i = 0; i < 90; ++i) c.apply(28 + (i % 3 == 0), -22, 1.0f / 60, ox, oy);   // rests 28 / -22 over, 1.5 s
        CHECK(ox >= -1 && ox <= 1 && oy == 0, "a resting stick off centre reads zero after 1 s (%d, %d)", ox, oy);
        c.apply(28 + 100, -22, 1.0f / 60, ox, oy);
        CHECK(ox >= 99 && ox <= 101, "a push is measured from the learned centre (%d)", ox);
        StickCal d;
        for (int i = 0; i < 300; ++i) d.apply(90, 0, 1.0f / 60, ox, oy);   // held far out for 5 s: never the centre
        CHECK(ox == 90, "a held push is not learned (%d)", ox);
        StickCal e;
        for (int i = 0; i < 300; ++i) e.apply(i % 2 ? 20 : -20, 0, 1.0f / 60, ox, oy);   // wobbling: not still
        CHECK(e.cx == 0, "a wobble is not learned");
        StickCal f;
        for (int i = 0; i < 40; ++i) f.apply(30, 0, 1.0f / 60, ox, oy);   // 0.67 s: not yet
        CHECK(ox == 30, "not before a second (%d)", ox);
    }
#if defined(W3D_COMPAT)
    {
        PadConfig c;
        CHECK(c.scheme == PadScheme::New3DS && c.l2r2 == 2 && c.layout == 3, "supported Vita defaults");
        const char* path = "/tmp/w3d_pad_legacy_test.txt";
        for (int source = 0; source <= 2; ++source) {
            for (int layout = 0; layout <= 3; ++layout) {
                FILE* fp = std::fopen(path, "w");
                CHECK(fp != nullptr, "open legacy fixture");
                if (!fp) continue;
                std::fprintf(fp, "scheme 1\nl2r2 %d\nlayout %d\ntoggle 1\nmusic 4\n", source, layout);
                std::fclose(fp);
                PadConfig q;
                CHECK(q.load(path), "load legacy configuration");
                CHECK(q.scheme == PadScheme::New3DS && q.l2r2 == 2 && q.layout == 3, "normalize legacy source %d layout %d", source, layout);
                CHECK(q.toggleModifiers && q.musicVol == 4, "preserve unrelated settings");
                q.save(path);
                PadConfig roundtrip;
                CHECK(roundtrip.load(path), "reload normalized configuration");
                CHECK(roundtrip.scheme == PadScheme::New3DS && roundtrip.l2r2 == 2 && roundtrip.layout == 3, "normalized round trip");
            }
        }
        std::remove(path);
    }
#else
    {   // WoWVita: the L2 / R2 source and the screen layout survive a save and load; out of range is ignored
        PadConfig c;
        CHECK(c.l2r2 == 0 && c.layout == -1, "defaults: touch buttons, the platform's layout");
        CHECK(c.text().find("layout") == std::string::npos, "an unset layout is not written");
        c.l2r2 = 2;
        c.layout = 3;
        c.save("/tmp/w3d_pad_test3.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_test3.txt");
        CHECK(q.l2r2 == 2 && q.layout == 3, "l2r2 %d layout %d", q.l2r2, q.layout);
        FILE* f = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("l2r2 7\nlayout 9\n", f);
        std::fclose(f);
        PadConfig b;
        b.load("/tmp/w3d_pad_test3.txt");
        CHECK(b.l2r2 == 0 && b.layout == -1, "out of range ignored, not clamped to another choice");
        FILE* g = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("l2r2 -1\nlayout -2\n", g);
        std::fclose(g);
        PadConfig neg;
        neg.load("/tmp/w3d_pad_test3.txt");
        CHECK(neg.l2r2 == 0 && neg.layout == -1, "negative l2r2/layout ignored");
        FILE* h = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("layout -1\nl2r2 1\n", h);
        std::fclose(h);
        PadConfig sentinel;
        sentinel.layout = 2;
        sentinel.load("/tmp/w3d_pad_test3.txt");
        CHECK(sentinel.layout == -1 && sentinel.l2r2 == 1, "layout -1 is the platform default, and reads back");
    }
#endif
    {   // a BOM and "key=value" hand edits read like the file the game writes
        FILE* fp = std::fopen("/tmp/w3d_pad_test3.txt", "wb");
        std::fputs("\xEF\xBB\xBF" "dist=3\ndoodads=0\nmusic 7\n", fp);
        std::fclose(fp);
        PadConfig bom;
        CHECK(bom.load("/tmp/w3d_pad_test3.txt"), "load BOM pad.txt");
        CHECK(bom.drawDist == 3 && !bom.doodads && bom.musicVol == 7,
              "BOM first key and key=value read (dist %d doodads %d music %d)", bom.drawDist, (int)bom.doodads, bom.musicVol);
    }
    {   // hand-edited shapes: UTF-16, switch words, quotes, shouty keys, comma
        // decimals, overflowing exponents, the -1 test sentinels, fractional choices
        auto writeUtf16 = [](const char* path, const char* txt, bool be) {
            FILE* fp = std::fopen(path, "wb");
            std::fputc(be ? 0xFE : 0xFF, fp); std::fputc(be ? 0xFF : 0xFE, fp);
            for (const char* q = txt; *q; ++q) {
                if (be) std::fputc(0, fp);
                std::fputc(*q, fp);
                if (!be) std::fputc(0, fp);
            }
            std::fclose(fp);
        };
        for (int be = 0; be <= 1; ++be) {
            writeUtf16("/tmp/w3d_pad_test3.txt", "dist 3\ndoodads off\nmusic 7\n", be);
            PadConfig u;
            CHECK(u.load("/tmp/w3d_pad_test3.txt") && u.drawDist == 3 && !u.doodads && u.musicVol == 7,
                  "UTF-16%s pad.txt reads whole", be ? "BE" : "LE");
        }
        for (int be = 0; be <= 1; ++be) {   // UTF-16 without a BOM: detected, and its notes survive a save as text
            FILE* fp = std::fopen("/tmp/w3d_pad_test3.txt", "wb");
            const char* txt = "# mine\ndist 3\ndoodads off\n";
            for (const char* q = txt; *q; ++q) {
                if (be) std::fputc(0, fp);
                std::fputc(*q, fp);
                if (!be) std::fputc(0, fp);
            }
            std::fclose(fp);
            PadConfig u;
            CHECK(u.load("/tmp/w3d_pad_test3.txt") && u.drawDist == 3 && !u.doodads,
                  "UTF-16%s without a BOM reads whole", be ? "BE" : "LE");
            CHECK(u.text().find("# mine") != std::string::npos, "a no-BOM UTF-16 note is preserved");
        }
        FILE* fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("\"FACE\" = \"off\"\nToggle YES\nminimap=false\nuiscale 1,2\nmusic 1e999\n"
                   "sfx -1e999\nweathertest -1\nskyhour -1\nlayout 1.5\nl2r2 1.5\ndead 0.123456\n", fp);
        std::fclose(fp);
        PadConfig h;
        CHECK(h.load("/tmp/w3d_pad_test3.txt"), "hand-edited pad.txt loads");
        CHECK(!h.faceMovement && h.toggleModifiers && !h.minimap, "switch words, quotes and case read");
        CHECK(h.uiScale > 1.19f && h.musicVol == 10 && h.sfxVol == 0,
              "comma decimal and overflowing exponents clamp (uiscale %f music %d sfx %d)", h.uiScale, h.musicVol, h.sfxVol);
        CHECK(h.weatherTest == -1.0f && h.skyHour == -1.0f, "-1 stays the test keys' off sentinel");
#if !defined(W3D_COMPAT)
        CHECK(h.layout == -1 && h.l2r2 == 0, "a fractional layout/l2r2 choice is ignored, not truncated");
#endif
        h.save("/tmp/w3d_pad_test3.txt");
        PadConfig h2;
        h2.load("/tmp/w3d_pad_test3.txt");
        CHECK(h2.stickDead == h.stickDead && h2.uiScale == h.uiScale,
              "hand-edited precision survives save/reload (%f)", h2.stickDead);
        // unknown keys and comments survive a save (once, not duplicated), a leading
        // comma decimal reads, fractional choices are ignored, switches agree
        fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("# my notes\n; also mine\nfuturekey 7\nmusic 3 # quiet please\n"
                   "uiscale ,9\ndist 1.5\nlanguage 2.5\ngrass 2.5\nface -1\nskymodels -1\n"
                   "scheme 0.5\nground 0.5\n", fp);
        std::fclose(fp);
        PadConfig k;
        CHECK(k.load("/tmp/w3d_pad_test3.txt"), "preserve pad.txt loads");
        CHECK(k.uiScale > 0.89f && k.uiScale < 0.91f, "leading comma decimal reads (,9 = %f)", k.uiScale);
        PadConfig defk;
        CHECK(k.drawDist == defk.drawDist && k.lang == defk.lang && k.grass == defk.grass,
              "fractional choices ignored, not rounded");
        CHECK(k.faceMovement && k.skyModels, "a switch is on for any nonzero, every switch alike");
        CHECK(k.scheme == defk.scheme && k.groundCast == defk.groundCast, "fractional scheme/ground ignored");
        k.save("/tmp/w3d_pad_test3.txt");
        PadConfig k2;
        k2.load("/tmp/w3d_pad_test3.txt");
        const std::string once = k2.text();
        k2.save("/tmp/w3d_pad_test3.txt");
        PadConfig k3;
        k3.load("/tmp/w3d_pad_test3.txt");
        CHECK(once.find("# my notes") != std::string::npos && once.find("futurekey 7") != std::string::npos &&
              once.find("# quiet please") != std::string::npos, "unknown key and comments written back");
        CHECK(k3.text() == once, "preserved lines do not duplicate on the next save");
        CHECK(k2.musicVol == 3, "the known key beside the comment still reads");
    }
    {   // trailing junk is not a value, underflow is still nonzero, an invalid
        // choice and the hand-written test keys survive a save whole
        FILE* fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("music 7banana\nsfx 1.2.3\nambience 1e\nface on banana\ntoggle 1 # fine\n"
                   "minimap 1e-999\ndarkmode -1e-999\ndayown 1e-999\ndist 1.5\nlanguage 9.5\n"
                   "dbgbldg 2\nweathertest 1.8\nskymodels 1\nskyhour 12.5 # noon\n", fp);
        std::fclose(fp);
        PadConfig v;
        CHECK(v.load("/tmp/w3d_pad_test3.txt"), "junk/underflow pad.txt loads");
        PadConfig defv;
        CHECK(v.musicVol == defv.musicVol && v.sfxVol == defv.sfxVol && v.ambVol == defv.ambVol,
              "trailing junk numbers keep the default, not the number before the junk");
        CHECK(v.faceMovement == defv.faceMovement && v.toggleModifiers,
              "\"on banana\" is no switch value; \"1 # fine\" still reads");
        CHECK(v.minimap && v.darkMode, "a switch written 1e-999 / -1e-999 is on, not underflowed off");
        CHECK(v.dayOwn > 0.24f && v.dayOwn < 0.26f, "dayown 1e-999 clamps to the shortest own day, not the realm's (%f)", v.dayOwn);
        CHECK(v.drawDist == defv.drawDist && v.lang == defv.lang, "fractional choices ignored");
        CHECK(v.dbgBldg == 2 && v.weatherTest > 1.79f && v.skyModels && v.skyHour > 12.49f,
              "test keys read as written");
        v.save("/tmp/w3d_pad_test3.txt");
        PadConfig v2;
        v2.load("/tmp/w3d_pad_test3.txt");
        const std::string once = v2.text();
        for (const char* line : {"music 7banana", "face on banana", "dist 1.5", "language 9.5",
                                 "dbgbldg 2", "weathertest 1.8", "skymodels 1", "skyhour 12.5 # noon"})
            CHECK(once.find(line) != std::string::npos, "line preserved whole through a save: %s", line);
        CHECK(v2.dbgBldg == 2 && v2.skyModels && v2.skyHour > 12.49f, "test keys still in force after a save/reload");
        v2.save("/tmp/w3d_pad_test3.txt");
        PadConfig v3;
        v3.load("/tmp/w3d_pad_test3.txt");
        CHECK(v3.text() == once, "junk/invalid/test lines do not duplicate on the next save");
        // UTF-16 without a BOM, non-ASCII first: a Russian note before the keys
        for (int be = 0; be <= 1; ++be) {
            fp = std::fopen("/tmp/w3d_pad_test3.txt", "wb");
            auto unit = [&](unsigned u) {
                if (be) { std::fputc((int)(u >> 8), fp); std::fputc((int)(u & 0xFF), fp); }
                else { std::fputc((int)(u & 0xFF), fp); std::fputc((int)(u >> 8), fp); }
            };
            for (unsigned u : {0x0416u, 0x0443u, 0x043Au, 0x0020u, 0x043Du, 0x043Eu, 0x0442u, 0x0430u, 0x000Au})
                unit(u);
            for (const char* q = "dist 3\ndoodads off\n"; *q; ++q) unit((unsigned char)*q);
            std::fclose(fp);
            PadConfig u;
            CHECK(u.load("/tmp/w3d_pad_test3.txt") && u.drawDist == 3 && !u.doodads,
                  "UTF-16%s without a BOM, non-ASCII first, reads whole", be ? "BE" : "LE");
            CHECK(u.text().find("\xD0\x96") != std::string::npos, "the non-ASCII note is preserved as UTF-8");
        }
    }
    {   // pass 8 values: tab-separated plain text is not UTF-16, the tail past the
        // reader caps is preserved, a folder is not an empty file, language seed flag
        FILE* fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("music\t7\nsfx\t3\nambience\t2\ndist\t3\nlanguage\t3\n", fp);
        std::fclose(fp);
        PadConfig tab;
        CHECK(tab.load("/tmp/w3d_pad_test3.txt") && tab.musicVol == 7 && tab.sfxVol == 3 && tab.drawDist == 3,
              "tab-separated pad.txt reads as plain text, not UTF-16");
        CHECK(tab.lang == 3 && tab.langFromFile, "a language line is the file's own (no seed over it)");
        fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("music 7\n", fp);
        std::fclose(fp);
        PadConfig nolang;
        CHECK(nolang.load("/tmp/w3d_pad_test3.txt") && !nolang.langFromFile,
              "no language line: main seeds it from the converted data");
        // past the 64 KiB / 4096-line parse caps: the tail rides through a save whole
        fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("music 7\n", fp);
        for (int i = 0; i < 5000; ++i) std::fprintf(fp, "# filler %d\n", i);
        std::fputs("# the tail note\nfuturekey 9\n", fp);
        std::fclose(fp);
        PadConfig big;
        CHECK(big.load("/tmp/w3d_pad_test3.txt") && big.musicVol == 7, "oversized pad.txt loads its head");
        CHECK(big.text().find("# the tail note") != std::string::npos &&
              big.text().find("futurekey 9") != std::string::npos,
              "the tail past the caps is preserved through a save");
        PadConfig dir;
        CHECK(!dir.load("/tmp"), "a folder where pad.txt belongs is not an empty settings file");
#if defined(W3D_COMPAT)
        fp = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("topmode 2\nfsr 4\nvsync 1\n", fp);
        std::fclose(fp);
        PadConfig vita;
        CHECK(vita.load("/tmp/w3d_pad_test3.txt") && vita.topMode == 0 && vita.fsr == 0 && !vita.vsync,
              "3DS-only topmode/fsr/vsync normalise away on the Vita");
#endif
    }
    {   // SELECT release ownership + rear section enabled while already touched
        Pad psel;
        press(psel, f, KEY_SELECT, 0);   // held from before (login/reset): no press seen
        CHECK(!press(psel, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context,
              "SELECT held through a reset fires no menu on release");
        press(psel, f, 0, KEY_SELECT);
        CHECK(press(psel, f, 0, 0, 0, 0, 0, 0, false, 0, KEY_SELECT).context,
              "a SELECT press the pad saw still fires on release");
        PadConfig rc = f;
        rc.l2r2 = 2;   // shoulders are L1/R1; the rear sections are their own toggles
        Pad prear2;
        auto rearIn2 = [&](const PadConfig& c, int rear) {
            PadInput in; in.rear = rear;
            return prear2.update(in, c, false, 0, 1.0f / 30);
        };
        rearIn2(rc, 1);                    // quadrant touched while the section is off
        rc.companionKeys = true;           // enabled under the finger
        CHECK(rearIn2(rc, 1).compSet == 0, "enabling a rear section while touched forms no section");
        rearIn2(rc, 0);
        CHECK(rearIn2(rc, 1).compSet == 1, "let go and touched again: the section forms");
    }
    {   // WoWVita: the rear touchpad's L2 / R2 companion sets - a hold that always wins over the hotbar sets
        auto rearPress = [](Pad& p, const PadConfig& c, int rear, u32 held, u32 down, u32 up = 0) {
            PadInput in;
            in.held = padPlaces(held | down);
            in.down = padPlaces(down);
            in.up = padPlaces(up);
            in.rear = rear;
            return p.update(in, c, false, 0, 1.0f / 30);
        };
        PadConfig off;
        Pad p0;
        PadOut o = rearPress(p0, off, 1, 0, KEY_DUP);
        CHECK(o.compSet == 0 && o.compSlot < 0 && o.slot == 0, "setting off: the rear touchpad does nothing");
        PadConfig on;
        on.companionKeys = true;
        Pad pc;
        o = rearPress(pc, on, 1, 0, KEY_DUP);
        CHECK(o.compSet == 1 && o.compSlot == 0 && o.slot < 0, "L2 + D-up: companion slot 0, no hotbar slot");
        o = rearPress(pc, on, 2, 0, KEY_B);
        CHECK(o.compSet == 2 && o.compSlot == 8 + 6 && !o.jump && o.slot < 0, "R2 + B: companion slot 14, no jump");
        o = rearPress(pc, on, 3, 0, KEY_A);
        CHECK(o.compSet == 3 && o.compSlot == 16 + 5 && !o.cancel, "L2+R2 + A: companion slot 21, no cancel");
        o = rearPress(pc, on, 2, 0, KEY_Y);
        CHECK(o.compSlot == 8 + 7 && !o.interact, "R2 + Y: companion slot, no interact");
#if defined(W3D_COMPAT)
        o = rearPress(pc, on, 1, KEY_L, KEY_DRIGHT);
        CHECK(o.compSet == 1 && o.compSlot == 1 && o.slot < 0, "L1 held too: the rear set takes priority");
#endif
        o = rearPress(pc, on, 1, KEY_ZL, KEY_X);
        CHECK(o.compSlot == 4 && o.slot < 0, "ZL held too: the rear set takes priority");
        o = rearPress(pc, on, 0, 0, KEY_DUP);
        CHECK(o.compSet == 0 && o.compSlot < 0 && o.slot == 0, "rear let go: a hold, not a toggle - the hotbar is back");
        o = rearPress(pc, on, 1, 0, 0);
        CHECK(o.compSet == 1 && o.compSlot < 0, "held without a button: the set shows, nothing pressed");
        {   // a Triangle that went down before the hold is no "next enemy" when it comes up during it
            Pad px;
            rearPress(px, on, 0, 0, KEY_X);
            o = rearPress(px, on, 1, 0, 0, KEY_X);
            CHECK(!o.cycle && !o.context, "Triangle released under the hold does nothing");
        }

        {   // SELECT + rear: a quadrant pressed under SELECT forms no section when
            // SELECT lets go, and the SELECT tap opens no menu either
            Pad ps;
            rearPress(ps, on, 0, 0, KEY_SELECT);
            rearPress(ps, on, 1, KEY_SELECT, 0);                    // rear lands mid-hold
            o = rearPress(ps, on, 1, 0, 0, KEY_SELECT);             // SELECT up, rear still held
            CHECK(!o.context && o.compSet == 0, "rear pressed under SELECT: no menu, no section on release");
            o = rearPress(ps, on, 1, 0, KEY_DUP);
            CHECK(o.compSet == 0 && o.slot == 0, "still-held rear quadrant stays dead until let go");
            rearPress(ps, on, 0, 0, 0);
            o = rearPress(ps, on, 1, 0, KEY_DUP);
            CHECK(o.compSet == 1 && o.compSlot == 0, "rear pressed again on its own: the section forms");
            // rear landing the frame SELECT lets go: same chord, same nothing
            Pad pt;
            rearPress(pt, on, 0, 0, KEY_SELECT);
            o = rearPress(pt, on, 1, 0, 0, KEY_SELECT);
            CHECK(!o.context && o.compSet == 0, "rear lands as SELECT lets go: no menu, no section");
            o = rearPress(pt, on, 1, 0, KEY_DUP);
            CHECK(o.compSet == 0 && o.slot == 0, "that quadrant stays dead until let go");
            // rear already held when SELECT went down resumes after the tap
            Pad pr;
            rearPress(pr, on, 1, 0, 0);
            rearPress(pr, on, 1, KEY_SELECT, KEY_SELECT);
            o = rearPress(pr, on, 1, 0, 0, KEY_SELECT);
            CHECK(!o.context && o.compSet == 1, "rear held before SELECT: section resumes, no menu");
            // toggle mode: a rear tap wholly inside a SELECT hold toggles nothing
            PadConfig tog = on;
            tog.toggleModifiers = true;
            Pad pg;
            rearPress(pg, tog, 0, 0, KEY_SELECT);
            rearPress(pg, tog, 1, KEY_SELECT, 0);
            rearPress(pg, tog, 0, KEY_SELECT, 0);
            o = rearPress(pg, tog, 0, 0, 0, KEY_SELECT);
            CHECK(!o.context && o.compSet == 0 && !pg.anyToggledSection(),
                  "rear tap inside SELECT: no menu, no toggled section");
            rearPress(pg, tog, 1, 0, 0);
            CHECK(pg.rearToggledSet() == 1 && pg.anyToggledSection(), "rear tap on its own toggles (and reports it)");
        }
        PadConfig old = on;
        old.scheme = PadScheme::Old3DS;
        Pad po;
        CHECK(rearPress(po, old, 1, 0, KEY_DUP).compSet == 0, "the Old 3DS scheme has no companion sets");
        // the setting survives a save and load
        on.save("/tmp/w3d_pad_compkeys.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_compkeys.txt");
        CHECK(q.companionKeys, "companionkeys saved and loaded");
        PadConfig r;
        r.load("/tmp/w3d_pad_compkeys.txt");
        CHECK(off.text().find("companionkeys 0") != std::string::npos, "off is written");
        std::remove("/tmp/w3d_pad_compkeys.txt");
    }
    {   // WoWVita: the companion keys themselves (companion_keys.cpp)
        CHECK(companionCommand(0, 0) == ".z start", "attack");
        CHECK(companionCommand(4, 2) == ".z come healer", "come, healers only");
        CHECK(companionCommand(0, 2) == ".z start", "attack takes no filter");
        CHECK(companionCommand(18, 0, true) == ".z focusmark", "offline focus command");
        CHECK(companionCommand(19, 0, true) == ".z ccmark", "offline CC command");
        CHECK(companionCommand(16, 0, false) == ".z clear focus", "online clear focus command");
        CHECK(companionCommand(17, 0, false) == ".z clear cc", "online clear CC command");
        CHECK(companionCommand(18, 0, false) == ".z focus", "online Microbot focus command");
        CHECK(companionCommand(19, 0, false) == ".z cc", "online Microbot CC command");
        CHECK(companionCommand(21, 0).empty() && companionCommand(-1, 0).empty(), "out of range");
        CHECK(std::string(padSetName(1)) == "L1" && std::string(padSetName(2)) == "R1" &&
              std::string(padSetName(3)) == "L1+R1" && std::string(padSetName(0)).empty(),
              "the shoulder sets are the gold L1/R1 tier");
        CHECK(std::string(companionSetName(1)) == "L2" && std::string(companionSetName(2)) == "R2" &&
              std::string(companionSetName(3)) == "L2+R2" && std::string(companionSetName(4)) == "L3" &&
              std::string(companionSetName(5)) == "R3" && std::string(companionSetName(6)) == "L3+R3", "set names");
        CHECK(companionQuadrant(true, true) == 1 && companionQuadrant(true, false) == 2 &&
              companionQuadrant(false, true) == 4 && companionQuadrant(false, false) == 8, "rear quadrants -> bits");
        CHECK(rearQuadrantBit(0.2f, 0.25f) == 1 && rearQuadrantBit(0.8f, 0.25f) == 2 &&
              rearQuadrantBit(0.2f, 0.75f) == 4 && rearQuadrantBit(0.8f, 0.75f) == 8,
              "panel touch: top quadrants L2/R2, bottom L3/R3");
        // #391: four equal quadrants, no gaps - corners, edges, the old grip strips and middle cross
        // all count; the centre lines belong to the right / bottom half, so every point is one quadrant
        CHECK(rearQuadrantBit(0.0f, 0.0f) == 1 && rearQuadrantBit(1.0f, 0.0f) == 2 &&
              rearQuadrantBit(0.0f, 1.0f) == 4 && rearQuadrantBit(1.0f, 1.0f) == 8,
              "panel touch: the four corners are the four quadrants");
        CHECK(rearQuadrantBit(0.2f, 0.05f) == 1 && rearQuadrantBit(0.8f, 0.95f) == 8 &&
              rearQuadrantBit(0.5f, 0.25f) == 2 && rearQuadrantBit(0.25f, 0.5f) == 4 &&
              rearQuadrantBit(0.5f, 0.5f) == 8 && rearQuadrantBit(0.49f, 0.49f) == 1,
              "panel touch: no dead bands, centre lines go right / bottom");
        {   // a sweep of the whole pad: never unmapped, and the four quadrants are equal quarters
            int seen[16] = {};
            for (int iy = 0; iy < 100; ++iy)
                for (int ix = 0; ix < 100; ++ix) seen[rearQuadrantBit((ix + 0.5f) / 100.0f, (iy + 0.5f) / 100.0f)]++;
            CHECK(seen[0] == 0 && seen[1] == 2500 && seen[2] == 2500 && seen[4] == 2500 && seen[8] == 2500,
                  "panel touch: whole pad covered, four equal quarters");
        }
        // orientation: y grows down from the panel's top edge (SceTouch top-left origin, as the front
        // panel): a sole top touch is L2/R2 (purple tier), a sole bottom touch L3/R3 (cyan tier)
        CHECK(rearSetSection(1) == 2 && rearSetSection(2) == 2 && rearSetSection(3) == 2, "L2/R2 sets: purple section");
        CHECK(rearSetSection(4) == 3 && rearSetSection(5) == 3 && rearSetSection(6) == 3, "L3/R3 sets: cyan section");
        CHECK(rearSetSection(0) == 0 && rearSetSection(7) == 0, "no section outside 1..6");
        CompanionKeys k;
        CHECK(k.empty(), "empty at first");
        CompanionKey a; a.cmd = 0;
        CompanionKey c; c.cmd = 5; c.filter = 1;
        CompanionKey bad; bad.cmd = 2; bad.filter = 3;   // pull takes no filter: dropped
        k.bind(0, a);
        k.bind(8 + 6, c);
        k.bind(23, bad);
        k.bind(48, a);   // out of range: ignored
        CHECK(companionKeyLabel(k.at(14)) == "Come+stay: Tank", "label with the filter: %s", companionKeyLabel(k.at(14)).c_str());
        CHECK(k.at(23).filter == 0, "filter dropped where it does not apply");
        CHECK(k.save("/tmp/w3d_compkeys_test.txt"), "save");
        CompanionKeys l;
        CHECK(l.load("/tmp/w3d_compkeys_test.txt"), "load");
        CHECK(l.at(0).cmd == 0 && l.at(14).cmd == 5 && l.at(14).filter == 1 && l.at(23).cmd == 2 && l.at(1).empty(), "round trip");
        CompanionKey clr;
        l.bind(0, clr);
        CHECK(l.at(0).empty(), "cleared");
        FILE* f = std::fopen("/tmp/w3d_compkeys_test.txt", "w");
        std::fputs("companionkeys 1\n0 99 0\n30 1 0\n2 3\njunk\n", f);
        std::fclose(f);
        CompanionKeys m;
        m.load("/tmp/w3d_compkeys_test.txt");
        CHECK(m.at(0).empty() && m.at(2).cmd == 3, "bad lines ignored, a two-number line read");
        CompanionKeys none;
        CHECK(!none.load("/tmp/w3d_no_such_compkeys.txt") && none.empty(), "no file: empty");
        std::remove("/tmp/w3d_compkeys_test.txt");
    }
    {   // WoWVita (#267): key sections - quadrants, most-recent priority, per-section toggles, hold vs toggle
        auto press = [](Pad& p, const PadConfig& c, int rear, u32 held, u32 down) {
            PadInput in;
            in.held = padPlaces(held | down);
            in.down = padPlaces(down);
            in.rear = rear;
            return p.update(in, c, false, 0, 1.0f / 30);
        };
        PadConfig both;
        both.companionKeys = true;
        both.l3r3Keys = true;
        Pad p;
        PadOut o = press(p, both, 0, 0, 0);
        CHECK(o.keySection == 0 && o.compSet == 0 && o.set == 0, "start at zero: no section active");
        o = press(p, both, 4, 0, KEY_DUP);   // bottom-left quadrant
        CHECK(o.keySection == 3 && o.compSet == 4 && o.compSlot == 24 && o.slot < 0, "L3 + D-up: slot 24");
        o = press(p, both, 12, 0, KEY_B);    // both bottom quadrants
        CHECK(o.compSet == 6 && o.compSlot == 40 + 6 && !o.jump, "L3+R3 + B: slot 46, no jump");
        o = press(p, both, 8, 0, KEY_Y);
        CHECK(o.compSet == 5 && o.compSlot == 32 + 7 && !o.interact, "R3 + Y: slot 39");
        // most recent press wins, no cross-section combos: L2 held, then L1 pressed -> L1/R1 section
        Pad p2;
        o = press(p2, both, 1, 0, 0);
        CHECK(o.keySection == 2 && o.compSet == 1, "L2 pressed: L2/R2 section");
        o = press(p2, both, 1, KEY_ZL, KEY_ZL | KEY_DUP);
        CHECK(o.keySection == 1 && o.compSet == 0 && o.slot == 8, "L1 pressed after: L1/R1 section wins, hotbar slot");
        o = press(p2, both, 1, 0, KEY_DUP);   // L1 released, L2 still held: back to the rear section
        CHECK(o.keySection == 2 && o.compSlot == 0, "L1 let go: still-held L2 takes over again");
        o = press(p2, both, 5, 0, KEY_DUP);   // L3 pressed while L2 held: L3/R3 section, not a combo
        CHECK(o.keySection == 3 && o.compSet == 4 && o.compSlot == 24, "L3 pressed after L2: L3/R3 section only");
        // each rear section has its own toggle
        PadConfig onlyL3;
        onlyL3.l3r3Keys = true;
        Pad p3;
        o = press(p3, onlyL3, 1, 0, KEY_DUP);
        CHECK(o.compSet == 0 && o.slot == 0, "L2/R2 section off: top quadrant does nothing");
        o = press(p3, onlyL3, 4, 0, KEY_DUP);
        CHECK(o.compSet == 4 && o.compSlot == 24, "L3/R3 section on: bottom quadrant works");
        PadConfig onlyL2;
        onlyL2.companionKeys = true;
        Pad p4;
        o = press(p4, onlyL2, 4, 0, KEY_DUP);
        CHECK(o.compSet == 0 && o.slot == 0, "L3/R3 section off: bottom quadrant does nothing");
        // toggleModifiers on: tapping a quadrant toggles its section; tapping a shoulder switches back
        PadConfig tog = both;
        tog.toggleModifiers = true;
        Pad p5;
        o = press(p5, tog, 4, 0, 0);          // tap L3
        CHECK(o.keySection == 3 && o.compSet == 4, "toggle: tap L3 activates L3/R3");
        o = press(p5, tog, 0, 0, KEY_DUP);    // rear let go: still active
        CHECK(o.compSet == 4 && o.compSlot == 24, "toggle: section stays after release");
        o = press(p5, tog, 8, 0, 0);          // tap R3: both bits
        CHECK(o.compSet == 6, "toggle: tap R3 adds its bit (L3+R3)");
        o = press(p5, tog, 0, 0, 0);
        o = press(p5, tog, 1, 0, 0);          // tap L2: switches section, L3/R3 cleared
        CHECK(o.keySection == 2 && o.compSet == 1, "toggle: tap L2 switches to L2/R2 only");
        o = press(p5, tog, 0, KEY_ZL, KEY_ZL);   // tap L1: back to shoulders
        CHECK(o.keySection == 1 && o.compSet == 0 && o.set == 1, "toggle: tap L1 switches to L1/R1");
        o = press(p5, tog, 0, 0, KEY_DUP);
        CHECK(o.slot == 8 && o.compSet == 0, "toggle: L1 set still on for the button");
        o = press(p5, tog, 4, 0, 0);          // tap L3 again: rear wins, shoulder toggle cleared
        o = press(p5, tog, 4, 0, 0);          // (still held: no new edge)
        o = press(p5, tog, 0, 0, 0);
        o = press(p5, tog, 4, 0, 0);          // tap L3 off
        CHECK(o.keySection == 0 && o.compSet == 0 && o.set == 0, "toggle: tap L3 off returns to zero");
        p5.reset();
        o = press(p5, tog, 0, 0, KEY_DUP);
        CHECK(o.keySection == 0 && o.slot == 0, "reset: back to zero");
        // the L3/R3 toggle survives a save and load; old files without it stay off
        both.save("/tmp/w3d_pad_sections.txt");
        PadConfig q;
        q.load("/tmp/w3d_pad_sections.txt");
        CHECK(q.companionKeys && q.l3r3Keys, "section toggles saved and loaded");
        FILE* f = std::fopen("/tmp/w3d_pad_sections.txt", "w");
        std::fputs("companionkeys 1\n", f);
        std::fclose(f);
        PadConfig oldFile;
        oldFile.load("/tmp/w3d_pad_sections.txt");
        CHECK(oldFile.companionKeys && !oldFile.l3r3Keys, "old settings file: L3/R3 stays off");
        std::remove("/tmp/w3d_pad_sections.txt");
        // device report: grip fingers on the bottom quadrants must not make L3/R3 the only section
        Pad p6;
        o = press(p6, both, 5, 0, KEY_DUP);   // top-left + bottom-left contact in the same frame
        CHECK(o.keySection == 2 && o.compSet == 1, "simultaneous top+bottom: L2/R2 section, not grip L3");
        Pad p7;
        o = press(p7, both, 4, 0, 0);         // grip on L3 first
        CHECK(o.keySection == 3, "grip L3 held: L3/R3 section");
        o = press(p7, both, 5, 0, KEY_DUP);   // deliberate top touch while grip stays
        CHECK(o.keySection == 2 && o.compSet == 1, "top touch over grip: L2/R2 takes over");
        o = press(p7, both, 1, 0, 0);         // grip contact flickers off...
        o = press(p7, both, 5, 0, KEY_DUP);   // ...and back within the debounce: no steal-back
        CHECK(o.keySection == 2 && o.compSet == 1, "grip flicker does not steal the section back");
        o = press(p7, both, 1, 0, 0);
        for (int i = 0; i < 12; ++i) o = press(p7, both, 1, 0, 0);   // grip truly off >250ms
        o = press(p7, both, 5, 0, KEY_DUP);   // deliberate bottom press now switches
        CHECK(o.keySection == 3 && o.compSet == 4, "deliberate L3 press after release switches section");
        // rear pad as the hotbar L2/R2 source: sections stay off, quadrants still reported for names
        PadConfig src = both;
        src.l2r2 = 1;
        Pad p8;
        o = press(p8, src, 1, 0, KEY_DUP);
        CHECK(o.compSet == 0 && o.keySection == 0, "rear=hotbar source: no key section");
    }
    {   // WoWVita: NPC/mob name toggle matrix (showNames x revealed); no rear-pad name option
        for (int m = 0; m < 4; ++m) {
            const bool show = m & 1, rev = m & 2;
            CHECK(npcNameVisible(show, rev) == (show || rev), "name matrix %d", m);
        }
        // settings: defaults preserve the old system; the removed 'l2r2names' key is ignored, not fatal
        PadConfig d;
        CHECK(d.npcNames, "defaults: names shown");
        FILE* f = std::fopen("/tmp/w3d_names_test.txt", "w");
        std::fputs("music 4\nl2r2names 0\nnpcnames 0\n", f);
        std::fclose(f);
        PadConfig old;
        CHECK(old.load("/tmp/w3d_names_test.txt") && !old.npcNames, "old pad.txt: npcNames kept, l2r2names ignored");
        d.npcNames = false;
        CHECK(d.save("/tmp/w3d_names_test.txt"), "save names settings");
        PadConfig q;
        CHECK(q.load("/tmp/w3d_names_test.txt") && !q.npcNames, "names setting round trip");
        CHECK(q.text().find("l2r2names") == std::string::npos, "removed option is not written back");
        std::remove("/tmp/w3d_names_test.txt");
    }

    {   // WoWVita: hold the minimap a second for the zoom slider, hold again to close (minimap_zoom.hpp)
        using namespace minimapzoom;
        CHECK(clampZoom(0.1f) == kZoomMin && clampZoom(9.0f) == kZoomMax && clampZoom(1.5f) == 1.5f, "zoom clamps");
        CHECK(yards(1.0f) == 110.0f && yards(2.0f) == 55.0f && yards(0.5f) == 220.0f, "yards scale with zoom");
        const Geo g = geo(400, 240);
        CHECK(g.x + g.w / 2 == 200 && g.y + g.h / 2 == 120, "slider centred");
        CHECK(zoomAtX(g, g.trackX - 50) == kZoomMin && zoomAtX(g, g.trackX + g.trackW + 50) == kZoomMax, "track ends clamp");
        CHECK(std::fabs(zoomAtX(g, xForZoom(g, 1.0f)) - 1.0f) < 0.02f, "x/zoom round trip at 1");
        CHECK(std::fabs(zoomAtX(g, xForZoom(g, 2.5f)) - 2.5f) < 0.05f, "x/zoom round trip at 2.5");

        Slider sl;
        float zoom = 1.0f;
        // short tap on the minimap: nothing of ours, tap not suppressed (it opens the Map tab)
        Out o = sl.update(0, true, 362, 38, true, 400, 240, zoom);
        o = sl.update(200, false, 362, 38, true, 400, 240, zoom);
        CHECK(!sl.open() && !o.suppressTap && !o.toggled, "short tap: no slider, tap passes");
        // hold 1 s: opens at the second, not before; release tap suppressed (no Map tab)
        sl.update(1000, true, 362, 38, true, 400, 240, zoom);
        o = sl.update(1999, true, 362, 38, true, 400, 240, zoom);
        CHECK(!sl.open() && !o.toggled, "999 ms: still closed");
        o = sl.update(2000, true, 362, 38, true, 400, 240, zoom);
        CHECK(sl.open() && o.toggled, "1000 ms: slider opens");
        o = sl.update(3500, true, 362, 38, true, 400, 240, zoom);
        CHECK(sl.open() && !o.toggled, "same press does not re-toggle");
        o = sl.update(3600, false, 362, 38, true, 400, 240, zoom);
        CHECK(sl.open() && o.suppressTap, "release after long press: tap suppressed, slider stays");
        // drag on the slider: live zoom, tap suppressed, persist on release
        sl.update(4000, true, g.trackX + g.trackW, g.trackY, false, 400, 240, zoom);
        CHECK(zoom == kZoomMax, "drag to the right end: max zoom, got %.2f", zoom);
        o = sl.update(4100, true, g.trackX, g.trackY, false, 400, 240, zoom);
        CHECK(zoom == kZoomMin && o.zoomChanged, "drag to the left end: min zoom");
        o = sl.update(4200, false, g.trackX, g.trackY, false, 400, 240, zoom);
        CHECK(o.suppressTap && o.released && sl.open(), "drag release: suppressed, persist, still open");
        // a tap elsewhere while open reaches nothing
        sl.update(5000, true, 100, 200, false, 400, 240, zoom);
        o = sl.update(5100, false, 100, 200, false, 400, 240, zoom);
        CHECK(o.suppressTap && sl.open(), "tap while open: suppressed, slider stays");
        // hold the minimap again: closes
        sl.update(6000, true, 362, 38, true, 400, 240, zoom);
        o = sl.update(7000, true, 362, 38, true, 400, 240, zoom);
        CHECK(!sl.open() && o.toggled, "second hold closes");
        o = sl.update(7100, false, 362, 38, true, 400, 240, zoom);
        CHECK(o.suppressTap, "closing release: tap suppressed");
        // sliding off the minimap before the second cancels the hold
        sl.update(8000, true, 362, 38, true, 400, 240, zoom);
        sl.update(8500, true, 200, 120, false, 400, 240, zoom);
        o = sl.update(9500, true, 362, 38, true, 400, 240, zoom);
        CHECK(!sl.open() && !o.toggled, "slid off and back: no long press");
        sl.update(9600, false, 362, 38, true, 400, 240, zoom);
        // press starting off the minimap never opens it, however long
        sl.update(10000, true, 200, 120, false, 400, 240, zoom);
        o = sl.update(12000, true, 362, 38, true, 400, 240, zoom);
        CHECK(!sl.open() && !o.toggled, "press from elsewhere: no slider");
        sl.update(12100, false, 362, 38, true, 400, 240, zoom);
        // zoom persists in pad.txt; an old file without the key keeps 1
        PadConfig pc;
        CHECK(pc.minimapZoom == 1.0f, "default zoom 1");
        pc.minimapZoom = 1.75f;
        CHECK(pc.text().find("minizoom 1.75") != std::string::npos, "minizoom written");
        FILE* mf = std::fopen("/tmp/w3d_minizoom_test.txt", "w");
        std::fputs("minimap 1\nminizoom 2.50\n", mf);
        std::fclose(mf);
        PadConfig loaded;
        CHECK(loaded.load("/tmp/w3d_minizoom_test.txt") && loaded.minimapZoom == 2.5f, "minizoom loads");
        mf = std::fopen("/tmp/w3d_minizoom_test.txt", "w");
        std::fputs("minimap 1\nminizoom 99\n", mf);
        std::fclose(mf);
        PadConfig bad;
        bad.load("/tmp/w3d_minizoom_test.txt");
        CHECK(bad.minimapZoom == 3.0f, "out-of-range minizoom clamps to the end");
        std::remove("/tmp/w3d_minizoom_test.txt");
    }
    {   // #175: the spellbook's "All ranks" choice persists in pad.txt; an old file without the key
        // keeps the original game's behaviour (every rank shown)
        PadConfig pc;
        CHECK(pc.spellAllRanks, "all ranks shown by default");
        pc.spellAllRanks = false;
        CHECK(pc.text().find("spellranks 0") != std::string::npos, "spellranks written");
        FILE* mf = std::fopen("/tmp/w3d_spellranks_test.txt", "w");
        std::fputs("minimap 1\nspellranks 0\n", mf);
        std::fclose(mf);
        PadConfig loaded;
        CHECK(loaded.load("/tmp/w3d_spellranks_test.txt") && !loaded.spellAllRanks, "spellranks 0 loads");
        mf = std::fopen("/tmp/w3d_spellranks_test.txt", "w");
        std::fputs("minimap 1\n", mf);
        std::fclose(mf);
        PadConfig old;
        old.load("/tmp/w3d_spellranks_test.txt");
        CHECK(old.spellAllRanks, "old pad.txt without spellranks keeps all ranks");
        std::remove("/tmp/w3d_spellranks_test.txt");
    }
    {   // the interface language persists in pad.txt, Portuguese (5) included; out-of-range clamps
        PadConfig pc;
        pc.lang = 5;
        CHECK(pc.text().find("language 5") != std::string::npos, "language 5 written");
        FILE* mf = std::fopen("/tmp/w3d_language_test.txt", "w");
        std::fputs("language 5\n", mf);
        std::fclose(mf);
        PadConfig loaded;
        CHECK(loaded.load("/tmp/w3d_language_test.txt") && loaded.lang == 5, "language 5 loads");
        mf = std::fopen("/tmp/w3d_language_test.txt", "w");
        std::fputs("language 99\n", mf);
        std::fclose(mf);
        PadConfig bad;
        bad.load("/tmp/w3d_language_test.txt");
        CHECK(bad.lang == 5, "out-of-range language clamps to the last");
        std::remove("/tmp/w3d_language_test.txt");
    }
    {   // a torn or hand-edited line must not drop the settings below it, and nan/inf are not values
        FILE* mf = std::fopen("pad_audit_test.txt", "w");
        std::fputs("language 3\nthis line is torn\nminizoom banana\neffects nan\nbigwindows 1\nspellranks 0\n", mf);
        std::fclose(mf);
        PadConfig loaded;
        CHECK(loaded.load("pad_audit_test.txt"), "pad.txt with a torn line loads");
        CHECK(loaded.lang == 3, "setting above the torn line kept");
        CHECK(loaded.enlargedWindows && !loaded.spellAllRanks, "settings below the torn line kept");
        CHECK(loaded.minimapZoom == 1.0f, "a non-number value keeps the default");
        PadConfig def;
        CHECK(loaded.effects == def.effects, "nan is not a value");
        std::remove("pad_audit_test.txt");
        // power died mid-write: only the stepped-aside copy is there, and it is the settings
        mf = std::fopen("pad_audit_test.txt.old", "w");
        std::fputs("language 4\nbigwindows 1\n", mf);
        std::fclose(mf);
        PadConfig rec;
        CHECK(rec.load("pad_audit_test.txt") && rec.lang == 4 && rec.enlargedWindows,
              "an interrupted atomic write recovers the previous pad.txt");
        std::remove("pad_audit_test.txt");
        std::remove("pad_audit_test.txt.old");
    }
    {   // a switch word on a number/choice is unreadable (kept, not read as 1); a line
        // past 255 chars is preserved whole; a tiny float writes plain, not scientific
        FILE* mf = std::fopen("/tmp/w3d_pad_test3.txt", "w");
        std::fputs("language on\ndist yes\nuiscale on\nface off\n# ", mf);
        for (int i = 0; i < 300; ++i) std::fputc('x', mf);
        std::fputs("\nmusic 4\n", mf);
        std::fclose(mf);
        PadConfig w;
        PadConfig defw;
        CHECK(w.load("/tmp/w3d_pad_test3.txt") && w.lang == defw.lang && w.drawDist == defw.drawDist &&
              w.uiScale == defw.uiScale && !w.faceMovement && w.musicVol == 4,
              "switch words only on switches; the setting below a long line still reads");
        const std::string txt = w.text();
        CHECK(txt.find("language on") != std::string::npos && txt.find(std::string(300, 'x')) != std::string::npos,
              "unreadable and >255-char lines are written back whole");
        PadConfig tiny;
        tiny.lodPixels = 0.00001f;
        CHECK(tiny.text().find("lodpx 0.00001") != std::string::npos, "fmtFloat writes plain decimal, not 1e-05");
    }
    std::printf("PAD: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
