// protocol_systems.hpp — which of the four version-shaped systems an opcode belongs to.
//
// Looting, trading, NPC gossip and questing changed between 1.12.1 (build 5875) and 3.3.5a
// (build 12340) — the Wrath side had to change all four to make them work. Each system therefore
// has a protocol variant in the game-version profile (gamever::Systems), and GameSession routes
// by this classification: a system declared Wrath is never parsed or sent with the classic
// layouts below until its Wrath implementation lands behind the same seam, one system at a
// time, without touching the classic paths. docs/GAME_VERSIONS.md records what is known to
// differ per system and the checklist for merging the Wrath fork's version of each.
//
// The opcode numbers are the classic ones from the handlers (game_items.cpp, game_trade.cpp,
// game_life.cpp, game_quests.cpp). Most numbers survived into 3.3.5a unchanged — the layouts
// and state machines are what moved — but that is marked unverified in the doc until the fork's
// tables are diffed; if a number did move, this table is the one place that learns it.
#pragma once
#include <stdint.h>

namespace w3n {

enum class ProtoSystem : uint8_t { Other, Loot, Trade, Gossip, Quest };

inline ProtoSystem protoSystemOf(uint16_t op) {
    switch (op) {
        // Loot (game_items.cpp). CMSG_AUTOSTORE_LOOT_ITEM is the take-one-item packet.
        case 0x108:  // CMSG_AUTOSTORE_LOOT_ITEM
        case 0x15D:  // CMSG_LOOT
        case 0x15E:  // CMSG_LOOT_MONEY
        case 0x15F:  // CMSG_LOOT_RELEASE
        case 0x160:  // SMSG_LOOT_RESPONSE
        case 0x161:  // SMSG_LOOT_RELEASE_RESPONSE
        case 0x162:  // SMSG_LOOT_REMOVED
        case 0x163:  // SMSG_LOOT_MONEY_NOTIFY
        case 0x165:  // SMSG_LOOT_CLEAR_MONEY
        case 0x29E:  // SMSG_LOOT_ALL_PASSED
        case 0x29F:  // SMSG_LOOT_ROLL_WON
        case 0x2A0:  // CMSG_LOOT_ROLL
        case 0x2A1:  // SMSG_LOOT_START_ROLL
        case 0x2A2:  // SMSG_LOOT_ROLL
            return ProtoSystem::Loot;
        // Trade (game_trade.cpp): the whole block, initiate through status extended.
        case 0x116:  // CMSG_INITIATE_TRADE
        case 0x117:  // CMSG_BEGIN_TRADE
        case 0x118:  // CMSG_BUSY_TRADE
        case 0x11A:  // CMSG_ACCEPT_TRADE
        case 0x11B:  // CMSG_UNACCEPT_TRADE
        case 0x11C:  // CMSG_CANCEL_TRADE
        case 0x11D:  // CMSG_SET_TRADE_ITEM
        case 0x11E:  // CMSG_CLEAR_TRADE_ITEM
        case 0x11F:  // CMSG_SET_TRADE_GOLD
        case 0x120:  // SMSG_TRADE_STATUS
        case 0x121:  // SMSG_TRADE_STATUS_EXTENDED
            return ProtoSystem::Trade;
        // Gossip / talking to NPCs (game_life.cpp), including the NPC text that fills the menu.
        case 0x17B:  // CMSG_GOSSIP_HELLO
        case 0x17C:  // CMSG_GOSSIP_SELECT_OPTION
        case 0x17D:  // SMSG_GOSSIP_MESSAGE
        case 0x17E:  // SMSG_GOSSIP_COMPLETE
        case 0x17F:  // CMSG_NPC_TEXT_QUERY
        case 0x180:  // SMSG_NPC_TEXT_UPDATE
            return ProtoSystem::Gossip;
        // Questing (game_quests.cpp): giver windows, log updates, quest query.
        case 0x05C:  // CMSG_QUEST_QUERY
        case 0x05D:  // SMSG_QUEST_QUERY_RESPONSE
        case 0x182:  // CMSG_QUESTGIVER_STATUS_QUERY
        case 0x183:  // SMSG_QUESTGIVER_STATUS
        case 0x184:  // CMSG_QUESTGIVER_HELLO
        case 0x185:  // SMSG_QUESTGIVER_QUEST_LIST
        case 0x186:  // CMSG_QUESTGIVER_QUERY_QUEST
        case 0x188:  // SMSG_QUESTGIVER_QUEST_DETAILS
        case 0x189:  // CMSG_QUESTGIVER_ACCEPT_QUEST
        case 0x18A:  // CMSG_QUESTGIVER_COMPLETE_QUEST
        case 0x18B:  // SMSG_QUESTGIVER_REQUEST_ITEMS
        case 0x18C:  // CMSG_QUESTGIVER_REQUEST_REWARD
        case 0x18D:  // SMSG_QUESTGIVER_OFFER_REWARD
        case 0x18E:  // CMSG_QUESTGIVER_CHOOSE_REWARD
        case 0x18F:  // SMSG_QUESTGIVER_QUEST_INVALID
        case 0x190:  // CMSG_QUESTGIVER_CANCEL
        case 0x191:  // SMSG_QUESTGIVER_QUEST_COMPLETE
        case 0x192:  // SMSG_QUESTGIVER_QUEST_FAILED
        case 0x194:  // CMSG_QUESTLOG_REMOVE_QUEST
        case 0x195:  // SMSG_QUESTLOG_FULL
        case 0x196:  // SMSG_QUESTUPDATE_FAILED
        case 0x197:  // SMSG_QUESTUPDATE_FAILEDTIMER
        case 0x198:  // SMSG_QUESTUPDATE_COMPLETE
        case 0x199:  // SMSG_QUESTUPDATE_ADD_KILL
        case 0x19A:  // SMSG_QUESTUPDATE_ADD_ITEM
            return ProtoSystem::Quest;
        default:
            return ProtoSystem::Other;
    }
}

}  // namespace w3n
