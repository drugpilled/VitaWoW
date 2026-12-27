#include "buttons.hpp"

#include <cstring>

// platform_vita.cpp / platform_pc.cpp: the system's enter button is Circle (Japanese consoles): Circle is A then
extern "C" int compatEnterIsCircle(void);

const char* btnName(Btn b) {
    const bool circle = compatEnterIsCircle() != 0;
    switch (b) {
        case Btn::A: return circle ? "○" : "✕";
        case Btn::B: return circle ? "✕" : "○";
        case Btn::X: return "△";
        case Btn::Y: return "□";
        case Btn::L: return "L";
        case Btn::R: return "R";
        // WoWVita (#267): ZL / ZR are the shoulder hotbar sets, the gold L1 / R1 tier (the rear
        // touchpad's top quadrants are L2 / R2, its bottom ones L3 / R3 - companion_keys.hpp)
        case Btn::ZL: return "L1";
        case Btn::ZR: return "R1";
        case Btn::Start: return "START";
        case Btn::Select: return "SELECT";
        case Btn::CPad: return "Left stick";
        case Btn::CStick: return "Right stick";
        case Btn::DPad: return "D-pad";
    }
    return "?";
}

const char* btnAscii(Btn b) {
    const bool circle = compatEnterIsCircle() != 0;
    switch (b) {
        case Btn::A: return circle ? "Circle" : "Cross";
        case Btn::B: return circle ? "Cross" : "Circle";
        case Btn::X: return "Triangle";
        case Btn::Y: return "Square";
        default: return btnName(b);
    }
}

// WoWVita: a hint for the pad's actions: {A} / {B} are the 3DS's places (right / bottom), shown by the Vita's button there
std::string padText(const char* text) {
    if (compatEnterIsCircle()) return btnText(text);
    std::string t = text ? text : "";
    for (size_t p = 0; (p = t.find('{', p)) != std::string::npos; ++p) {
        if (!t.compare(p, 3, "{A}")) t[p + 1] = 'B';
        else if (!t.compare(p, 3, "{B}")) t[p + 1] = 'A';
    }
    return btnText(t.c_str());
}

std::string btnText(const char* text) {
    static const struct { const char* key; Btn b; } kKeys[] = {
        {"{A}", Btn::A}, {"{B}", Btn::B}, {"{X}", Btn::X}, {"{Y}", Btn::Y}, {"{L}", Btn::L}, {"{R}", Btn::R},
        {"{ZL}", Btn::ZL}, {"{ZR}", Btn::ZR}, {"{START}", Btn::Start}, {"{SELECT}", Btn::Select},
        {"{CPAD}", Btn::CPad}, {"{CSTICK}", Btn::CStick}, {"{DPAD}", Btn::DPad},
    };
    std::string out;
    for (const char* p = text ? text : ""; *p;) {
        bool hit = false;
        if (*p == '{')
            for (const auto& k : kKeys) {
                const size_t n = strlen(k.key);
                if (!strncmp(p, k.key, n)) {
                    out += btnName(k.b);
                    p += n;
                    hit = true;
                    break;
                }
            }
        if (!hit) out += *p++;
    }
    return out;
}

const char* btnSlotGlyph(int b) {
    static const char* kArrow[4] = {"↑", "→", "↓", "←"};
    // top, right, bottom, left: the sign of the button in that place (WoWVita: with Cross as enter, A - Cross - is the bottom one)
    static const Btn k3ds[4] = {Btn::X, Btn::A, Btn::B, Btn::Y}, kCross[4] = {Btn::X, Btn::B, Btn::A, Btn::Y};
    if (b >= 0 && b < 4) return kArrow[b];
    if (b >= 4 && b < 8) return btnName((compatEnterIsCircle() ? k3ds : kCross)[b - 4]);
    return "?";
}
