// game_ui.hpp — the touch screen in the game (UI stages 1-6) and the game side of the controller (stage 5.11).
//
// The touch screen is drawn by the GPU from a HudList (320x240, ui_render): a header (window / tab title, pin, money),
// the content area and a bar of eight tabs at the bottom, 40 px each: Combat (party, target of target, auras,
// cooldowns, nearby units), Map (zone map with us, units, quest givers, the tracked quest), Bags (item grid / paper
// doll), Spells (spell book / talents), Quests (log, tracked quest, reputation), Chat (channel tabs, keyboard, quick
// phrases), Social (group, guild, friends, ignore), Settings (controls, graphics, interface). Windows of NPCs and
// objects open over the content by themselves and close when done: loot, gossip, quest giver, vendor, trainer,
// innkeeper, bank, flight master, mailbox, auctioneer, trade; plus death, invitations, confirmations and tooltips.
//
// Touch: a tap acts on release; a long press (0.5 s) shows the tooltip of an item / spell / aura; dragging a spell or
// a usable item shows the controller bars over the content to drop it on a slot. Combat switches to the Combat tab
// and back to the Map tab afterwards unless a tab is pinned (the pin in the header); SELECT + D-pad left/right turns
// the tabs. Dangerous actions (destroy, selling rare items, abandoning a quest, deleting mail) ask first.
//
// Pad actions come from pad.hpp (scheme New 3DS or Old 3DS); this class decides what they mean in the game:
// soft targeting (a spell or attack without a living target takes the enemy in front), interact (the target, else
// the nearest lootable corpse / NPC in front), assist, last hostile target, aiming with the C-Stick while L/R is held.
#pragma once
#include <3ds.h>
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "action_layout.hpp"
#include "companion_keys.hpp"
#include "game.hpp"
#include "hud.hpp"
#include "hud_game.hpp"
#include "pad.hpp"
#include "questdb.hpp"

// 6.90: the items an enchant can be cast on - worn ones first (slot order), then the bags - and whether a recipe's reagents and
// tools are at hand (game_ui_tabs.cpp)
std::vector<w3n::InvItem> enchantTargets(w3n::GameSession& g, const w3n::Recipe* r);
bool craftHasMaterials(w3n::GameSession& g, const w3n::Recipe& r);
#include "questwatch.hpp"

bool companionsFileOn();   // WoWVita: single player's companions are on (offline_party.txt)

class GameUi {
public:
    // 6.99: a spell's icon as the book shows it - Attack / Shoot with the weapon in hand (for the top screen's bars too)
    ui::Image shownSpellIcon(uint32_t spell) const { return spellIcon(spell); }
    struct Input {
        u32 down;                     // raw keys (only the touch bit is read here)
        bool touched;                 // the finger came down this frame (touchX/Y = where)
        int touchX, touchY;           // pixels on the bottom screen
        const float* pos;             // character feet position
        float yaw;                    // character facing
        uint32_t nowMs;
        const char* selfName;
        const PadOut* pad = nullptr;  // this frame's controller intents (nullptr: none)
        PadConfig* cfg = nullptr;     // settings panel edits it
        ActionLayout* bars = nullptr; // the hotbars (bound / used here)
        CompanionKeys* compKeys = nullptr;   // WoWVita: the rear touchpad's companion hotkey sets (bound / used here)
        bool touchHeld = false;       // the finger is on the screen (touchX/Y = where it is now)
        bool touchUp = false;         // the finger left the screen this frame (touchX/Y unused)
        uint32_t mapId = 0;           // the map we are on (Map tab)
        bool offline = false;         // WoWVita: the single-player world (the Companions page: its own commands)
        std::string compStatus;       // WoWVita: single player's party size / next fee / The Basics (the Allies page)
        uint32_t zone = 0;            // 6.94: the zone we stand in (AreaTable top parent of the terrain's area; 0 = not known)
        // 7.04: the zone (AreaTable top parent) of the terrain at a world point of a map, from the terrain's own area grid
        // (areas_<map>.bin) - the continent map picks and lights a zone by its real shape; nullptr / 0: not known
        uint32_t (*zoneAtPoint)(uint32_t mapId, float x, float y) = nullptr;
        // UI stage 10, ground spells: the C-Stick (dead zone applied, -1..1), the camera's yaw (the stick moves the ring
        // the way the camera looks) and the height of the ground / floor under a point (nullptr: keep the height)
        float stickX = 0, stickY = 0, camYaw = 0;
        bool (*groundAt)(float x, float y, float zRef, float* z) = nullptr;
        int layoutNow = 0;            // WoWVita: the screen layout in use (Settings lights it)
    };
    struct Output {
        bool faceYaw = false;         // turn the character (and the camera) to 'yaw'
        float yaw = 0;
        bool blockMove = false;       // dead (not yet released): the character cannot move
        bool blockJump = false;       // the jump button did something else (closed a window) or we are dead
        bool keyboardShown = false;   // the system keyboard ran (the frame took long)
        bool quit = false, freeCamera = false, showDebug = false;
        bool characters = false;      // START menu "Characters": log out to the character list
        bool configChanged = false, layoutChanged = false;
        bool compKeysChanged = false; // WoWVita: a companion hotkey was bound or cleared (main.cpp saves them)
        bool graphicsChanged = false; // draw distance / crowd / doodads changed in Settings
        bool soundChanged = false;    // a volume changed in Settings
        std::vector<const char*> sounds;   // events to play this frame (audio.cpp names)
        // UI stage 10: a ground spell is being placed - the ring (where, how big) and the C-Stick is ours, not the camera's
        bool placing = false;
        float placePos[3] = {0, 0, 0};
        float placeRadius = 0;
        std::string placeName;
    };

    // Call every frame while online.
    Output update(w3n::GameSession& g, const Input& in, bool walking);
    // 6.63: the followed quests (the top screen's tracker reads them)
    bool questCompassBearing(const w3n::GameSession& g, uint32_t map, const float* pos, float* bearing, bool* turnIn = nullptr);
    const std::vector<uint32_t>& followedQuests() const { return watch_.ids(); }
    // Rebuilds the touch screen's draw list when something changed (or every 250 ms); true when it did (draw it).
    bool draw(w3n::GameSession& g, const Input& in, float fps, uint32_t latencyMs);
    const HudList& screen() const { return list_; }
    bool gamePage() const { return gamePage_; }
    void reset();

    enum class Tab : uint8_t { Chat, Bags, Gear, Spells, Quests, Combat, Map, Social, Settings };
    // WoWVita: the HUD's micro menu (WoW-style layout) opens a tab as a window
    void openTab(Tab t) { setTab(t); }
    enum class Panel : uint8_t {
        Tabs, Death, Loot, Gossip, Menu, Context, Settings, Vendor, Quest, Trainer, Binder, ItemInfo, Buffs, Invite,
        SpellInfo, Confirm, Bank, Taxi, Mail, Auction, Trade, Keyboard,
        Inspect,   // UI stage 9: another player's gear and honour
        Pet,       // UI stage 13: the pet's bar, mood, auto-cast, rename, feeding
        Stable,    // UI stage 13: the stable master (hunters)
        Roll,      // 6.88: a group loot roll (Need / Greed / Pass)
        Wardrobe,
        Book,      // WoWVita: a book, letter or plaque being read
    };
    Panel panel(const w3n::GameSession& g) const;   // what the centre area shows now
    Tab tab() const { return tab_; }
    // UI stage 14: the Equipment page is shown (no window over it): the top screen shows the character window instead of the HUD
    void testOpenAllies(int page) { tab_ = Tab::Social; subSocial_ = 4; compPage_ = page; }   // PC test (W3D_TEST_ALLIES)
    void testOpenRealm(int page) { tab_ = Tab::Settings; subSettings_ = 4; realmPage_ = page; }   // PC test (W3D_TEST_REALM)
    bool charSheetOpen(const w3n::GameSession& g) const { return tab_ == Tab::Bags && subBags_ == 1 && panel(g) == Panel::Tabs; }
    bool wardrobeOpen(const w3n::GameSession& g) const { return panel(g) == Panel::Wardrobe; }
    uint64_t wardrobeTarget() const { return lookTarget_; }
    const std::array<uint32_t, 19>& wardrobeDraft() const { return lookDraft_; }
    bool companionResizeAvailable(bool offline) const { return offline && tab_ == Tab::Social && subSocial_ == 5; }
    bool windowEnlarged() const { return windowEnlarged_; }
    // The button and the platform layout use the same gate: only hotbar pages and the
    // companion gear pages may enlarge; NPC dialogs stay at their normal size.
    bool largeWindowActive(const w3n::GameSession& g, bool offline) const {
        const Panel p = panel(g);
        const bool hotbar = p == Panel::Tabs || p == Panel::Keyboard || p == Panel::ItemInfo || p == Panel::SpellInfo;
        const bool companion = companionResizeAvailable(offline) &&
                               (p == Panel::Tabs || p == Panel::ItemInfo || p == Panel::Confirm);
        return windowEnlarged_ && (hotbar || companion);
    }
    bool companionEnlarged(bool offline) const { return companionResizeAvailable(offline) && windowEnlarged_; }
    bool pinned() const { return pinned_; }
    uint64_t aimed() const { return aim_; }          // unit under the C-Stick ring (L/R held), 0 = none
    int shownSet() const { return shownSet_; }       // hotbar set on the bars
    bool binding() const { return bindArmed_; }
    bool backButtonUp(const w3n::GameSession& g) const;   // a "< ..." back button on the page as it stands now (not a stale draw)
    // WoWVita: the hotkey tier the assignment window shows (1 L1/R1 gold, 2 L2/R2 purple, 3 L3/R3 cyan);
    // its tabs switch it in the window, an active section switches it too
    int bindTier() const { return bindTier_; }
    bool dragging() const { return drag_.active; }
    bool cancelPending() const { return drag_.active || bindArmed_ || place_.on || card_; }   // Circle cancels this before it closes a window
    // A picker/list opened over a tab: an automatic tab turn waits for it instead of
    // leaving it to surface, stale, when the player comes back to that tab.
    bool substateOpen() const {
        return phrases_ || moveOpen_ || splitOpen_ || useOnPick_ || craftPick_ || lootPick_ >= 0 ||
               compGiveOpen_ || petFeedList_;
    }
    void cancelPress();   // a finger still down taps nothing (Circle closed its window from outside)
    void cancelSynthPress();   // a made-up press / drag is gone whole (a modal notice owns the screen: no release leaks under it)

    enum class Act : uint8_t {
        Tab, Release, Reclaim, ResAccept, ResDecline, HealerYes, HealerNo, HealerTalk, LootItem, LootMoney, LootAll, LootClose,
        GossipOption, GossipClose, SelectItem, Use, Equip, Unequip, Destroy, BindItem, PagePrev, PageNext,
        UseOnItem, UseOnBack,   // 7.16: an item applied to another item (a lure on the fishing pole, a weapon oil)
        BarCell, BindSpell, ClearSlot, MenuItem, ContextItem, Setting, ClosePanel,
        // stages 5.12-5.14
        GossipQuest, VendorMode, VendorPick, VendorBuy, VendorSell, VendorSellJunk, VendorBuyback, VendorRepair, VendorCompRepair, VendorCompPage, VendorCompPay, VendorClose,
        QuestPick, QuestAccept, QuestContinue, QuestComplete, QuestReward, QuestClose, QuestScroll,
        LogSelect, LogBack, LogAbandon, LogReputation,
        TrainerPick, TrainerTrain, TrainerClose, TrainerFilter, BinderYes, BinderNo,
        ItemInfo, InfoBack, BuffPick, BuffCancel, InviteYes, InviteNo, OpenItem,
        // UI stages 1-6
        Pin, Enlarge, SubView, TargetUnit, CancelCast, ConfirmYes, ConfirmNo, TrackQuest, CompassQuest, SpellPick,
        MapMode, MapZoom, MapTap, MapUnits, MapQuests, ChatChannel, ChatWrite, ChatScroll, ChatPhrases, PhrasePick,
        TalentTree, TalentPick, TalentLearn,
        SkillPick, SkillHeader, SkillAbandon, TalentWipe,   // 6.19: the skills page
        SocialPick, FriendAdd, FriendRemove, IgnoreAdd, IgnoreRemove, Whisper, GroupInvite, GroupLeave, ResetInstances, GroupKick,
        GroupPromote, GuildRefresh, GuildAccept, GuildDecline,
        BankPick, BankEquipBag, BankDeposit, BankWithdraw, BankBuySlot, BankClose, BankMode, BankPickBag,
        TaxiPick, TaxiFly, TaxiClose,
        MailPick, MailTakeMoney, MailTakeItem, MailDelete, MailCompose, MailSend, MailClose, MailBack, MailField,
        AuctionMode, AuctionSearch, AuctionPick, AuctionBuyout, AuctionBid, AuctionSell, AuctionSellPick,
        AuctionPrice, AuctionClose, AuctionCancel, AuctionFilter,
        TradeOffer, TradePick, TradeGold, TradeAccept, TradeCancel, TradeAnswer, TradeClear,
        KeyboardKey,
        ChatDest, ChannelSay, ChannelList, ChannelLeave, ChannelJoin,   // stage 5.46: chat destinations and channels
        EmotePick,   // the animation stage: text emotes, sit / stand (arg 1000)
        InspectSlot, // UI stage 9: an item of the inspected player (arg = entry): its tooltip
        // UI stage 13: pets
        PetOpen,     // the pet window (Combat strip, menu)
        PetCommand,  // arg = PetCmdId: attack / follow / stay / passive / defensive / aggressive
        PetCast,     // arg = spell of the pet's book
        PetAuto,     // arg = spell: auto-cast on / off
        PetBind,     // arg = PetCmdId (< 100) or 100000 + spell: arm the hotbar binding
        PetRename, PetDismiss, PetSendAway, PetFeed, PetFeedPick,
        StablePick, StableStable, StableUnstable, StableBuy, StableClose,
        // 6.38: the profession window (Spells tab, Craft)
        MoveItem, MoveTo, SplitItem, SplitStep, SplitDo, CraftSkill, CraftChips, CraftPick, CraftMake, CraftAll, CraftStop, CraftItem,
        CraftHaveMats,   // 6.90: the "have materials" filter
        RollVote,    // 6.88: arg = kRollPass / kRollNeed / kRollGreed for the first roll waiting
        ItemCard,    // 6.91: arg = item entry: the item's mini window over whatever is open
        AmmoPick, AmmoClear,
        ItemTipScroll,
        CardClose,   // 6.91: a tap anywhere closes it
        CardLink,    // 6.94: the card's "To chat": the chat keyboard opens with the item's link at the start of the message
        ReadItem, BookNext, BookPrev, BookClose,   // WoWVita: reading
        Companion, CompanionsFile, SocialAggro, Durability, Realm,                 // WoWVita: the Companions page (Social): a command; single-player on / off
        CompPage, CompFilter, CompClass, CompRole, CompHire, CompSetRole, CompMark, CompSpec,
        CompKeyClear,  // WoWVita: (L2 / R2 held on the Orders page) the next companion key pressed is cleared
        CompGearMember, CompGearSlot, CompGearAuto, CompGearGive, CompGearTake, CompGearLock, CompGearView, CompGearScroll, CompGearItem,
        CompGearTab, CompGearEquip, CompGiveItem, CompGivePage, CompGiveQty, CompGiveGo, CompGiveClose,   // the Gear / Inventory tabs and the Give Items window
        LootEquip, LootPick, LootPickGo, LootPickClose,   // loot: give an upgrade to a companion, the Give and Equip picker
        LookTarget, LookPreset, LookSlot, LookPick, LookPage, LookSave, LookApply, LookClear,   // Transmog: the wardrobe page
        BindTier,   // WoWVita: the assignment window's tier tab (arg 1 L1/R1, 2 L2/R2, 3 L3/R3)
        CompCell,   // WoWVita: a rear section's cell in the assignment window (arg = companion slot 0..47)
        ModalBlock, // WoWVita: a modal window's covered area (arg 1 assignment, 2 phrases): registered first
                    // under the window's own buttons, so a tap in its gaps/title hits this no-op instead of
                    // the page underneath; never focusable, and it covers only the window - the header and
                    // tab bar stay tappable while binding, as intended
    };
    // A tap region of the last draw (pixels). Long press shows info (kind 1 item entry / inventory index, 2 spell,
    // 3 aura spell); drag carries a spell (dragKind 1) or an item entry (2) to a hotbar slot.
    struct Button {
        int x, y, w, h;
        Act act;
        int arg;
        uint8_t infoKind = 0, dragKind = 0;   // info: 1 item entry, 2 spell, 3 aura, 4 a carried item (guid)
        uint32_t infoId = 0, dragId = 0;
        uint64_t guid = 0;   // queued-press identity: who/what it acts on (a guid, a mail/quest id, a slot count, or a folded item+money stamp)
        bool back = false;   // WoWVita: a "Back" button (the pad's cancel presses it)
        bool picker = false;   // WoWVita: registered by the hotkey assignment window (its cells, tier tabs, Cancel)
        bool phrases = false;  // WoWVita: registered by the chat quick-phrases window (its pages and rows)
        int cx() const { return x + w / 2; }
        int cy() const { return y + h / 2; }
    };
    const std::vector<Button>& buttons() const { return buttons_; }   // tap regions of the last draw (PC test)
    // WoWVita: menu buttons - a highlighted button the D-pad moves between (the tap regions of the last draw) and the
    // face buttons press (main.cpp turns them into taps / long presses at focusX/focusY)
    void setFocus(bool on);
    bool focusOn() const { return focusOn_; }
    void focusMove(int dx, int dy);   // to the nearest button that way
    bool focusSnap();                 // keeps the focus on a button after a redraw; false: no button at all
    int focusX() const { return focusX_; }
    uint32_t focusGen() const { return focusGen_; }   // bumps when the page identity under the focus changes (a queued press must not fire on the new page); view state (page/scroll/stepper/filter) does not bump it
    // Acts whose arg is derived from the view state, so the same button carries a
    // different arg after its own press (MapZoom's absolute zoom, BookNext's line
    // count, a member cycle's next index): a queued press / the focus matches such
    // a button by act and spot, not by arg. Direction lives in the spot (the + and
    // - buttons are different places), so this cannot turn one intent into another.
    static bool argFollowsView(Act act) {
        switch (act) {
            case Act::MapZoom: case Act::MapUnits: case Act::MapQuests: case Act::CraftChips:
            case Act::BookNext: case Act::BookPrev: case Act::CompGearMember: case Act::LookTarget:
                return true;
            default: return false;
        }
    }
    // Acts a held Cross may repeat: steppers, pagers and scrolls only - a fixed
    // direction per button, no toggle, no purchase, no answer. Anything that
    // flips state (a setting, a fold, a filter) or spends is deliberately absent.
    static bool repeatableAct(Act act) {
        switch (act) {
            case Act::SplitStep: case Act::CompGiveQty: case Act::PageNext: case Act::PagePrev:
            case Act::VendorCompPage: case Act::CompGivePage: case Act::LookPage: case Act::CompGearScroll:
            case Act::ChatScroll: case Act::QuestScroll: case Act::ItemTipScroll: case Act::CraftChips:
            case Act::MapZoom: case Act::BookNext: case Act::BookPrev:
                return true;
            default: return false;
        }
    }
    int focusY() const { return focusY_; }
    // Who/what the open yes/no question is about (0: none up): a different target
    // under the same Confirm panel is a new arrival, never the question on screen.
    uint64_t confirmIdentity() const { return open_ == Panel::Confirm ? confirmKey_ : 0; }
    // Runs a hotbar slot (pad addressing): spell with soft targeting, item from the bags, fixed set-0 action.
    void useItemFaced(w3n::GameSession& g, const w3n::InvItem& it, const Input& in, Output& out);
    void useSlot(w3n::GameSession& g, const Input& in, int slot, Output& out);
    void useCompanionKey(w3n::GameSession& g, const Input& in, int slot, Output& out);   // WoWVita (#267, companion_keys.hpp)
    void runOrderEmote(w3n::GameSession& g, const Input& in, int cmd, int filter);      // #267: an order/emote, from any set
    bool placing() const { return place_.on; }
    // Act::KeyboardKey args: a Unicode codepoint to type, or one of these (above U+10FFFF, so no
    // Cyrillic/accented codepoint can collide with a function key as 1001..1005 one day could).
    enum : int { kKbBack = 0x110001, kKbShift = 0x110002, kKbSymbols = 0x110003, kKbOk = 0x110004, kKbCancel = 0x110005 };
    using TextDone = std::function<void(w3n::GameSession&, uint32_t, const std::string&)>;
    // Opens the on-screen keyboard (stage 5.46, game_ui_keyboard.cpp): 'done' runs on OK, Cancel / B drop the text.
    void askText(const Input& in, const std::string& hint, const std::string& initial, bool numbers, TextDone done, size_t maxLen = 255);
    bool keyboardEnlarged() const { return kb_.on && windowEnlarged_; }
    bool keyboardOpen() const { return kb_.on; }      // the on-screen keyboard (stage 5.46) is up: the character stands still
    std::string keyboardText() const { return kb_.text; }

private:
    // ---- drawing helpers (game_ui_widgets.cpp)
    enum class Style : uint8_t { Normal, Primary, Danger, Toggle, ToggleOn, Disabled, Flat };
    // Returns the registered region, so a caller can stamp the identity a queued press
    // must match (Button::guid) on it. A Disabled button registers nothing - taps and
    // focus pass it by as before - and returns a scratch button instead.
    Button& btn(int x, int y, int w, int h, const std::string& label, Act act, int arg, Style st = Style::Normal,
                ui::Font f = ui::Font::Normal);
    Button& region(int x, int y, int w, int h, Act act, int arg);
    void window(int x, int y, int w, int h, bool dialog = false);
    void iconBox(int x, int y, int size, const ui::Image& icon, const std::string& name, uint32_t border, bool dim = false);
    // 7.17: the green glow of an enchanted item, drawn behind its icon (bags, equipment, the card, the item pickers)
    void itemGlow(const w3n::InvItem& it, int x, int y, int size);
    int money(int xRight, int y, uint32_t copper, ui::Font f = ui::Font::Small);   // coins; returns the width
    void header(w3n::GameSession& g, const std::string& title);
    void tabBar();
    void pager(int y, int page, int pages);       // "< 1/3 >" at the bottom right of the content
    void hintStrip(const Input& in);
    void crossbarPicker(w3n::GameSession& g, const Input& in);   // the drop / bind targets over the content
    ui::Image spellIcon(uint32_t spell) const;
    // 6.95: spells shown with the icon of the weapon in hand (Attack: main hand; Auto Shot, Shoot, Throw ...: the ranged slot)
    ui::Image weaponIcon_[2];
    const w3n::GameSession* gameSess_ = nullptr;
    ui::Image itemIcon(w3n::GameSession& g, uint32_t entry);
    std::string spellLabel(const w3n::GameSession& g, uint32_t spell) const;
    ui::Font listFont() const;

    // ---- actions (game_ui.cpp)
    void doAction(w3n::GameSession& g, const Input& in, Act act, int arg, Output& out);
    Output updateInner(w3n::GameSession& g, const Input& in, bool walking);
    void soundEvents(w3n::GameSession& g, const Input& in, Output& out);   // what this frame sounds like
    bool clicked_ = false;            // a button acted this frame
    int phrasePage_ = 0;              // the chat popup: 0 phrases, 1 emotes
    uint8_t soundTab_ = 0xFF, soundPanel_ = 0xFF;
    uint64_t soundTarget_ = 0;
    uint32_t soundLevel_ = 0;
    void pressSpell(w3n::GameSession& g, uint32_t spell, const Input& in, Output& out);
    // UI stage 10: ground spells and items - a ring on the ground moved with the C-Stick; the same button again (or the
    // interact button) casts at it, cancel drops it. With the "At target" setting a target in range is used at once.
    struct Place {
        bool on = false;
        uint32_t spell = 0, item = 0;  // the spell, and the item entry when it is an item's (0: a spell of ours)
        float pos[3] = {0, 0, 0};
        float range = 30, radius = 5;
        uint32_t lastMs = 0;
    } place_;
    void beginPlace(w3n::GameSession& g, const Input& in, uint32_t spell, uint32_t item, Output& out);
    void updatePlace(w3n::GameSession& g, const Input& in, Output& out);
    void confirmPlace(w3n::GameSession& g, const Input& in, Output& out);
    void interactAction(w3n::GameSession& g, const Input& in, Output& out);
    void cancelAction(w3n::GameSession& g, const Input& in);
    void teleportPick(w3n::GameSession& g, uint32_t now);   // offline test mode: the picked place of the .dbg tele list
    void openChat(w3n::GameSession& g, const Input& in, Output& out, const std::string& prefix = "", const std::string& link = "");   // 6.94: link = |Hitem:..| text put before what is typed
    // The on-screen keyboard (stage 5.46, game_ui_keyboard.cpp): replaces the system applet, which blocked the
    // game for seconds. askText() opens it; 'done' runs on OK (Cancel / B drop the text). The layout follows the
    // interface language (keyboard_layout.hpp: Cyrillic, accented Latin, English fallback). Key codes
    // (Act::KeyboardKey arg): a codepoint to type (lower case; Shift / Caps make it upper), kKbBack .. kKbCancel
    // the function keys.
    void drawKeyboard(w3n::GameSession& g, const Input& in);
    void keyboardKey(w3n::GameSession& g, const Input& in, int code);
    void closeKeyboard();
    struct Kb {
        bool on = false, numbers = false, shift = false, caps = false;
        int page = 0;   // keyboard_layout page: 0 letters, then accents/Latin, then symbols (cycled by kKbSymbols)
        std::string text, hint;
        size_t maxLen = 255;
        TextDone done;
    } kb_;
    Panel kbReturn_ = Panel::Tabs;
    // chat destination of the Write button: "s" say, "y" yell, "p" party, "r" raid, "g" guild, "w" whisper, "c1".."c9" channel
    std::string chatDest_ = "s";
    std::vector<std::string> chatDests(const w3n::GameSession& g) const;
    std::string chatDestLabel(const w3n::GameSession& g, const std::string& d) const;
    std::string chatDestPrefix(const w3n::GameSession& g, const std::string& d) const;
    std::string whisperTarget(const w3n::GameSession& g) const;
    void touch(w3n::GameSession& g, const Input& in, Output& out);
    void setTab(Tab t);
    void autoTabs(w3n::GameSession& g, const Input& in);
    void confirm(const std::string& question, Act act, int arg, uint64_t key = 0);
    // The live target a confirm act would hit right now, folded to one key (0: the
    // act has no target beyond its question). Asked when the question opens and
    // again on Yes: a changed target cancels instead of acting on its successor.
    uint64_t confirmTargetKey(const w3n::GameSession& g, Act act, int arg) const;
    uint64_t cycleUnits(const w3n::GameSession& g, const Input& in, bool enemies, int dir = 1) const;
    uint64_t aimUnit(const w3n::GameSession& g, const Input& in, float yaw, bool enemies) const;
    void faceTarget(const w3n::GameSession& g, const Input& in, Output& out) const;
    std::vector<w3n::InvItem> listed(const w3n::GameSession& g) const;   // items of the current tab
    // the Spells tab's Book page (#175): recipes live in the Crafting tab and never list here;
    // showAllRanks off keeps only the highest known rank of each spell
    std::vector<uint32_t> bookSpells(const w3n::GameSession& g, bool showAllRanks) const;
    std::vector<w3n::InvItem> sellable(const w3n::GameSession& g) const;   // bags, not equipped, for the vendor
    void questPrimary(w3n::GameSession& g, const Input& in);              // Accept / Continue / Complete
    std::vector<int> trainerRows(const w3n::GameSession& g) const;   // indices into trainer.spells shown now
    void hint(const std::string& s, uint32_t nowMs) { hint_ = s; hintMs_ = nowMs; dirty_ = true; }
    // a "why not" (no target, none left ...): the touch screen's line as before and the red line at the top of the screen
    void refuse(w3n::GameSession& g, const std::string& s, uint32_t nowMs) { hint(s, nowMs); g.uiLine(s, nowMs, false); }
    void dropOnSlot(const Input& in, int slot, Output& out);
    void showInfo(w3n::GameSession& g, const Button& b);
    const Button* hit(int x, int y) const;
    std::vector<Tab> tabOrder() const;

    // ---- tabs and windows (game_ui_tabs.cpp, game_ui_windows.cpp)
    void drawPanel(w3n::GameSession& g, const Input& in);
    void drawCombat(w3n::GameSession& g, const Input& in);
    void drawMap(w3n::GameSession& g, const Input& in);
    void mapTap(const Input& in);   // 6.69: a tap on the map picture: the world -> a continent, a continent -> the zone under the finger
    void drawChat(w3n::GameSession& g, const Input& in);
    void drawItems(w3n::GameSession& g, const Input& in);
    void drawPaperDoll(w3n::GameSession& g, const Input& in);
    void drawSpells(w3n::GameSession& g, const Input& in);
    void drawTalents(w3n::GameSession& g, const Input& in);
    void drawSkills(w3n::GameSession& g, const Input& in);   // 6.19
    void drawCraft(w3n::GameSession& g, const Input& in);    // 6.38: professions - recipes, reagents, Create / Create All
    void craftTick(w3n::GameSession& g, const Input& in);    // 6.38: the next piece of a Create All
    bool craftCast(w3n::GameSession& g, const Input& in, uint32_t spell, uint64_t itemGuid);
    void spellTabs(int active);                               // the Book / Talents / Skills buttons
    void drawQuestLog(w3n::GameSession& g, const Input& in);
    void drawSocial(w3n::GameSession& g, const Input& in);
    void drawSettings(const Input& in);
    void drawDeath(w3n::GameSession& g, const Input& in);
    void drawLoot(w3n::GameSession& g, const Input& in);
    void drawLootPicker(w3n::GameSession& g);
    uint64_t lootSingle_[16] = {};   // the one companion a loot row would improve (for its Equip button)
    void drawRoll(w3n::GameSession& g, const Input& in);   // 6.88
    void drawGossip(w3n::GameSession& g);
    void drawVendor(w3n::GameSession& g, const Input& in);
    void drawTrainer(w3n::GameSession& g);
    void drawItemInfo(w3n::GameSession& g);
    void drawItemCard(w3n::GameSession& g);           // 6.91: the item's mini window (over any panel)
    void openCard(uint32_t entry, const w3n::InvItem* inst = nullptr);
public:
    bool cardOpen() const { return card_; }       // 6.91 (tests)
    uint32_t cardItem() const { return card_ ? infoEntry_ : 0; }
private:
    void drawSpellInfo(w3n::GameSession& g, const Input& in);
    void drawBuffs(w3n::GameSession& g, const Input& in);
    void drawQuest(w3n::GameSession& g);
    void drawMenu(w3n::GameSession& g);
    void drawContext(w3n::GameSession& g, const Input& in);
    void drawInspect(w3n::GameSession& g);
    void drawConfirm();
    void drawBank(w3n::GameSession& g, const Input& in);
    void drawTaxi(w3n::GameSession& g, const Input& in);
    void drawMail(w3n::GameSession& g, const Input& in);
    void drawAuction(w3n::GameSession& g, const Input& in);
    std::string auctionFilterLabel(const w3n::GameSession& g, int which) const;
    void drawTrade(w3n::GameSession& g, const Input& in);
    void drawBars(w3n::GameSession& g, const Input& in);
    void drawPet(w3n::GameSession& g, const Input& in);          // UI stage 13
    void drawStable(w3n::GameSession& g, const Input& in);
    int petStrip(w3n::GameSession& g, const Input& in);          // the pet's buttons at the bottom of the Combat tab: its height (0 = no pet)
    ui::Image actionIcon(w3n::GameSession& g, const ActionSlot& a);
    std::string actionName(w3n::GameSession& g, const ActionSlot& a) const;
    std::string panelTitle(w3n::GameSession& g, Panel p) const;

    HudList list_;                    // the touch screen
    bool bigText_ = false;            // PadConfig::bigText (lists and chat in the normal font)
    const ActionLayout* barsView_ = nullptr;   // the hotbars for drawing (set by update / draw)
    std::vector<uint64_t> rows_;      // guid per nearby row (TargetUnit arg)
    std::vector<Button> buttons_;     // tap regions of the last draw
    Button disabledBtn_{};            // btn()'s return for Style::Disabled (never in buttons_)
    bool gamePage_ = true, dirty_ = true;
    bool focusOn_ = false;   // WoWVita: menu buttons
    bool focusStale_ = false;   // the page under the focus changed: re-land on its first button at the next draw
    int focusX_ = 0, focusY_ = 0;
    uint32_t focusGen_ = 0;
    uint64_t focusSig_ = 0;     // the page identity as last drawn (panel/tab/sub-pages/overlays/content)
    uint64_t viewSig_ = 0;      // identity + view state as last drawn (page/scroll/stepper/filter: redraws, never re-lands or drops a queued press by itself)
    uint64_t backSig_ = 0;      // identity + view, ignoring the active set/section (backButtonUp)
    bool focusSigInit_ = false;
    Button focusBtn_{};         // the focused button as last drawn/moved to: a view change keeps the focus only if this identity is still under it
    bool focusBtnValid_ = false;
    bool focusable(const Button& b) const;
    void rememberFocus();       // focusBtn_ := the button under the focus (invalid when stale/off/none)
    // Signature of the page under the buttons, in three strengths:
    //  - identity (selection=false, view=false): the page itself (panel/tab/sub-page/
    //    overlay/NPC/content rows and money). Only this bumps focusGen_ / re-lands
    //    the focus, so a queued press survives the view changes its own predecessors
    //    made (a split stepper, a page turn, a scroll, a filter) and is then judged
    //    by the button identity at its aim.
    //  - identity + view (view=true): for the redraw gate and backButtonUp.
    //  - full (selection=true): identity + view + which row is picked. A finger
    //    press still cancels if any of it moves under the finger.
    uint64_t pageSignature(const w3n::GameSession& g, bool selection = true, bool ignoreSet = false, bool view = false) const;   // ignoreSet: a shoulder/rear section joining does not stale the page (Circle+set still goes back)
    Panel drawnPanel_ = Panel::Tabs;   // the panel the buttons were last drawn for (tab-bar focus stays out of modal panels)
    bool focusFirst();   // land on the page's safe default, else its first content button; false: none focusable
    const Button* safeFocusButton() const;   // the harmless landing (No / Decline / Pass / the current Settings sub-tab), if drawn
    void drawBook(w3n::GameSession& g, const Input& in);   // WoWVita: reading
    int bookLine_ = 0;
    int compPage_ = 0, compFilter_ = 0, compClass_ = 0, compRole_ = 0, compSpec_ = -1;
    bool windowEnlarged_ = false;
    bool compResizeAvailable_ = false;
    bool compChangeBag_ = false;
    bool companionMenuReported_ = false;
    uint64_t compGearGuid_ = 0;
    int compGearSlot_ = -1;
    int compGearView_ = 0;     // 0 Equipment tab, 1 Inventory tab
    int compGearScroll_ = 0;   // the page of the Available list / the bag grid
    int compGearSel_ = -1;     // the picked row of the Available list / bag slot of the Inventory tab
    int compPickArg_ = -1;     // set by the draw: bag<<8|slot of the picked pack item, or the companion-bag index
    bool compPickInBag_ = false;
    bool compPickHeirloom_ = false;
    bool compGearReturn_ = false;
    bool compGiveOpen_ = false;   // the Give Items window
    int compGiveSel_ = -1, compGivePage_ = 0, compGiveQty_ = 1;
    int lootPick_ = -1;           // the loot row whose Give and Equip picker is open
    uint64_t lootAsked_ = 0;      // the corpse whose companions' gear was requested
    void drawGiveItems(w3n::GameSession& g, const Input& in);
    int shownCompSet_ = 0;   // WoWVita: the rear set the Orders page last showed
    int shownSection_ = 0;   // WoWVita: the key section last seen active (0 none, 1..3; a change moves the picker tier)
    std::string companionSent_;                            // WoWVita: the last companion command (shown on the page)
    void drawCompanions(w3n::GameSession& g, const Input& in);
    void drawCompanionGear(w3n::GameSession& g, const Input& in);
    void drawWardrobe(w3n::GameSession& g, const Input& in);
    // Transmog editor: the outfit being built (slot -> item entry), the chosen slot / preset / target, the item list's page
    std::array<uint32_t, 19> lookDraft_{};
    int lookSlot_ = 0, lookPreset_ = 0, lookPage_ = 0;
    uint64_t lookTarget_ = 0;
    uint64_t wardrobeSeen_ = 0;
    uint32_t bookPage_ = 0;
    uint32_t lastChat_ = 0, lastDrawMs_ = 0;
    Tab tab_ = Tab::Map;
    bool pinned_ = false;
    bool wasInCombat_ = false;
    int autoTabPending_ = -1;   // an auto-tab switch blocked by pin/off/an NPC window: applied when the way is clear
    bool deathPending_ = false; // the death switch, likewise
    bool autoApplying_ = false; // setTab from auto-tabs itself (a manual turn clears the pending switches)
    uint8_t deathKey_ = 0;   // 6.82: what of the death UI was up last frame (dead / a resurrection offer / the spirit healer's question)
    void deathTab(w3n::GameSession& g, const Input& in);   // 6.82: shows the Combat tab when one of them appears
    Panel open_ = Panel::Tabs;        // Menu / Context / Settings / tooltips when one is open
    int selected_ = 0, page_ = 0;     // bag/gear/spell list: selected index (absolute) and page
    bool selTapped_ = false;          // the selection came from a tap (a second tap shows the tooltip)
    bool bindArmed_ = false;          // the assignment window is up: the next cell tap / button press binds bindWhat_
    ActionSlot bindWhat_;             // (Empty = clear the slot)
    int bindTier_ = 1;                // WoWVita: the tier the assignment window shows (1 gold, 2 purple, 3 cyan);
                                      // sticky across binds, follows an active section, its tabs switch it
    bool tierEnabled(const Input& in, int tier) const;   // a rear tier needs its settings toggle (and no Old 3DS)
    void armBind(const Input& in, ActionSlot what);      // bindArmed_ + the tier of the active section, if any
    void bindCompCell(w3n::GameSession& g, const Input& in, int slot, Output& out);   // a rear cell tapped while armed
    bool bindTierGuard(const Input& in, int pressedTier);   // a pad press binds only on the window's tier
    // 7.16: "Use" on an item that goes on another one (a lure, a weapon oil): the picker of the items it fits
    bool splitOpen_ = false;   // the Bags page shows the split stepper
    int splitCount_ = 1;
    bool moveOpen_ = false;   // the Bags page asks which bag the selected item goes to
    bool useOnPick_ = false;
    uint32_t useOnSpell_ = 0;   // the picker is for this spell-book spell (Disenchant), not for an item's use
    w3n::InvItem useOnFrom_;
    int shownSet_ = 0;                // the hotbar set on the bars (PadOut::set of both schemes)
    uint64_t aim_ = 0, lastHostile_ = 0;
    // vendor (stage 5.13): mode 0 buy, 1 sell, 2 buyback; the selected row (absolute) and page
    int vendorMode_ = 0, vendorSel_ = -1, vendorPage_ = 0;
    uint64_t vendorNpc_ = 0;
    int trainerSel_ = -1;              // index into trainer.spells
    int itemTipScroll_ = 0;
    uint32_t infoEntry_ = 0;           // the item shown by Panel::ItemInfo (stage 5.15 tooltip)
    uint32_t infoSpell_ = 0;           // the spell / aura shown by Panel::SpellInfo
    Panel infoReturn_ = Panel::Tabs;   // where a tooltip goes back to
    uint32_t buffSel_ = 0;             // Panel::Buffs: the selected aura's spell
    w3n::InvItem infoItem_;            // its instance in the bags (guid 0 = a vendor's / reward item)
    bool card_ = false;                // 6.91: the item's mini window is up (infoEntry_ / infoItem_)
    bool trainerAll_ = false;          // also show what we already know
    // quest windows (stage 5.14): text scroll, chosen reward (-1 none), which window they belong to
    int questScroll_ = 0, rewardPick_ = -1;
    // 6.94: the quest text scrolls by a finger drag: the area of the text as last drawn (reset with every redraw)
    bool qsOn_ = false;
    int qsX_ = 0, qsY_ = 0, qsW_ = 0, qsH_ = 0, qsAcc_ = 0;
    uint32_t questKey_ = 0;
    // Quests tab: 0 log, 1 one quest, 2 reputation
    int logView_ = 0, logSel_ = 0;
    questwatch::Watch watch_;          // 6.63: the followed quests (up to five): the Map tab's areas, the top screen's tracker
    uint32_t compassQuest_ = 0;        // the single quest the compass points at (set by the compass button on the quest page)
    questdb::Db qdb_;                  // 6.63: where the objectives are (questdb.bin), opened on first use
    bool qdbTried_ = false, watchLoaded_ = false;
    void openQuestDb();                // the running version's questdb.bin; the bundled one is classic-only
    uint32_t watchReadyMs_ = 0, watchEmptyMs_ = 0;
    uint64_t watchGuid_ = 0;           // the character the followed quests belong to (a file each)
    std::vector<uint32_t> logIds_;
    void syncWatch(w3n::GameSession& g, const Input& in);
    struct QuestAreas { uint32_t id; bool ok; questdb::Quest q; };
    std::vector<QuestAreas> qareas_;
    const questdb::Quest* questAreas(uint32_t id);
public:
    // Collects objective location blips and kill creature entries for tracked quests on the given map.
    void collectQuestBlips(const w3n::GameSession& g, uint32_t mapId,
                           std::vector<QuestBlip>& blips, std::vector<uint32_t>& kills);
private:
    // 7.04: the zone map under a world point of a continent: by the terrain's areas (its shape) when the client knows them,
    // else the smallest WorldMapArea rectangle; *shape = the zone id the terrain gave (0: the rectangle decided)
    ui::MapView zoneUnder(const Input& in, uint32_t mapId, float wx, float wy, uint32_t* shape) const;   // the quest's places from qdb_ (cached); nullptr: not in the database
    std::string hint_;                // the last "why not" (too far, no target ...), 4 s
    uint32_t hintMs_ = 0;
    // sub views: Bags 0 bags / 1 paper doll; Spells 0 book / 1 talents; Social 0 group 1 guild 2 friends 3 ignore;
    // Settings 0 controls / 1 graphics + interface; Chat channel filter; Map 0 zone / 1 continent, zoom 1/2/4
    // 6.95: which bag the grid shows: -1 all, 0 the backpack, 1..4 the bag in slot 19..22 (a quiver, an ammo pouch, a herb bag ...)
    int bagFilter_ = -1;
    std::string bagLabel(const w3n::GameSession& g, int f) const;
    void cycleBagFilter(const w3n::GameSession& g);
    int subBags_ = 0, subSpells_ = 0, subSocial_ = 0, subSettings_ = 0;
    int realmSel_ = -1;   // WoWVita: the Realm page's last touched rule (its help line)
    int realmPage_ = 0;
    void drawRealm();
    int chatChannel_ = 0, chatScroll_ = 0;
    // Wrapped chat rows, rebuilt only when the chat, a name/item answer, the
    // tab, the scroll, the font or the language changes — not every frame.
    struct ChatCacheLine { uint32_t color = 0; std::string text; uint32_t item = 0; };
    std::vector<ChatCacheLine> chatCache_;
    uint32_t chatCacheCount_ = 0xFFFFFFFFu, chatCacheNames_ = 0xFFFFFFFFu, chatCacheItems_ = 0xFFFFFFFFu;
    size_t chatCacheSize_ = 0;
    int chatCacheChannel_ = -1, chatCacheScroll_ = -1, chatCacheFont_ = -1, chatCacheLang_ = -1;
    bool phrases_ = false;
    int mapMode_ = 0, mapZoom_ = 1;   // mapMode_: 0 our zone, 1 our continent, 2 the world, 3 the picked zone / continent (mapPick*_)
    uint32_t mapPickMap_ = 0, mapPickArea_ = 0;   // 6.69: what a tap on the world / continent picture chose
    float mapCu_ = 0.5f, mapCv_ = 0.5f;           // the centre of the shown part (0..1 of the picture) once the stylus has moved it
    bool mapPanned_ = false;
    // what drawMap showed last (the tap and the drag read it): the picture, its window and where it is on the screen
    const W3dUiMap* mapShown_ = nullptr;
    float mapU0_ = 0, mapV0_ = 0, mapSpan_ = 1;
    int mapRectX_ = 0, mapRectY_ = 0, mapRectW_ = 1, mapRectH_ = 1;
    bool mapUnits_ = false, mapQuests_ = true;   // 6.63: the creatures' dots on the map (off), the followed quests' areas (on)
    int talentTree_ = 0, talentSel_ = -1;
    uint32_t skillSel_ = 0;          // 6.19: the selected skill line; skillFolded_: bit per category (5..11) folded away
    uint32_t skillFolded_ = 0;
    // 6.38: the profession window - the chosen skill line and recipe, the pieces still to make, the item picker of an enchant
    int craftChipOff_ = 0;   // the first profession chip shown (more than five professions: arrows)
    uint32_t craftSkill_ = 0, craftSel_ = 0, craftCastMs_ = 0, craftLastMs_ = 0;
    int craftLeft_ = 0;
    bool craftPick_ = false;
    bool craftHaveMats_ = false;   // 6.90: only the recipes whose reagents (and tools) are in the bags
    int socialSel_ = -1;
    // confirmation dialog
    std::string confirmText_;
    Act confirmAct_ = Act::ClosePanel;
    uint64_t wipeAsked_ = 0;   // WoWVita: the trainer whose talent reset we already asked about
    int confirmArg_ = 0;
    uint64_t confirmKey_ = 0;      // the target the question was asked about (or its text's fingerprint)
    bool confirmBound_ = false;    // confirmKey_ names a live target Yes must re-check, not just the text
    uint32_t updateCount_ = 0;     // update() calls so far: a question's arrival frame is its own
    uint32_t confirmBorn_ = 0;     // the updateCount_ the open question arrived in (Square/Circle that frame answer nothing)
    Panel confirmReturn_ = Panel::Tabs;
    bool confirmed_ = false;           // doAction runs the confirmed action (no second question)
    // touch: the button under the finger, long press, drag
    struct Press {
        bool active = false, moved = false, longFired = false, onButton = false, scrolling = false, inScroll = false;
        bool cancelled = false;   // Circle / a page change cancelled this press: dead until the finger lifts (no drag restart, no tap on release)
        int x0 = 0, y0 = 0, x = 0, y = 0;
        uint32_t startMs = 0;
        uint64_t sig = 0;   // pageSignature at press-down: a page change mid-press cancels the tap
        Button button{};
    } press_;
    struct Drag {
        bool active = false;
        uint8_t kind = 0;              // 1 spell, 2 item
        uint32_t id = 0;
        int x = 0, y = 0, hoverSlot = -1;
    } drag_;
    std::vector<Button> pickerCells_;   // the assignment window's cells (arg = hotbar slot, or 100 + companion slot)
    // windows of stage 6
    int bankSel_ = -1, bankMode_ = 0, bankBagSel_ = -1;   // bankBagSel_: a bank bag slot picked to take the bag out
    int taxiSel_ = -1;
    int mailSel_ = -1, mailView_ = 0;  // 0 list, 1 one letter, 2 compose
    std::string mailTo_, mailSubject_, mailBody_;
    uint32_t mailMoney_ = 0;
    int mailItem_ = -1;                // index into sellable() to attach
    int auctionMode_ = 0, auctionSel_ = -1, auctionSellItem_ = -1;
    std::string auctionQuery_;
    uint32_t auctionBid_ = 0, auctionBuyout_ = 0;
    int auctionHours_ = 1;             // 0 2h, 1 8h, 2 24h
    int auctionCat_ = 0, auctionSub_ = 0;   // browse filters: the item category and its type (0 = all; game_ui_windows.cpp kAhCats)
    void auctionCycle(w3n::GameSession& g, int which, int dir, uint32_t nowMs);   // which: 0 category, 1 type, 2 rarity, 3 order
    int tradeSel_ = -1;
    int petSel_ = -1;                  // UI stage 13: the selected entry in the pet window (PetCmdId, 100000 + spell)
    int feedSel_ = -1;                 // the food picked in the feed list (index into petFoodCandidates())
    std::vector<uint64_t> petFeedShown_;   // 7.19: the food guids as the list was last drawn (the item queries fill in
                                           // while it is open, so an index alone could point at another row)
    bool petFeedList_ = false;         // the pet window shows the food list
    int stableSel_ = -1;               // the stabled pet picked (slot)
    uint64_t windowNpc_ = 0;           // the NPC / object of the open stage-6 window (reset when it changes)
    uint64_t inspect_ = 0;             // UI stage 9: the player Panel::Inspect shows
    static constexpr int kTop = 20, kTabY = 196, kTabH = 44, kContentH = kTabY - kTop;
};

// 6.46: true once after the player typed /gputest in the chat (the GPU test in main.cpp)
bool gameUiTakeGpuTest();
// .clearhud is local-only: hide every top-screen overlay until Select restores it.
bool gameUiHandleLocalCommand(const std::string& text);
bool gameUiTakeClearHud();
