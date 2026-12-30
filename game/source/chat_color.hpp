// The colour of a chat line by its type: the Chat tab and the on-screen chat share it.
#pragma once
#include "game.hpp"
#include "ui_style.hpp"

namespace ui {
inline uint32_t chatColor(uint8_t type) {
    using namespace w3n;
    switch (type) {
        case Chat::Yell: case Chat::MonsterYell: case Chat::RaidWarning: return hudRgba(255, 64, 64);
        case Chat::Whisper: case Chat::WhisperInform: case Chat::MonsterWhisper: return hudRgba(255, 128, 255);
        case Chat::Party: return hudRgba(170, 170, 255);
        case Chat::Raid: case Chat::RaidLeader: return hudRgba(255, 127, 0);
        case Chat::Guild: return hudRgba(64, 255, 64);
        case Chat::Officer: return hudRgba(64, 192, 64);
        case Chat::System: return kYellow;
        case Chat::Channel: return hudRgba(255, 192, 192);
        case Chat::ChannelNotice: return hudRgba(255, 170, 170);
        case Chat::Afk: case Chat::Dnd: case Chat::Ignored: return hudRgba(255, 128, 255);
        case Chat::Emote: case Chat::TextEmote: case Chat::MonsterEmote: return hudRgba(255, 128, 64);
        case Chat::Local: return kCyan;
        case Chat::Loot: return hudRgba(0, 170, 0);
        default: return kText;
    }
}
}  // namespace ui
