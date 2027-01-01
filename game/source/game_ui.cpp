// game_ui.cpp — the game logic behind the touch screen and the controller: windows by priority, touch (tap on
// release, long press, drag), automatic tabs, confirmations, and every action a button or pad intent stands for.
// Drawing: game_ui_widgets.cpp (frame, header, tab bar, widgets), game_ui_tabs.cpp, game_ui_windows.cpp.
#include "perflog.hpp"
#include <cstdio>
#include <cmath>
#include <ctime>
#include "game_ui.hpp"
#include "keyboard_layout.hpp"   // kPickerLangCount (ptBR is index 5)
#include "spellbook_filter.hpp"
#include "ui_render.hpp"

// 6.46: "/gputest" typed in the chat (main.cpp asks with gameUiTakeGpuTest)
static bool g_gpuTestAsk = false;
static bool g_clearHudAsk = false;
bool gameUiTakeGpuTest() { const bool r = g_gpuTestAsk; g_gpuTestAsk = false; return r; }
bool gameUiTakeClearHud() { const bool r = g_clearHudAsk; g_clearHudAsk = false; return r; }
bool gameUiHandleLocalCommand(const std::string& text) {
    if (text != ".clearhud") return false;
    g_clearHudAsk = true;
    return true;
}

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "text.hpp"
#include "ui_style.hpp"
#include "offline/offline_options.hpp"
#include "../../common/save_paths.h"

bool g_unstuckRequest = false;   // WoWVita: the Setup's Unstuck (main.cpp reads it)
bool g_unstuckHome = false;      // WoWVita: /unstuck home - the hearthstone at once, cooldown ignored offline (main.cpp)

using ui::tr;

namespace {

float dist3(const float a[3], const float b[3]) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

bool lootableOrNpc(const w3n::WorldObject& o) {
    if (o.type != w3n::ObjType::Unit) return false;
    if (o.dead()) return (o.field(w3n::UF::UNIT_DYNAMIC_FLAGS) & 1) != 0;
    return o.field(w3n::UF::UNIT_NPC_FLAGS) != 0;
}

// The one language switch (Settings > Interface): the interface table switches at
// once, and when that language's converted data is installed it is also saved as the
// converted-data language for the next start (texts/interface packs load at startup;
// the login announcement follows the picked language's glue.txt then). A language
// that is not converted is UI-only: setChosenLanguage refuses it, the saved
// converted-data pick is left alone, and the settings row says so.
// True when the language's converted data is installed but saving the pick failed
// (a UI-only pick is refused on purpose and is not a failure).
bool applyLanguageChoice(int lang) {
    ui::setLanguage(lang);
    const std::string locale = ui::languageCode(lang);
    bool installed = false;
    for (const std::string& l : datapaths::installedLanguages()) installed |= l == locale;
    return installed && !datapaths::setChosenLanguage(locale);
}

const char* kPhrasesEn[] = {"Hello!", "Thanks!", "Need help?", "Ready.", "Wait a moment.", "Follow me.", "Good game!", "Bye!"};
const char* kPhrasesRu[] = {"Привет!", "Спасибо!", "Нужна помощь?", "Готов.", "Подожди минутку.", "Иди за мной.", "Хорошая игра!", "Пока!"};

}  // namespace

const char* gameUiPhrase(int i) { return ui::tr(kPhrasesEn[i & 7], kPhrasesRu[i & 7]); }

bool GameUi::backButtonUp(const w3n::GameSession& g) const {
    if (focusSigInit_ && pageSignature(g, false, true, true) != backSig_) return false;   // stale draw (identity or view moved): its back button is gone
    for (const Button& b : buttons_)
        if (b.back && hit(b.cx(), b.cy()) == &b) return true;
    return false;
}

void GameUi::reset() {
    rows_.clear();
    buttons_.clear();
    list_.clear();
    lastChat_ = 0;
    dirty_ = true;
    tab_ = Tab::Map;
    pinned_ = false;
    wasInCombat_ = false;
    autoTabPending_ = -1; deathPending_ = false;
    open_ = Panel::Tabs;
    selected_ = page_ = 0;
    selTapped_ = false;
    bindArmed_ = false;
    bindTier_ = 1;
    shownCompSet_ = 0; shownSection_ = 0;
    useOnPick_ = false; useOnSpell_ = 0;
    aim_ = lastHostile_ = 0;
    vendorMode_ = 0; vendorSel_ = -1; vendorPage_ = 0; vendorNpc_ = 0;
    trainerSel_ = -1;
    questScroll_ = 0; rewardPick_ = -1; questKey_ = 0;
    logView_ = 0; logSel_ = 0; watch_.clear(); watchLoaded_ = false; watchReadyMs_ = watchEmptyMs_ = 0; watchGuid_ = 0; logIds_.clear();
    subBags_ = subSpells_ = subSocial_ = subSettings_ = 0;
    chatChannel_ = chatScroll_ = 0;
    phrases_ = false;
    mapMode_ = 0; mapZoom_ = 1; mapPanned_ = false; mapPickMap_ = mapPickArea_ = 0; mapUnits_ = false; mapQuests_ = true;
    talentTree_ = 0; talentSel_ = -1; socialSel_ = -1;
    compGearGuid_ = 0; compGearSlot_ = -1;
    press_ = Press();
    drag_ = Drag();
    bankSel_ = -1; bankMode_ = 0; bankBagSel_ = -1; taxiSel_ = -1; mailSel_ = -1; mailView_ = 0;
    mailTo_.clear(); mailSubject_.clear(); mailBody_.clear(); mailMoney_ = 0; mailItem_ = -1;
    auctionMode_ = 0; auctionSel_ = -1; auctionSellItem_ = -1; auctionQuery_.clear(); auctionBid_ = auctionBuyout_ = 0;
    tradeSel_ = -1;
    windowNpc_ = 0;
    kb_ = Kb();
    kbReturn_ = Panel::Tabs;
    chatDest_ = "s";
    // Relog: nothing of the last character's page follows - focus, pickers, selections,
    // sub-pages and overlays all start where a fresh login starts.
    focusOn_ = focusStale_ = false; focusX_ = focusY_ = 0; ++focusGen_; focusSigInit_ = false;
    pickerCells_.clear(); place_ = Place(); card_ = false;
    compPage_ = compFilter_ = compClass_ = compRole_ = 0; compSpec_ = -1;
    compGearView_ = compGearScroll_ = 0; compGearSel_ = -1; compPickArg_ = -1;
    compPickInBag_ = compPickHeirloom_ = compGearReturn_ = compGiveOpen_ = false;
    compGiveSel_ = -1; compGivePage_ = 0; compGiveQty_ = 1; lootPick_ = -1; lootAsked_ = 0;
    companionSent_.clear(); companionMenuReported_ = false; compChangeBag_ = false;
    lookDraft_.fill(0); lookSlot_ = lookPreset_ = lookPage_ = 0; lookTarget_ = 0; wardrobeSeen_ = 0;
    bookLine_ = 0; bookPage_ = 0; lastDrawMs_ = 0;
    autoApplying_ = false; deathKey_ = 0; splitOpen_ = moveOpen_ = false; splitCount_ = 1;
    shownSet_ = 0; bindWhat_ = ActionSlot(); useOnFrom_ = w3n::InvItem();
    itemTipScroll_ = 0; infoEntry_ = infoSpell_ = 0; infoItem_ = w3n::InvItem();
    infoReturn_ = confirmReturn_ = Panel::Tabs; buffSel_ = 0; trainerAll_ = false;
    compassQuest_ = 0; hint_.clear(); hintMs_ = 0; bagFilter_ = -1;
    realmSel_ = -1; realmPage_ = 0; chatCache_.clear(); chatCacheCount_ = chatCacheNames_ = chatCacheItems_ = 0xFFFFFFFFu;
    chatCacheSize_ = 0; chatCacheChannel_ = chatCacheScroll_ = chatCacheFont_ = chatCacheLang_ = -1;
    mapCu_ = mapCv_ = 0.5f; mapShown_ = nullptr; mapUnits_ = false; mapQuests_ = true;
    skillSel_ = 0; skillFolded_ = 0; craftChipOff_ = 0; craftSkill_ = craftSel_ = 0;
    craftCastMs_ = craftLastMs_ = 0; craftLeft_ = 0; craftPick_ = craftHaveMats_ = false;
    confirmText_.clear(); confirmAct_ = Act::ClosePanel; confirmArg_ = 0; confirmed_ = false; wipeAsked_ = 0;
    confirmKey_ = 0; confirmBound_ = false; confirmBorn_ = 0;
    qsOn_ = false; qsAcc_ = 0; auctionHours_ = 1; auctionCat_ = auctionSub_ = 0;
    petSel_ = feedSel_ = stableSel_ = -1; petFeedList_ = false; petFeedShown_.clear();
    inspect_ = 0; gamePage_ = true;
    phrasePage_ = 0; clicked_ = false; soundTab_ = soundPanel_ = 0xFF; soundTarget_ = 0; soundLevel_ = 0;
    compResizeAvailable_ = false; qsX_ = qsY_ = qsW_ = qsH_ = 0;
    mapU0_ = mapV0_ = 0; mapSpan_ = 1; mapRectX_ = mapRectY_ = 0; mapRectW_ = mapRectH_ = 1;
    qareas_.clear(); barsView_ = nullptr; gameSess_ = nullptr; focusSig_ = 0; drawnPanel_ = Panel::Tabs;
    weaponIcon_[0] = weaponIcon_[1] = ui::Image();
    for (uint64_t& v : lootSingle_) v = 0;
}

GameUi::Panel GameUi::panel(const w3n::GameSession& g) const {
    if (g.book.open && !kb_.on) return Panel::Book;   // WoWVita: what is being read, over the rest until closed
    // 6.82: the death page is the Combat tab's content; the other tabs work as always (it used to cover the whole screen)
    if (tab_ == Tab::Combat && (g.life() != w3n::Life::Alive || g.resurrectOffer.active || g.spiritHealerConfirm)) return Panel::Death;
    if (kb_.on) return Panel::Keyboard;
    if (open_ == Panel::Confirm) return Panel::Confirm;
    if (!g.groupInviteFrom.empty() || !g.guildInviteFrom.empty() || g.duel.challenged || g.duel.asked) return Panel::Invite;
    if (!g.lootRolls.empty()) return Panel::Roll;   // 6.88: a group loot roll waits for our choice (touch only: a key could roll by mistake)
    if (g.trade.phase != w3n::TradeState::Phase::None) return Panel::Trade;
    if (g.lootWindow.open) return Panel::Loot;
    if (open_ == Panel::ItemInfo || open_ == Panel::SpellInfo) return open_;   // a tooltip over any window
    if (g.questDialog.open()) return Panel::Quest;
    if (g.vendor.open) return Panel::Vendor;
    if (g.trainer.open) return Panel::Trainer;
    if (g.binderConfirm) return Panel::Binder;
    if (g.bank.open) return Panel::Bank;
    if (g.taxi.open || g.dbgPlaces.open) return Panel::Taxi;
    if (g.stable.open) return Panel::Stable;
    if (g.mail.open) return Panel::Mail;
    if (g.auction.open) return Panel::Auction;
    if (g.wardrobe.npc) return Panel::Wardrobe;
    if (g.gossip.open) return Panel::Gossip;
    return open_ == Panel::Settings ? Panel::Tabs : open_;
}

std::vector<GameUi::Tab> GameUi::tabOrder() const {
    return {Tab::Combat, Tab::Map, Tab::Bags, Tab::Spells, Tab::Quests, Tab::Chat, Tab::Social, Tab::Settings};
}

void GameUi::setTab(Tab t) {
    if (compPage_ == 4) compPage_ = 0; // wardrobe must be reopened by its NPC
    if (!autoApplying_) { autoTabPending_ = -1; deathPending_ = false; }   // a manual turn wins over a pending automatic one
    if (t != tab_) {
        if (press_.active) press_.cancelled = true;   // the finger's button is on the old tab
        ++focusGen_;
        selected_ = page_ = 0;
        selTapped_ = false;
        chatScroll_ = 0;
        phrases_ = false;
        socialSel_ = -1;
        moveOpen_ = false;
        splitOpen_ = false;
        bindArmed_ = false;   // 6.57g: a "Bind" begun in the bags must not stay over the next tab (its item's name on the crafting window)
        useOnPick_ = false; useOnSpell_ = 0;
        craftPick_ = false; lootPick_ = -1; compGiveOpen_ = false; petFeedList_ = false;   // no picker residue on the next visit
        drag_ = Drag();
        if (focusOn_) focusStale_ = true;   // the old spot is some other button on the new tab
    }
    if (t == Tab::Gear) { tab_ = Tab::Bags; subBags_ = 1; }
    else {
        if (t == Tab::Bags && tab_ != Tab::Bags) subBags_ = 0;
        tab_ = t;
    }
    if (open_ == Panel::Menu || open_ == Panel::Context || open_ == Panel::Buffs || open_ == Panel::Pet) open_ = Panel::Tabs;
    dirty_ = true;
}

void GameUi::deathTab(w3n::GameSession& g, const Input& in) {
    const uint8_t key = (uint8_t)((g.life() == w3n::Life::Dead ? 1 : 0) | (g.resurrectOffer.active ? 2 : 0) | (g.spiritHealerConfirm ? 4 : 0));
    const uint8_t fresh = (uint8_t)(key & ~deathKey_);
    deathKey_ = key;
    if (!key || (in.cfg && !in.cfg->autoTabs)) deathPending_ = false;   // alive again, or Auto tabs off is a preference, not a block: nothing pending
    else if (fresh) deathPending_ = true;
    // a death, an offer, a question: where they are answered. The pin blocks it, but the
    // edge is not eaten: unpinning while still dead still lands on the death page. Auto
    // tabs off is a preference, not a block: turning it on later does not retro-fire.
    // ...but never under another panel (vendor, keyboard, a roll...) or over a bind/drag/
    // card/ground spell: setTab would cancel those unseen. The switch stays pending and
    // lands when the way is clear (a manual turn still wins and clears it).
    if (deathPending_ && !pinned_ && !(in.cfg && !in.cfg->autoTabs) && !cancelPending() && !substateOpen() &&
        (panel(g) == Panel::Tabs || panel(g) == Panel::Death)) {
        deathPending_ = false;
        if (tab_ != Tab::Combat) { autoApplying_ = true; setTab(Tab::Combat); autoApplying_ = false; }
    }
}

void GameUi::autoTabs(w3n::GameSession& g, const Input& in) {
    if (!g.wipeNpc) wipeAsked_ = 0;
    else if (g.wipeNpc != wipeAsked_ && open_ != Panel::Confirm && !kb_.on) {   // under the keyboard it would be asked unseen and latched: wait, unlatched
        wipeAsked_ = g.wipeNpc;   // WoWVita: the class trainer's talent reset waits for a yes (online)
        confirm(std::string(tr("Reset all talents for ", "Сбросить таланты за ")) + w3n::moneyText(g.wipeCost) + "?", Act::TalentWipe, 0,
                confirmTargetKey(g, Act::TalentWipe, 0));
    }
    const bool combat = g.inCombat();
    if (combat != wasInCombat_) {
        wasInCombat_ = combat;
        // the edge is remembered, not eaten, when the way is blocked (pinned, Auto tabs
        // off, an NPC window up): when it clears, the tab the edge wanted is applied,
        // unless a manual turn in between already chose (setTab clears the pending switch)
        if (combat && tab_ != Tab::Combat) autoTabPending_ = (int)Tab::Combat;
        else if (!combat && tab_ == Tab::Combat) autoTabPending_ = (int)Tab::Map;
        else autoTabPending_ = -1;
    }
    if (in.cfg && !in.cfg->autoTabs) autoTabPending_ = -1;   // off is a preference: turning it on later does not retro-fire an old edge
    if (autoTabPending_ >= 0 && !pinned_ && panel(g) == Panel::Tabs && !cancelPending() && !substateOpen()) {
        const Tab want = (Tab)autoTabPending_;
        autoTabPending_ = -1;
        if (want != tab_) { autoApplying_ = true; setTab(want); autoApplying_ = false; }
    }
}

namespace {
// One folded identity from the numbers that name a confirm's target: never 0, and
// never a bare small id another act could share.
uint64_t confirmFold(uint64_t seed, uint64_t v) {
    uint64_t h = seed ^ 0x9e3779b97f4a7c15ull;
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h | (1ull << 63);
}
}  // namespace

uint64_t GameUi::confirmTargetKey(const w3n::GameSession& g, Act act, int arg) const {
    const uint64_t seed = (uint64_t)act + 256ull * (uint64_t)(arg + 2);
    auto key2 = [&](uint64_t a, uint64_t b) { return confirmFold(confirmFold(seed, a), b); };
    switch (act) {
        case Act::AuctionBid: case Act::AuctionBuyout: {
            if (auctionSel_ < 0 || auctionSel_ >= (int)g.auction.results.size()) return key2(0, 0);
            const w3n::AuctionItem& a = g.auction.results[auctionSel_];
            return key2(a.id, act == Act::AuctionBuyout ? a.buyout : a.nextBid());
        }
        case Act::AuctionCancel:
            return arg >= 0 && arg < (int)g.auction.owned.size()
                       ? confirmFold(key2(g.auction.owned[arg].id, g.auction.owned[arg].item), g.auction.owned[arg].count)
                       : key2(0, 0);
        case Act::FriendRemove:
            return arg >= 0 && arg < (int)g.friends.size() ? key2(g.friends[arg].guid, 0) : key2(0, 0);
        case Act::MailDelete: {
            if (mailSel_ < 0 || mailSel_ >= (int)g.mail.mails.size()) return key2(0, 0);
            const w3n::MailEntry& m = g.mail.mails[mailSel_];
            return confirmFold(key2(m.id, m.item), (uint64_t)m.money << 32 | m.itemCount);
        }
        case Act::BankBuySlot: return confirmFold(key2((uint64_t)g.bankBagSlots() + 1, g.bank.npc), g.bankBagSlotPrice());
        case Act::StableBuy: return confirmFold(key2((uint64_t)g.stable.slots + 1, g.stable.npc), g.stableSlotPrice());
        case Act::VendorRepair:   // this smith, this quoted price, this purse: Yes re-checks all three
            return confirmFold(key2(g.vendor.npc, (uint64_t)(g.repairAllCost() + 1)), g.money());
        case Act::Destroy: {
            const std::vector<w3n::InvItem> items = listed(g);
            if (selected_ < 0 || selected_ >= (int)items.size()) return key2(0, 0);
            const w3n::InvItem& it = items[selected_];
            return confirmFold(key2(it.guid, it.entry), it.count);
        }
        case Act::VendorSell: {
            const std::vector<w3n::InvItem> items = sellable(g);
            if (vendorSel_ < 0 || vendorSel_ >= (int)items.size()) return key2(0, 0);
            const w3n::InvItem& it = items[vendorSel_];
            return confirmFold(key2(it.guid, it.entry), g.sellValue(it));
        }
        case Act::VendorSellJunk: {
            uint64_t h = seed;
            for (const w3n::InvItem& it : sellable(g)) {
                const w3n::ItemInfo* ji = g.itemInfoIfKnown(it.entry);
                if (ji && !ji->missing && ji->quality == 0 && g.sellValue(it))
                    h = confirmFold(confirmFold(h, it.guid), g.sellValue(it));
            }
            return h | (1ull << 63);
        }
        case Act::VendorCompPay: {
            auto quote = [&](uint64_t guid) -> uint64_t {
                for (const auto& q : g.companionRepairQuotes) if (q.first == guid) return q.second;
                return 0;
            };
            if (arg == -1) {
                uint64_t h = key2(0, quote(0));
                for (const auto& m : g.party.members) h = confirmFold(h, m.guid);
                return h;
            }
            return arg >= 0 && arg < (int)g.party.members.size()
                       ? key2(g.party.members[arg].guid, quote(g.party.members[arg].guid)) : key2(0, 0);
        }
        case Act::TalentWipe: return key2(g.wipeNpc, g.wipeCost);
        case Act::SkillAbandon: return key2(skillSel_, 0);
        case Act::LogAbandon: {
            const std::vector<w3n::QuestLogEntry> log = g.questLog();
            return logSel_ >= 0 && logSel_ < (int)log.size() ? key2(log[logSel_].id, log[logSel_].slot) : key2(0, 0);
        }
        case Act::PetDismiss: return key2(g.pet.guid, g.petCanAbandon() ? 1 : 0);
        case Act::GroupLeave: return key2(g.guild.id, (uint64_t)subSocial_);
        default: return 0;   // no target beyond the question itself (quit, reset, ...)
    }
}

void GameUi::confirm(const std::string& question, Act act, int arg, uint64_t key) {
    if (press_.active) press_.cancelled = true;   // the finger that asked must not answer on release
    confirmText_ = question;
    confirmAct_ = act;
    confirmArg_ = arg;
    // Bound to its target: the caller's key (confirmTargetKey) when it has one, else
    // the question's own fingerprint - either way another question under this panel
    // is another identity, and a queued Yes/No for the old one drops.
    confirmBound_ = key != 0;
    confirmKey_ = key;
    if (!confirmKey_) {
        uint64_t h = confirmFold((uint64_t)act, (uint64_t)(arg + 2));
        for (unsigned char c : question) h = confirmFold(h, c);
        confirmKey_ = h;
    }
    confirmBorn_ = updateCount_;   // Square/Circle this same update answer nothing unseen
    if (open_ != Panel::Confirm) confirmReturn_ = open_;
    open_ = Panel::Confirm;
    dirty_ = true;
}

std::vector<w3n::InvItem> GameUi::listed(const w3n::GameSession& g) const {
    std::vector<w3n::InvItem> out;
    const bool gear = tab_ == Tab::Gear || (tab_ == Tab::Bags && subBags_ == 1);
    if (!gear && bagFilter_ == 5) return g.keyringItems();   // the keyring: its own list
    for (const w3n::InvItem& it : g.inventory()) {
        bool eq = it.bag == w3n::kBagSelf && it.slot < w3n::kSlotBackpackFirst;   // equipped + the bags themselves
        if (gear != eq) continue;
        if (!gear && bagFilter_ >= 0) {   // 6.95: one bag only
            const int home = it.bag == w3n::kBagSelf ? 0 : it.bag - (w3n::kSlotBagFirst - 1);
            if (home != bagFilter_) continue;
        }
        out.push_back(it);
    }
    return out;
}

// "All", "Pack", or the kind of the bag in that slot: Bag, Quiver, Ammo, Soul, Leather, Herb, Enchant, Engineer
std::string GameUi::bagLabel(const w3n::GameSession& g, int f) const {
    if (f < 0) return tr("All bags", "Все сумки");
    if (f == 0) return tr("Backpack", "Рюкзак");
    if (f == 5) return tr("Keyring", "Ключи");
    for (const w3n::InvItem& it : g.inventory()) {
        if (it.bag != w3n::kBagSelf || it.slot != w3n::kSlotBagFirst + f - 1) continue;
        const w3n::ItemInfo* info = g.itemInfoIfKnown(it.entry);
        const uint32_t sub = info && info->cls == 1 ? info->subclass : 0;
        switch (sub) {
            case 1: return tr("Quiver", "Колчан");
            case 2: return tr("Ammo pouch", "Подсумок");
            case 3: return tr("Soul bag", "Сумка душ");
            case 4: return tr("Leatherwork", "Кожевник.");
            case 6: return tr("Herb bag", "Травы");
            case 7: return tr("Enchanting", "Зачарован.");
            case 8: return tr("Engineering", "Инженер.");
            case 9: return tr("Keyring", "Ключи");
            default: return std::string(tr("Bag", "Сумка")) + " " + std::to_string(f);
        }
    }
    return std::string(tr("Bag", "Сумка")) + " " + std::to_string(f);
}

void GameUi::cycleBagFilter(const w3n::GameSession& g) {
    for (int n = 0; n < 7; ++n) {
        bagFilter_ = bagFilter_ >= 5 ? -1 : bagFilter_ + 1;
        if (bagFilter_ <= 0 || bagFilter_ == 5) break;
        bool have = false;
        for (const w3n::InvItem& it : g.inventory()) have = have || (it.bag == w3n::kBagSelf && it.slot == w3n::kSlotBagFirst + bagFilter_ - 1);
        if (have) break;
    }
    selected_ = page_ = 0;
}

std::vector<w3n::InvItem> GameUi::sellable(const w3n::GameSession& g) const {
    std::vector<w3n::InvItem> out;
    for (const w3n::InvItem& it : g.inventory())
        if (!(it.bag == w3n::kBagSelf && it.slot < w3n::kSlotBackpackFirst)) out.push_back(it);   // bags' contents only
    return out;
}

std::vector<uint32_t> GameUi::bookSpells(const w3n::GameSession& g, bool showAllRanks) const {
    std::vector<uint32_t> out{w3n::kSpellAttack};
    // 6.95: spells without an icon are internal (triggers, effects, ranks the game never shows): hidden, except those drawn
    // with the weapon in hand; only judged when the pack has the icons at all
    const bool judge = ui::assets().iconCount() > 0;
    for (uint32_t s : g.spells)
        if (g.spellNames.known(s) && s != w3n::kSpellAttack && !g.spellNames.hidden(s) &&
            (!judge || ui::assets().spellIcon(s).ok() || w3n::weaponSwingSpell(g.spellNames, s) ||
             (g.spellNames.combat(s) & w3n::SpellNames::kCombatRanged)))
            out.push_back(s);
    std::sort(out.begin() + 1, out.end(), [&](uint32_t a, uint32_t b) {
        std::string na = g.spellNames.name(a), nb = g.spellNames.name(b);
        if (na != nb) return na < nb;
        // by rank number, not rank text: "Rank 10" sorts before "Rank 2" as text
        const int ra = spellbook::rankNumber(g.spellNames.rank(a)), rb = spellbook::rankNumber(g.spellNames.rank(b));
        return ra != rb ? ra < rb : a < b;
    });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    // #175: crafting recipes belong to the Crafting tab, not the Book; and with "All ranks" off each
    // spell keeps only its highest known rank. A spell is a recipe exactly when the Crafting tab
    // lists it (recipes.txt), so Disenchant and the profession openers stay here.
    std::vector<spellbook::Entry> entries;
    entries.reserve(out.size());
    for (uint32_t s : out) {
        spellbook::Entry e;
        e.id = s;
        e.name = g.spellNames.name(s);
        e.rank = spellbook::rankNumber(g.spellNames.rank(s));
        e.passive = g.spellNames.passive(s);
        e.recipe = g.recipes.find(s) != nullptr;
        e.pinned = s == w3n::kSpellAttack;
        entries.push_back(e);
    }
    return spellbook::filter(entries, showAllRanks);
}

// ------------------------------------------------------------------ targeting helpers
uint64_t GameUi::cycleUnits(const w3n::GameSession& g, const Input& in, bool enemies, int dir) const {
    struct C { float key; uint64_t guid; };
    std::vector<C> c;
    for (auto& [guid, o] : g.objects.all()) {
        if (o.self || !o.hasPos || !o.isUnitLike() || o.dead()) continue;
        if (enemies != g.enemyLike(o)) continue;
        float p[3];
        o.positionAt(in.nowMs, p);
        float d = dist3(p, in.pos);
        if (d > 40.0f) continue;
        c.push_back({d, guid});   // by distance only: an order that turns with the camera / our facing re-sorted the list under every press
    }
    if (c.empty()) return 0;
    std::sort(c.begin(), c.end(), [](const C& a, const C& b) { return a.key != b.key ? a.key < b.key : a.guid < b.guid; });
    const int n = (int)c.size();
    for (int i = 0; i < n; ++i)
        if (c[i].guid == g.target()) return c[((i + (dir < 0 ? -1 : 1)) % n + n) % n].guid;
    return dir < 0 ? c[n - 1].guid : c[0].guid;
}

uint64_t GameUi::aimUnit(const w3n::GameSession& g, const Input& in, float yaw, bool enemies) const {
    uint64_t best = 0;
    float bestKey = 1e9f;
    for (auto& [guid, o] : g.objects.all()) {
        if (o.self || !o.hasPos || !o.isUnitLike() || o.dead()) continue;
        if (enemies != g.enemyLike(o)) continue;
        float p[3];
        o.positionAt(in.nowMs, p);
        float d = dist3(p, in.pos);
        if (d > 40.0f) continue;
        float a = fabsf(remainderf(atan2f(p[1] - in.pos[1], p[0] - in.pos[0]) - yaw, 6.2831853f));
        if (a > 0.6f) continue;   // ~35 degrees either side of where the stick points
        float key = a * 30.0f + d;
        if (key < bestKey) { bestKey = key; best = guid; }
    }
    return best;
}

void GameUi::faceTarget(const w3n::GameSession& g, const Input& in, Output& out) const {
    const w3n::WorldObject* t = g.objects.find(g.target());
    if (!t || !t->hasPos || t->self) return;
    float p[3];
    t->positionAt(in.nowMs, p);
    out.faceYaw = true;
    out.yaw = atan2f(p[1] - in.pos[1], p[0] - in.pos[0]);
}

// ------------------------------------------------------------------ actions
void GameUi::pressSpell(w3n::GameSession& g, uint32_t spell, const Input& in, Output& out) {
    if (g.life() != w3n::Life::Alive) { refuse(g, "You are dead", in.nowMs); return; }
    if (g.spellNames.ground(spell)) { beginPlace(g, in, spell, 0, out); return; }   // UI stage 10
    const w3n::WorldObject* t = g.objects.find(g.target());
    bool toggleOff = spell == w3n::kSpellAttack && g.attackWanted();
    // soft target: without a living target, the enemy in front (melee range for Attack, 30 yd for spells)
    const bool onSelf = g.castsOnSelf(spell);   // 7.11: a helpful spell with an enemy / nothing selected goes at us
    const bool corpse = g.corpseSpell(spell);   // 7.13: Cannibalize works on the corpse, do not replace it with an enemy
    if (!toggleOff && !g.spellNames.selfCast(spell) && !onSelf && !corpse && (!t || t->dead())) {   // (a selected self stays selected: a helpful spell without @friend data used to jump to the enemy ahead)
        uint64_t s = g.softEnemy(in.pos, in.yaw, spell == w3n::kSpellAttack ? 8.0f : 30.0f, 1.05f, in.nowMs);
        if (s) { g.setTarget(s, in.nowMs); t = g.objects.find(s); }
    }
    if (!toggleOff && !g.spellNames.selfCast(spell) && !onSelf && t && t->hasPos && !t->self && (!t->dead() || corpse))
        faceTarget(g, in, out);
    g.castSpell(spell, in.nowMs);
}

// ------------------------------------------------------------------ ground spells (UI stage 10)
// Like the console versions of WoW (and ConsolePort's reticle targeting): the spell does not go off at once - a ring
// shows where it will land, the C-Stick moves it (the way the camera looks), the same button again casts. The ring
// starts on the target when it is in range, else in front of us; it never leaves the spell's range.
void GameUi::beginPlace(w3n::GameSession& g, const Input& in, uint32_t spell, uint32_t item, Output& out) {
    const w3n::SpellNames::Ground* gr = g.spellNames.ground(spell);
    if (place_.on && place_.spell == spell && place_.item == item) { confirmPlace(g, in, out); return; }   // pressed again
    place_ = Place();
    place_.spell = spell;
    place_.item = item;
    place_.range = gr ? std::max(1.0f, gr->range) : 30.0f;
    place_.radius = gr ? std::max(1.0f, gr->radius) : 5.0f;
    place_.lastMs = in.nowMs;
    bool onTarget = false;
    if (const w3n::WorldObject* t = g.objects.find(g.target()); t && t->hasPos && !t->dead() && !t->self) {
        float p[3];
        t->positionAt(in.nowMs, p);
        if (dist3(p, in.pos) <= place_.range) { memcpy(place_.pos, p, sizeof p); onTarget = true; }
    }
    if (onTarget && in.cfg && in.cfg->groundCast == 1) { place_.on = true; confirmPlace(g, in, out); return; }   // "At target"
    if (!onTarget) {   // in front of us: as far as the camera looks, up to 10 yd (and the range)
        const float d = std::min(10.0f, place_.range * 0.8f);
        place_.pos[0] = in.pos[0] + cosf(in.camYaw) * d;
        place_.pos[1] = in.pos[1] + sinf(in.camYaw) * d;
        place_.pos[2] = in.pos[2];
        float z;
        if (in.groundAt && in.groundAt(place_.pos[0], place_.pos[1], in.pos[2] + 6.0f, &z)) place_.pos[2] = z;
    }
    place_.on = true;
    dirty_ = true;
}

void GameUi::updatePlace(w3n::GameSession& g, const Input& in, Output& out) {
    if (!place_.on) return;
    if (g.life() != w3n::Life::Alive) { place_.on = false; return; }
    const float dt = std::min(0.1f, (in.nowMs - place_.lastMs) / 1000.0f);
    place_.lastMs = in.nowMs;
    // the C-Stick moves the ring: up = away along the camera, right = to the camera's right; faster when far
    const float speed = 14.0f + 0.5f * place_.range;
    const float fx = cosf(in.camYaw), fy = sinf(in.camYaw);
    place_.pos[0] += (fx * in.stickY + fy * in.stickX) * speed * dt;
    place_.pos[1] += (fy * in.stickY - fx * in.stickX) * speed * dt;
    // within range of us (also when we walk away from it)
    const float dx = place_.pos[0] - in.pos[0], dy = place_.pos[1] - in.pos[1], d = sqrtf(dx * dx + dy * dy);
    const float maxD = std::max(0.5f, place_.range - 0.5f);
    if (d > maxD) { place_.pos[0] = in.pos[0] + dx / d * maxD; place_.pos[1] = in.pos[1] + dy / d * maxD; }
    float z;
    if (in.groundAt && in.groundAt(place_.pos[0], place_.pos[1], std::max(place_.pos[2], in.pos[2]) + 6.0f, &z)) place_.pos[2] = z;
    out.placing = true;
    memcpy(out.placePos, place_.pos, sizeof place_.pos);
    out.placeRadius = place_.radius;
    out.placeName = place_.item ? g.itemName(place_.item) : g.spellNames.name(place_.spell);
}

void GameUi::confirmPlace(w3n::GameSession& g, const Input& in, Output& out) {
    if (!place_.on) return;
    place_.on = false;
    dirty_ = true;
    const float dx = place_.pos[0] - in.pos[0], dy = place_.pos[1] - in.pos[1];
    if (dx * dx + dy * dy > (place_.range + 1.0f) * (place_.range + 1.0f)) { g.error("Out of range", w3n::Vocal::OutOfRange, in.nowMs); return; }
    if (dx * dx + dy * dy > 1.0f) { out.faceYaw = true; out.yaw = atan2f(dy, dx); }   // face where it goes
    if (place_.item) {
        w3n::InvItem it;
        if (barsView_ && barsView_->findItem(g, place_.item, &it)) g.useItemAt(it, place_.pos, in.nowMs);
        else refuse(g, "None left: " + g.itemName(place_.item), in.nowMs);
    } else {
        g.castSpellAt(place_.spell, place_.pos, in.nowMs);
    }
}

// An item that works on a target (quest items): turn to the selected unit first, as for a spell. Without a target it is
// sent as before (the server answers with its own error); never blocked here: a self spell we do not recognise must work.
void GameUi::useItemFaced(w3n::GameSession& g, const w3n::InvItem& it, const Input& in, Output& out) {
    // 7.16: an item applied to another item always asks which one (the Bags page lists the items its spell fits)
    if (g.itemOnItemSpell(it.entry)) {
        if (g.itemOnItemTargets(it).empty()) {
            refuse(g, tr("No item to use this on.", "Не на что применить."), in.nowMs);
            return;
        }
        setTab(Tab::Bags);
        subBags_ = 0;
        useOnFrom_ = it;
        useOnPick_ = true; useOnSpell_ = 0;
        page_ = 0;
        dirty_ = true;
        return;
    }
    if (g.itemTargetSpell(it.entry)) {
        const w3n::WorldObject* t = g.objects.find(g.target());
        if (t && !t->self && t->hasPos && (t->type == w3n::ObjType::Unit || t->type == w3n::ObjType::Player)) faceTarget(g, in, out);
    }
    g.useItem(it, in.nowMs);
}

// WoWVita: the hotkey tiers of the assignment window (1 L1/R1 gold, 2 L2/R2 purple, 3 L3/R3 cyan).
// A rear tier is bindable only while its section is switched on (Settings > Controls > Back touch);
// with the rear touchpad as the L1/R1 source (l2r2 == 1) or on the Old 3DS scheme there are no rear
// sections at all (pad.cpp rearOn), so their tabs stay greyed.
bool GameUi::tierEnabled(const Input& in, int tier) const {
    if (tier == 1) return true;
    if (!in.cfg || !in.compKeys || in.cfg->scheme == PadScheme::Old3DS || in.cfg->l2r2 == 1) return false;
    return tier == 2 ? in.cfg->companionKeys : tier == 3 ? in.cfg->l3r3Keys : false;
}

// WoWVita: arm the assignment window for 'what' (a spell / item / pet action / order / emote, or
// Empty to clear). The window opens on the active section's tier when one is held, else on the tier
// last picked in it (sticky, so binding a row of spells to L2/R2 takes no re-picking); a tier whose
// section has since been switched off falls back to the gold tier. Its tabs switch tiers from there,
// so no section has to stay held while choosing.
void GameUi::armBind(const Input& in, ActionSlot what) {
    bindArmed_ = true;
    bindWhat_ = what;
    if (in.pad && in.pad->compSet) bindTier_ = rearSetSection(in.pad->compSet);
    else if (in.pad && in.pad->set) bindTier_ = 1;
    if (!tierEnabled(in, bindTier_)) bindTier_ = 1;
    dirty_ = true;
}

namespace {
// An armed/dragged action as a rear section's key (Empty clears). Orders/emotes keep their cmd form.
CompanionKey compKeyOf(const ActionSlot& a) {
    CompanionKey k;
    if (a.type == ActionSlot::Order || a.type == ActionSlot::Emote) {
        k.cmd = (int8_t)(a.type == ActionSlot::Order ? (a.id & 0xFF) : kCompCmdCount + (int)a.id);
        k.filter = (uint8_t)(a.id >> 8);
    } else {
        k.kind = a.type;
        k.id = a.id;
    }
    return k;
}
}  // namespace

// WoWVita: a rear tier's cell tapped in the assignment window: bind (or clear) there, like a gold cell.
void GameUi::bindCompCell(w3n::GameSession& g, const Input& in, int slot, Output& out) {
    if (!bindArmed_ || !in.compKeys || slot < 0 || slot >= kCompKeySlots) return;
    const std::string where = std::string(companionSetName(slot / kCompKeyButtons + 1)) + "+" + padButtonGlyph(slot % kCompKeyButtons);
    const std::string what = actionName(g, bindWhat_);
    in.compKeys->bind(slot, compKeyOf(bindWhat_));
    bindArmed_ = false;
    out.compKeysChanged = true;
    hint(in.compKeys->at(slot).empty() ? tr("Cleared ", "Очищено: ") + where
                                       : what + tr(" bound to ", " назначено на ") + where, in.nowMs);
    dirty_ = true;
}

// WoWVita: a button press while the assignment window is up binds on the tier the window shows.
// A press from another tier (a bare D-pad press while L3/R3 is picked, a rear key while gold is
// picked) first moves the window to that tier instead of binding where the player is not looking;
// pressing again binds. Holding a section already moves the window (updateInner), so the usual
// hold-and-press flow never meets this.
bool GameUi::bindTierGuard(const Input& in, int pressedTier) {
    if (bindTier_ == pressedTier) return true;
    if (tierEnabled(in, pressedTier)) bindTier_ = pressedTier;
    hint(tr("Tap a cell or press the button", "Нажмите ячейку или кнопку"), in.nowMs);
    dirty_ = true;
    return false;
}

void GameUi::useSlot(w3n::GameSession& g, const Input& in, int slot, Output& out) {
    if (!in.bars || slot < 0 || slot >= kPadSlots) return;
    if (slot >= 4 && slot < 8) {   // set 0 face buttons: the fixed actions
        if (bindArmed_) { refuse(g, tr("That button is fixed: pick another", "Эта кнопка занята: выберите другую"), in.nowMs); return; }
        if (slot == 4) open_ = open_ == Panel::Context ? Panel::Tabs : Panel::Context;
        else if (slot == 5) cancelAction(g, in);
        else if (slot == 7) interactAction(g, in, out);
        dirty_ = true;
        return;
    }
    if (bindArmed_) {
        if (!bindTierGuard(in, 1)) return;
        in.bars->bind(slot, bindWhat_);
        bindArmed_ = false;
        out.layoutChanged = true;
        std::string where = std::string(padSetName(slot / 8)) + (slot / 8 ? "+" : "") + padButtonGlyph(slot % 8);
        hint(bindWhat_.type == ActionSlot::Empty ? "Cleared " + where : "Bound to " + where, in.nowMs);
        return;
    }
    const ActionSlot& a = in.bars->at(slot);
    if (a.type == ActionSlot::Spell) {
        pressSpell(g, a.id, in, out);
    } else if (a.type == ActionSlot::Item) {
        w3n::InvItem it;
        if (!in.bars->findItem(g, a.id, &it)) refuse(g, "None left: " + g.itemName(a.id), in.nowMs);
        else if (uint32_t gs = g.itemGroundSpell(a.id)) beginPlace(g, in, gs, a.id, out);   // bombs, dummies: on the ground
        else useItemFaced(g, it, in, out);
    } else if (a.type == ActionSlot::PetCmd) {
        doAction(g, in, Act::PetCommand, (int)a.id, out);
    } else if (a.type == ActionSlot::PetSpell) {
        doAction(g, in, Act::PetCast, (int)a.id, out);
    } else if (a.type == ActionSlot::Order) {   // #267: a companion order on the L1/R1 section
        runOrderEmote(g, in, (int)(a.id & 0xFF), (int)(a.id >> 8));
    } else if (a.type == ActionSlot::Emote) {
        runOrderEmote(g, in, kCompCmdCount + (int)a.id, 0);
    } else {
        hint(tr("Empty slot: drag a spell here (Spells tab)", "Пустая ячейка: перетащите сюда заклинание (Книга)"), in.nowMs);
    }
    dirty_ = true;
}

void GameUi::dropOnSlot(const Input& in, int slot, Output& out) {
    if (!drag_.kind) return;
    ActionSlot a{drag_.kind >= 1 && drag_.kind <= 4 ? drag_.kind : (uint8_t)ActionSlot::Item, drag_.id};   // 1 spell, 2 item, 3 pet command, 4 pet spell
    if (slot >= 100) {   // WoWVita: dropped on a rear tier's cell (100 + companion slot)
        const int cs = slot - 100;
        if (!in.compKeys || cs < 0 || cs >= kCompKeySlots) return;
        in.compKeys->bind(cs, compKeyOf(a));
        out.compKeysChanged = true;
        hint("Bound to " + std::string(companionSetName(cs / kCompKeyButtons + 1)) + "+" + padButtonGlyph(cs % kCompKeyButtons), in.nowMs);
        return;
    }
    if (!in.bars || !padSlotBindable(slot)) return;
    if (in.cfg && in.cfg->scheme == PadScheme::Old3DS) {   // 7.23: the face buttons are fixed on the Old 3DS
        const int b = slot % 8;
        if (b >= 4) return;
    }
    in.bars->bind(slot, a);
    out.layoutChanged = true;
    std::string where = std::string(padSetName(slot / 8)) + (slot / 8 ? "+" : "") + padButtonGlyph(slot % 8);
    hint("Bound to " + where, in.nowMs);
}

void GameUi::interactAction(w3n::GameSession& g, const Input& in, Output& out) {
    // Cover first, as Circle has it: a drag / item card over a modal answers
    // nothing under it - Square cancels the drag or closes the card, and only
    // the next press reaches the invite / question / loot it was covering.
    if (drag_.active) { if (press_.active) press_.cancelled = true; drag_ = Drag(); dirty_ = true; return; }
    if (card_) { card_ = false; dirty_ = true; return; }
    const Panel p = panel(g);
    if (p == Panel::Roll || p == Panel::Keyboard) return;   // the roll/keyboard keeps the button
    const bool new3ds = in.cfg && in.cfg->scheme == PadScheme::New3DS;
    if (place_.on) { confirmPlace(g, in, out); return; }   // UI stage 10: cast the ground spell at the ring
    if (p == Panel::Loot) { g.takeAllLoot(in.nowMs); return; }
    if (p == Panel::Quest) { questPrimary(g, in); return; }
    if (p == Panel::Invite) {
        if (g.duel.challenged) g.answerDuel(true, in.nowMs);
        else if (g.duel.asked) return;   // (our own challenge: only Cancel)
        else if (!g.groupInviteFrom.empty()) g.answerGroupInvite(true, in.nowMs);
        else g.answerGuildInvite(true, in.nowMs);
        return;
    }
    if (p == Panel::Confirm) { if (confirmBorn_ != updateCount_) doAction(g, in, Act::ConfirmYes, 0, out); return; }   // not on its arrival frame: unseen
    if (p == Panel::Trade) {
        if (g.trade.phase == w3n::TradeState::Phase::Asked) g.answerTrade(true, in.nowMs);
        else if (g.trade.open()) g.acceptTrade(in.nowMs);
        return;
    }
    // WoWVita: another NPC selected while a vendor / trainer window is open -> that one is used (its window replaces
    // this one), as clicking another merchant does in the original
    auto otherNpcSelected = [&](uint64_t windowNpc) {
        const uint64_t t = g.target();
        if (!t || t == windowNpc) return false;
        const w3n::WorldObject* o = g.objects.find(t);
        return o && o->type == w3n::ObjType::Unit && !o->dead() && o->field(w3n::UF::UNIT_NPC_FLAGS) != 0;
    };
    if (p == Panel::Vendor && otherNpcSelected(g.vendor.npc)) g.vendor = w3n::VendorWindow();
    else if (p == Panel::Trainer && otherNpcSelected(g.trainer.npc)) g.trainer = w3n::TrainerWindow();
    else if (p == Panel::Vendor) { hint(tr("Tap an item, then Buy / Sell", "Выберите предмет, затем Купить / Продать"), in.nowMs); return; }
    if (panel(g) == Panel::Trainer) {
        if (trainerSel_ >= 0) g.trainSpell((size_t)trainerSel_, in.nowMs);
        else hint(tr("Tap a spell, then Train", "Выберите заклинание, затем Обучиться"), in.nowMs);
        return;
    }
    if (p == Panel::Binder) { g.acceptBinder(in.nowMs); return; }
    if (p == Panel::Wardrobe) return;
    if (p == Panel::Taxi) { if (taxiSel_ > 0) { if (g.dbgPlaces.open) teleportPick(g, in.nowMs); else g.flyTo((uint32_t)taxiSel_, in.nowMs); } return; }
    if (g.life() == w3n::Life::Dead && !g.resurrectOffer.active) { g.releaseSpirit(in.nowMs); return; }
    const w3n::WorldObject* t = g.objects.find(g.target());
    // New 3DS: in combat (or at a living enemy) the interact button starts auto-attack
    // (not when something here is there to use: a lootable corpse, a quest object, an ore vein - the in-combat flag lingers a few
    // seconds after a fight, and the button used to start an attack on nothing: "cannot attack that target", no loot window)
    const bool lootCorpse = t && t->type == w3n::ObjType::Unit && t->dead() && (t->field(w3n::UF::UNIT_DYNAMIC_FLAGS) & 1) != 0;
    const bool usableNear = g.life() == w3n::Life::Alive && !(t && g.enemyLike(*t)) && g.softInteract(in.pos, in.yaw, in.nowMs) != 0;
    const bool attackBranch = new3ds && g.life() == w3n::Life::Alive && !g.attackWanted() &&
        ((t && g.enemyLike(*t)) || (g.inCombat() && (!t || t->dead()) && !lootCorpse && !usableNear));
    perf::event("interact: target %llx type %d entry %u dead %d enemyLike %d inCombat %d twinstick %d usableNear %d lootCorpse %d -> %s",
                (unsigned long long)g.target(), t ? (int)t->type : -1, t ? t->entry() : 0, t && t->dead() ? 1 : 0,
                t && g.enemyLike(*t) ? 1 : 0, g.inCombat() ? 1 : 0, new3ds ? 1 : 0, usableNear ? 1 : 0, lootCorpse ? 1 : 0,
                attackBranch ? "ATTACK" : "interact");
    if (new3ds && g.life() == w3n::Life::Alive && !g.attackWanted() &&
        ((t && g.enemyLike(*t)) || (g.inCombat() && (!t || t->dead()) && !lootCorpse && !usableNear))) {
        pressSpell(g, w3n::kSpellAttack, in, out);
        return;
    }
    uint64_t use = g.target();
    bool targetOk = false;
    if (t && t->hasPos && lootableOrNpc(*t)) {
        float q[3];
        t->positionAt(in.nowMs, q);
        targetOk = dist3(q, in.pos) <= (t->dead() ? 5.9f : 5.5f);   // (the server loots from 6)
    }
    // a selected lootable corpse a step too far is not swapped for another one nearby (a hunter kills at range: the
    // window opened only for every other kill); the interact reports the distance instead
    const bool keepCorpse = !targetOk && t && t->hasPos && t->type == w3n::ObjType::Unit && t->dead() &&
                            (t->field(w3n::UF::UNIT_DYNAMIC_FLAGS) & 1) != 0;
    if (!targetOk && !keepCorpse && g.life() == w3n::Life::Alive) {   // nothing usable selected: what is in front of us
        uint64_t s = g.softInteract(in.pos, in.yaw, in.nowMs);
        const w3n::WorldObject* so = g.objects.find(s);
        if (s) {
            use = s;
            if (!so || so->type != w3n::ObjType::GameObject) g.setTarget(s, in.nowMs);   // objects are not selected
        }
    } else if (!targetOk && g.life() == w3n::Life::Ghost && !g.canReclaim(in.pos, in.nowMs)) {
        uint64_t s = g.softInteract(in.pos, in.yaw, in.nowMs);   // a spirit healer next to us
        if (s) { use = s; g.setTarget(s, in.nowMs); }
    }
    std::string why = g.interact(use, in.pos, in.nowMs);
    {   // (the consolidated log: what the button used and what came of it)
        const w3n::WorldObject* uo = use ? g.objects.find(use) : nullptr;
        perf::event("interact: used %llx type %d entry %u (soft %d, targetOk %d) -> '%s' via %s", (unsigned long long)use, uo ? (int)uo->type : -1,
                    uo ? uo->entry() : 0, use != g.target() ? 1 : 0, targetOk ? 1 : 0, why.c_str(), g.interactPath.empty() ? "(nothing sent)" : g.interactPath.c_str());
    }
    if (FILE* tf = fopen("sdmc:/3ds/w3dproto/offline_trace.txt", "r+")) {   // WoWVita: the offline diagnostics
        fseek(tf, 0, SEEK_END);
        const w3n::WorldObject* uo = use ? g.objects.find(use) : nullptr;
        float q[3] = {0, 0, 0};
        if (uo && uo->hasPos) uo->positionAt(in.nowMs, q);
        fprintf(tf, "use: target %llx (selected %llx ok %d) entry %u npcflags 0x%X faction %u dist %.1f -> '%s'\n",
                (unsigned long long)use, (unsigned long long)g.target(), targetOk ? 1 : 0, uo ? uo->entry() : 0,
                uo ? uo->field(w3n::UF::UNIT_NPC_FLAGS) : 0, uo ? uo->field(w3n::UF::UNIT_FACTIONTEMPLATE) : 0,
                uo ? dist3(q, in.pos) : -1.0f, why.c_str());
        fclose(tf);
    }
    if (!why.empty()) refuse(g, why, in.nowMs);
    else faceTarget(g, in, out);
}

// offline test mode: the picked place of the `.dbg tele` list - the server does the teleport (as typing `.dbg tele <place>`)
void GameUi::teleportPick(w3n::GameSession& g, uint32_t now) {
    const size_t i = (size_t)taxiSel_ - 1;
    if (g.dbgPlaces.open && i < g.dbgPlaces.names.size()) g.sendChat(w3n::Chat::Say, ".dbg tele " + g.dbgPlaces.names[i], "", now);
    g.closeTaxi();
    taxiSel_ = -1;
}

void GameUi::cancelAction(w3n::GameSession& g, const Input& in) {
    if (press_.active) press_.cancelled = true;   // dead until the finger lifts: a cancelled drag must not restart, a cancelled bind must not re-arm on release
    if (drag_.active) { drag_ = Drag(); dirty_ = true; return; }
    if (bindArmed_) { bindArmed_ = false; hint("Binding cancelled", in.nowMs); return; }
    if (place_.on) { place_.on = false; dirty_ = true; return; }   // UI stage 10: the ground spell is not cast
    if (card_) { card_ = false; dirty_ = true; return; }   // 6.91: the item's mini window
    const Panel p = panel(g);
    if (phrases_ && !(p == Panel::Tabs && tab_ == Tab::Chat)) phrases_ = false;   // stale under a modal: clear it, Circle still closes what is drawn
    if (p == Panel::Death || p == Panel::Roll || p == Panel::Keyboard) return;   // nothing to cancel: not the target, not the attack
    if (p == Panel::Confirm) { if (confirmBorn_ != updateCount_) open_ = confirmReturn_; return; }   // Circle likewise: no unseen No
    if (p == Panel::ItemInfo || p == Panel::SpellInfo) {   // back to what it covered, not always the tabs
        open_ = (infoReturn_ == Panel::ItemInfo || infoReturn_ == Panel::SpellInfo) ? Panel::Tabs : infoReturn_;
        return;
    }
    if (p == Panel::Menu || p == Panel::Context || p == Panel::Buffs || p == Panel::Inspect) {
        open_ = Panel::Tabs;
        return;
    }
    if (p == Panel::Pet) { if (petFeedList_) petFeedList_ = false; else open_ = Panel::Tabs; return; }
    if (p == Panel::Stable) { g.closeStable(); return; }
    // sub-states go back one level, not out of the window/tab under them
    if (phrases_) { phrases_ = false; return; }
    if (moveOpen_ || splitOpen_) { moveOpen_ = splitOpen_ = false; return; }
    if (useOnPick_) { useOnPick_ = false; useOnSpell_ = 0; return; }
    if (craftPick_) { craftPick_ = false; page_ = 0; return; }
    if (lootPick_ >= 0) { lootPick_ = -1; return; }
    if (compGiveOpen_) { compGiveOpen_ = false; compGiveSel_ = -1; return; }
    if (p == Panel::Loot) { g.closeLoot(in.nowMs); return; }
    if (p == Panel::Quest) { g.closeQuestDialog(in.nowMs); return; }
    if (p == Panel::Invite) {
        if (g.duel.challenged || g.duel.asked) g.answerDuel(false, in.nowMs);
        else if (!g.groupInviteFrom.empty()) g.answerGroupInvite(false, in.nowMs);
        else g.answerGuildInvite(false, in.nowMs);
        return;
    }
    if (p == Panel::Trade) {
        if (g.trade.phase == w3n::TradeState::Phase::Asked) g.answerTrade(false, in.nowMs);
        else g.cancelTrade(in.nowMs);
        return;
    }
    if (p == Panel::Vendor) { g.closeVendor(); return; }
    if (p == Panel::Trainer) { g.closeTrainer(); return; }
    if (p == Panel::Binder) { g.binderConfirm = 0; return; }
    if (p == Panel::Bank) { g.closeBank(); return; }
    if (p == Panel::Wardrobe) { g.closeWardrobe(); open_ = Panel::Tabs; return; }
    if (p == Panel::Taxi) { g.closeTaxi(); return; }
    if (p == Panel::Mail) { if (mailView_) mailView_ = 0; else g.closeMail(); return; }
    if (p == Panel::Auction) { g.closeAuction(); return; }
    if (p == Panel::Gossip) { g.closeGossip(); return; }
    if (p == Panel::Book) { g.closeBook(); return; }   // WoWVita
    if (g.cast.active) { g.cancelCast(in.nowMs); return; }
    if (g.attackWanted()) { g.stopAttack(in.nowMs); return; }
    if (g.target()) g.setTarget(0, in.nowMs);
}

void GameUi::openChat(w3n::GameSession& g, const Input& in, Output& out, const std::string& prefix, const std::string& link) {
    (void)out;
    // the destination of the Write button decides the prefix (an explicit prefix wins); a typed "/command" is never prefixed
    const std::string pre = prefix.empty() ? chatDestPrefix(g, chatDest_) : prefix;
    const std::string dest = prefix.empty() ? chatDestLabel(g, chatDest_) : std::string();
    g.mover.stopAll(in.nowMs);
    // 6.94: an item link from the item's card starts the message (the keyboard shows its [Name] in the hint; what is typed follows it);
    // with a link the text is never taken for a command
    std::string hint = dest.empty() ? std::string(tr("Type a message or /command", "Сообщение или /команда")) : dest + ":";
    if (!link.empty()) {
        const std::vector<w3n::ItemLink> ls = w3n::itemLinks(link);
        hint = (dest.empty() ? std::string(tr("Message", "Сообщение")) + ":" : hint) + " " + (ls.empty() ? std::string() : ls[0].shown);
    }
    askText(in, hint, "", false,
            [pre, link](w3n::GameSession& gg, uint32_t now, const std::string& text) {
                if (text.empty() && link.empty()) return;
                if (link.empty() && gameUiHandleLocalCommand(text)) return;
                if (link.empty() && text == "/gputest") { g_gpuTestAsk = true; return; }   // 6.46: the GPU test (main.cpp), never sent
                if (link.empty() && text == "/unstuck home") { g_unstuckHome = true; return; }
                if (link.empty() && text == "/unstuck") { g_unstuckRequest = true; return; }   // WoWVita: the Unstuck (main.cpp), never sent
                if (!link.empty()) gg.sendTyped(pre + link + (text.empty() ? std::string() : " " + text), now);
                else gg.sendTyped(text[0] == '/' ? text : pre + text, now);
            });
}

const GameUi::Button* GameUi::hit(int x, int y) const {
    // the last drawn wins (overlays are drawn after what they cover)
    for (size_t i = buttons_.size(); i-- > 0;) {
        const Button& b = buttons_[i];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return &b;
    }
    return nullptr;
}

// 6.91: the item's mini window - over whatever is open (a quest, the loot, a roll, the chat ...), closed by a tap or B
void GameUi::openCard(uint32_t entry, const w3n::InvItem* inst) {
    if (!entry) return;
    itemTipScroll_ = 0;
    infoEntry_ = entry;
    infoItem_ = inst ? *inst : w3n::InvItem();
    card_ = true;
    dirty_ = true;
}

void GameUi::showInfo(w3n::GameSession& g, const Button& b) {
    infoReturn_ = open_;
    if (b.infoKind == 1 || b.infoKind == 4 || b.infoKind == 5 || b.infoKind == 6) {
        itemTipScroll_ = 0;
        infoEntry_ = b.infoId;
        infoItem_ = w3n::InvItem();
        if (b.infoKind == 6) { infoItem_.entry = b.infoId; infoItem_.companionHeirloom = true; }
        if (b.infoKind == 5 && b.guid == g.companionGear.guid && b.arg >= 0 &&
            (size_t)b.arg < g.companionGear.bagDetails.size()) {
            infoItem_ = g.companionGear.bagDetails[(size_t)b.arg]; infoEntry_ = infoItem_.entry;
        }
        if (b.infoKind == 4 && b.guid) {
            for (const w3n::InvItem& it : g.inventory())
                if (it.guid == b.guid) { infoItem_ = it; infoEntry_ = it.entry; }
            for (const w3n::InvItem& it : g.bankItems())
                if (it.guid == b.guid) { infoItem_ = it; infoEntry_ = it.entry; }
        }
        if (infoEntry_) { infoReturn_ = Panel::Tabs; card_ = true; }   // 6.91: the mini window over the open one
    } else if (b.infoKind == 2 || b.infoKind == 3) {
        infoSpell_ = b.infoId;
        open_ = Panel::SpellInfo;
    }
    dirty_ = true;
}

void GameUi::cancelPress() {
    if (press_.active) press_.cancelled = true;
    drag_ = Drag();
    dirty_ = true;
}

void GameUi::cancelSynthPress() {
    if (press_.active || drag_.active) dirty_ = true;
    press_ = Press();
    drag_ = Drag();
}

void GameUi::touch(w3n::GameSession& g, const Input& in, Output& out) {
    constexpr uint32_t kLongMs = 500;
    if (in.touched) {
        press_ = Press();
        press_.active = true;
        press_.sig = pageSignature(g);
        // the page changed since the buttons were drawn (an NPC window, a roll, death
        // arriving by itself): this press's buttons are stale, so it taps nothing and
        // the redraw catches up - never the button that used to sit there
        if (focusSigInit_ && pageSignature(g, false) != focusSig_) press_.cancelled = true;
        press_.x0 = press_.x = in.touchX;
        press_.y0 = press_.y = in.touchY;
        press_.startMs = in.nowMs;
        const Button* b = hit(in.touchX, in.touchY);
        // 6.91: the item's mini window goes away with any tap; one outside it also reaches what it touched
        if (card_ && (!b || (b->act != Act::CardClose && b->act != Act::CardLink && b->act != Act::ItemTipScroll))) card_ = false;
        if (b) { press_.button = *b; press_.onButton = true; }
        press_.inScroll = qsOn_ && in.touchX >= qsX_ && in.touchX < qsX_ + qsW_ && in.touchY >= qsY_ && in.touchY < qsY_ + qsH_;   // 6.94
        qsAcc_ = 0;
        dirty_ = true;
    } else if (press_.active && press_.cancelled && in.touchHeld && !in.touchUp) {
        press_.x = in.touchX;   // follow the finger, do nothing with it
        press_.y = in.touchY;
    } else if (press_.active && in.touchHeld && !in.touchUp &&
               !drag_.active && !press_.scrolling && !press_.longFired && press_.sig != pageSignature(g)) {
        press_.cancelled = true;   // the page changed under the finger: no drag, long-press or scroll from the stale button
        press_.x = in.touchX;
        press_.y = in.touchY;
        dirty_ = true;
    } else if (press_.active && in.touchHeld && !in.touchUp) {
        const int prevX = press_.x, prevY = press_.y;
        const bool wasMoved = press_.moved;
        press_.x = in.touchX;
        press_.y = in.touchY;
        if (abs(press_.x - press_.x0) + abs(press_.y - press_.y0) > 8) press_.moved = true;
        if (press_.onButton && press_.button.act == Act::MapTap && press_.moved && mapSpan_ < 0.999f) {   // 6.69, 6.74: the stylus drags the map
            // 6.74: the picture follows the stylus one to one. The step is added to the centre kept here (before, it was taken from the
            // last drawn picture, and the window is redrawn only when marked - so most of the movement was lost), the first step
            // counts from where the stylus went down, and every step asks for a redraw.
            const int fx = wasMoved ? prevX : press_.x0, fy = wasMoved ? prevY : press_.y0;
            const float cu = mapPanned_ ? mapCu_ : mapU0_ + mapSpan_ / 2, cv = mapPanned_ ? mapCv_ : mapV0_ + mapSpan_ / 2;
            mapCu_ = std::clamp(cu - (float)(press_.x - fx) / (float)mapRectW_ * mapSpan_, mapSpan_ / 2, 1 - mapSpan_ / 2);
            mapCv_ = std::clamp(cv - (float)(press_.y - fy) / (float)mapRectH_ * mapSpan_, mapSpan_ / 2, 1 - mapSpan_ / 2);
            mapPanned_ = true;
            dirty_ = true;
        }
        if (press_.inScroll && press_.moved && !drag_.active) {   // 6.94: the quest text follows the finger (a line per 13 px)
            const int fy = (wasMoved || press_.scrolling) ? prevY : press_.y0;
            qsAcc_ -= press_.y - fy;
            press_.scrolling = true;
            const int step = 13;
            while (qsAcc_ >= step) { ++questScroll_; qsAcc_ -= step; dirty_ = true; }
            while (qsAcc_ <= -step) { questScroll_ = std::max(0, questScroll_ - 1); qsAcc_ += step; dirty_ = true; }
        }
        const Button& b = press_.button;
        if (press_.onButton && press_.moved && b.dragKind && !drag_.active && !press_.longFired && !press_.scrolling) {
            drag_ = Drag();
            drag_.active = true;
            drag_.kind = b.dragKind;
            drag_.id = b.dragId;
            // WoWVita: the assignment window opens on the held section's tier (else the last picked);
            // holding a section mid-drag switches it too (updateInner), the finger being busy
            if (in.pad && in.pad->compSet) bindTier_ = rearSetSection(in.pad->compSet);
            else if (in.pad && in.pad->set) bindTier_ = 1;
            if (!tierEnabled(in, bindTier_)) bindTier_ = 1;
            dirty_ = true;
        }
        if (drag_.active) {
            drag_.x = press_.x;
            drag_.y = press_.y;
            int hover = -1;
            for (const Button& c : pickerCells_)
                if (press_.x >= c.x && press_.x < c.x + c.w && press_.y >= c.y && press_.y < c.y + c.h) hover = c.arg;
            drag_.hoverSlot = hover;
            dirty_ = true;
        } else if (press_.onButton && !press_.moved && !press_.longFired && b.infoKind && in.nowMs - press_.startMs >= kLongMs) {
            press_.longFired = true;
            showInfo(g, b);
        }
    }
    if (press_.active && in.touchUp) {
        if (press_.cancelled || (!drag_.active && press_.sig != pageSignature(g))) {
            /* cancelled mid-press, or the page changed under the finger: the release taps nothing */
        }
        else if (drag_.active) {
            if (drag_.hoverSlot >= 0) dropOnSlot(in, drag_.hoverSlot, out);
            drag_ = Drag();
        } else if (press_.onButton && !press_.longFired && !press_.scrolling) {   // (6.94: a scroll of the text is not a tap)
            const Button b = press_.button;
            const int slop = 6;
            if (b.act == Act::MapTap && press_.moved) {}   // 6.69: a drag of the map is not a tap
            else if (press_.x >= b.x - slop && press_.x < b.x + b.w + slop && press_.y >= b.y - slop && press_.y < b.y + b.h + slop)
                doAction(g, in, b.act, b.arg, out);
        }
        press_ = Press();
        dirty_ = true;
    }
}

GameUi::Output GameUi::update(w3n::GameSession& g, const Input& in, bool walking) {
    ++updateCount_;
    compResizeAvailable_ = companionResizeAvailable(in.offline);
    clicked_ = false;
    syncWatch(g, in);
    Output out = updateInner(g, in, walking);
    compResizeAvailable_ = companionResizeAvailable(in.offline);
    const bool companionMenu = in.offline && tab_ == Tab::Social && (open_ == Panel::Tabs || open_ == Panel::ItemInfo || open_ == Panel::Confirm);
    if (in.offline && companionMenu != companionMenuReported_) g.companionMenuState(companionMenu, in.nowMs);
    companionMenuReported_ = companionMenu;
    updatePlace(g, in, out);   // UI stage 10: the ground spell's ring follows the C-Stick
    soundEvents(g, in, out);
    return out;
}

// 6.63: the quest watch: kept to the quests in the log (new ones followed while there is room, as the original does on accepting),
// saved when it changes. One file for each character (the file used to be shared, so a second character wiped the first one's
// followed quests), and an empty log only counts as real once it has stayed empty for a while (a character's object is empty for
// a moment on entering the world, on a teleport, on a switch: that used to wipe the followed quests and save the wipe).
static const char* kWatchFileOld = "sdmc:/3ds/w3dproto/quests_followed.txt";   // pre-saves/ shared file, read as fallback
static std::string watchFileOf(uint64_t guid) {   // per-version: a character's followed quests
    char name[64];
    snprintf(name, sizeof name, "quests_followed_%llx.txt", (unsigned long long)guid);
    return savepaths::versionFile(name);
}
static bool readWatch(const char* path, std::string* out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char buf[256];
    const size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    *out = buf;
    return true;
}
void GameUi::syncWatch(w3n::GameSession& g, const Input& in) {
    const uint64_t me = g.selfObject() ? g.selfGuid() : 0;
    if (!me) { watchEmptyMs_ = 0; return; }   // not in the world: nothing is learned, wiped or saved
    if (me != watchGuid_) {                   // a (different) character: its own followed quests
        watchGuid_ = me;
        // Legacy watch files are classic's: only a classic run adopts them, flat saves/
        // first, then the data root (same order as hotbars). A Wrath run leaves them be.
        if (savepaths::runningClassic()) {
            char flat[96];   // flat saves/ (pre-split, classic)
            snprintf(flat, sizeof flat, "sdmc:/3ds/w3dproto/saves/quests_followed_%llx.txt", (unsigned long long)me);
            savepaths::migrateSaveFile(watchFileOf(me), flat);
            char legacy[96];
            snprintf(legacy, sizeof legacy, "sdmc:/3ds/w3dproto/quests_followed_%llx.txt", (unsigned long long)me);
            savepaths::migrateSaveFile(watchFileOf(me), legacy);
        }
        watch_.clear();
        std::string text;
        // The old shared watch file is adopted by the first character who has no watch
        // file of their own (moved, not read by every character in turn): reading it as
        // a fallback for each character handed the same followed quests to all of them.
        if (savepaths::runningClassic() && !savepaths::fileExists(watchFileOf(me)))
            savepaths::migrateSaveFile(watchFileOf(me), kWatchFileOld);
        savepaths::recoverAtomicWriteKeepingEmpty(watchFileOf(me));   // power died mid-write: the stepped-aside copy is the watch (empty = none followed)
        if (readWatch(watchFileOf(me).c_str(), &text))
            watch_.parse(text);
        watchLoaded_ = true;
        watchEmptyMs_ = 0;
        watchReadyMs_ = in.nowMs ? in.nowMs : 1;
    }
    std::vector<w3n::QuestLogEntry> log = g.questLog();
    logIds_.clear();
    for (const w3n::QuestLogEntry& e : log) logIds_.push_back(e.id);
    bool ready = false;
    if (!logIds_.empty()) { watchEmptyMs_ = 0; ready = true; }
    else {
        if (!watchEmptyMs_) watchEmptyMs_ = in.nowMs ? in.nowMs : 1;
        ready = in.nowMs - watchEmptyMs_ > 8000 && in.nowMs - watchReadyMs_ > 20000;
    }
    if (watch_.sync(logIds_, ready)) dirty_ = true;
    if (watch_.changedSinceSave()) {
        uiWriteFileAsync(watchFileOf(me).c_str(), watch_.serialize());
        watch_.saved();
    }
}

// 6.69: a tap on the map: on the world picture the left half is Kalimdor, the right Eastern Kingdoms; on a continent the zone whose
// rectangle holds the tapped point (the smallest, as the zone map of our own position is chosen) opens.
ui::MapView GameUi::zoneUnder(const Input& in, uint32_t mapId, float wx, float wy, uint32_t* shape) const {
    if (shape) *shape = 0;
    if (in.zoneAtPoint) {
        const uint32_t z = in.zoneAtPoint(mapId, wx, wy);
        if (z) {
            ui::MapView v = ui::assets().zoneByArea(z);
            if (v.ok() && v.m->mapId == mapId) {
                if (shape) *shape = z;
                return v;
            }
        }
    }
    return ui::assets().zoneAt(mapId, wx, wy);
}

void GameUi::mapTap(const Input& in) {
    const float u = mapU0_ + (float)(press_.x - mapRectX_) / (float)mapRectW_ * mapSpan_;
    const float v = mapV0_ + (float)(press_.y - mapRectY_) / (float)mapRectH_ * mapSpan_;
    if (!mapShown_ || mapShown_->mapId == 0xFFFFFFFFu) {   // the world (or its stand-in)
        mapPickMap_ = u < 0.5f ? 1 : 0;
        mapPickArea_ = 0;
        mapMode_ = 3;
        mapPanned_ = false;
        return;
    }
    if (mapShown_->areaId) return;   // a zone: nothing below it
    const float wy = mapShown_->left - u * (mapShown_->left - mapShown_->right);
    const float wx = mapShown_->top - v * (mapShown_->top - mapShown_->bottom);
    ui::MapView z = zoneUnder(in, mapShown_->mapId, wx, wy, nullptr);   // 7.04: by the zone's shape
    if (!z.ok() || !z.m->areaId) return;
    mapPickMap_ = z.m->mapId;
    mapPickArea_ = z.m->areaId;
    mapMode_ = 3;
    mapPanned_ = false;
}

// questdb.bin belongs to the running version: read it from that version's folder (never
// borrowed from the other version — datapaths). The copy bundled in the VPK is classic
// quest data, so it is a fallback for classic only; under Wrath a missing questdb.bin is
// named in the log instead of silently showing classic quest areas.
void GameUi::openQuestDb() {
    if (qdbTried_) return;
    qdbTried_ = true;
    if (qdb_.open(datapaths::dataFile("questdb.bin").c_str())) return;
    if (savepaths::runningClassic()) {
        qdb_.open("romfs:/questdb.bin");
    } else {
        perf::event("questdb.bin missing from %s: quest areas unavailable (the bundled "
                    "questdb.bin is classic data and is not used under %s)",
                    datapaths::dataFile("questdb.bin").c_str(),
                    savepaths::chosenVersionWord().c_str());
    }
}

bool GameUi::questCompassBearing(const w3n::GameSession& g, uint32_t map, const float* pos, float* bearing, bool* turnIn) {
    if (turnIn) *turnIn = false;
    if (!compassQuest_) return false;
    openQuestDb();
    const auto* q = questAreas(compassQuest_);
    if (!q) return false;
    const auto log = g.questLog();
    const w3n::QuestLogEntry* le = nullptr;
    for (const auto& e : log) if (e.id == compassQuest_) { le = &e; break; }
    if (!le) { compassQuest_ = 0; return false; }
    const auto* qi = g.questInfoIfKnown(compassQuest_);

    // The server's complete bit is authoritative when present, but item objectives can
    // reach their required count before the next quest-log refresh. Resolve that edge
    // locally so the marker switches to the turn-in point immediately.
    bool readyToTurnIn = !le->failed && le->complete;
    if (!readyToTurnIn && !le->failed && qi) {
        bool hasObjectives = false;
        bool allComplete = true;
        for (int j = 0; j < 4; ++j) {
            const auto& so = qi->obj[j];
            if (so.item && so.itemCount) {
                hasObjectives = true;
                allComplete = allComplete && g.itemCount(so.item) >= so.itemCount;
            } else if (so.creatureOrGo && so.count) {
                hasObjectives = true;
                allComplete = allComplete && le->kills[j] >= so.count;
            }
        }
        readyToTurnIn = hasObjectives && allComplete;
    }
    if (turnIn) *turnIn = readyToTurnIn;

    float best = 1e30f;
    bool found = false;
    auto consider = [&](float x, float y) {
        const float dx = x - pos[0], dy = y - pos[1], d = dx*dx + dy*dy;
        if (d < best && d > 1.0f) { best = d; *bearing = atan2f(dy, dx); found = true; }
    };
    auto considerPt = [&](uint16_t area, int16_t px, int16_t py) {
        float x = px, y = py;
        if (q->world) { if (area != map) return; }
        else {
            const auto z = ui::assets().zoneByArea(area);
            if (!z.ok() || z.m->mapId != map || z.m->left == z.m->right || z.m->top == z.m->bottom) return;
            y = z.m->left - px / 10000.0f * (z.m->left - z.m->right);
            x = z.m->top - py / 10000.0f * (z.m->top - z.m->bottom);
        }
        consider(x, y);
    };

    // Only incomplete objectives may supply an objective marker. Once complete,
    // never search objective blobs again: route directly to the quest end point.
    if (!readyToTurnIn && qi) {
        for (int j = 0; j < 4; ++j) {
            const auto& so = qi->obj[j];
            for (int kind : {0, 1, 2, 3}) {
                const bool item = kind == questdb::kItem;
                const bool go = (so.creatureOrGo & 0x80000000u) != 0;
                if (kind == questdb::kExplore) {
                    for (const auto& ob : q->obj) if (ob.kind == questdb::kExplore)
                        for (const auto& b : ob.blobs) considerPt(b.area, b.x, b.y);
                    continue;
                }
                if (item ? (!so.item || !so.itemCount || g.itemCount(so.item) >= so.itemCount)
                         : (!so.creatureOrGo || !so.count || le->kills[j] >= so.count || go != (kind == questdb::kObject))) continue;
                const uint32_t target = item ? so.item : (so.creatureOrGo & 0x7FFFFFFFu);
                for (const auto& ob : q->obj) {
                    if (ob.kind != kind || ob.id != target) continue;
                    for (const auto& b : ob.blobs) considerPt(b.area, b.x, b.y);
                }
            }
        }
    }
    if (!found && !readyToTurnIn)
        for (const auto& ob : q->obj)
            for (const auto& b : ob.blobs) considerPt(b.area, b.x, b.y);

    if (!found) {
        const auto& pts = readyToTurnIn ? q->end : (q->end.empty() ? q->start : q->end);
        for (const auto& p : pts) considerPt(p.area, p.x, p.y);
        if (!found) {
            const auto& fallback = readyToTurnIn ? q->start : q->end;
            for (const auto& p : fallback) considerPt(p.area, p.x, p.y);
        }
    }
    return found;
}

const questdb::Quest* GameUi::questAreas(uint32_t id) {
    for (const QuestAreas& c : qareas_) if (c.id == id) return c.ok ? &c.q : nullptr;
    if (qareas_.size() >= 16) qareas_.erase(qareas_.begin());
    QuestAreas c;
    c.id = id;
    c.ok = qdb_.opened() && qdb_.find(id, &c.q);
    qareas_.push_back(std::move(c));
    return qareas_.back().ok ? &qareas_.back().q : nullptr;
}

void GameUi::collectQuestBlips(const w3n::GameSession& g, uint32_t mapId,
                               std::vector<QuestBlip>& blips, std::vector<uint32_t>& kills) {
    blips.clear(); kills.clear();
    std::vector<uint32_t> ids = watch_.ids();
    if (compassQuest_ && std::find(ids.begin(), ids.end(), compassQuest_) == ids.end())
        ids.push_back(compassQuest_);
    if (ids.empty()) return;
    openQuestDb();
    const auto log = g.questLog();
    for (uint32_t qid : ids) {
        const auto* qd = questAreas(qid);
        if (!qd) continue;
        const auto* qi = g.questInfoIfKnown(qid);
        const w3n::QuestLogEntry* le = nullptr;
        for (const auto& e : log) if (e.id == qid) { le = &e; break; }
        if (!le || le->complete) continue;
        const int slot = watch_.slot(qid);
        const uint32_t col = questSlotColor(slot);
        // Collect incomplete kill objectives' creature entries
        for (int j = 0; j < 4 && qi; ++j) {
            const auto& so = qi->obj[j];
            if (!so.creatureOrGo || !so.count || le->kills[j] >= so.count) continue;
            if (so.creatureOrGo & 0x80000000u) continue;   // game object
            const uint32_t ent = so.creatureOrGo & 0x7FFFFFFFu;
            if (ent && std::find(kills.begin(), kills.end(), ent) == kills.end()) kills.push_back(ent);
        }
        // Objective location blobs on this map
        for (const auto& ob : qd->obj) {
            bool done = false;
            if (qi) {
                for (int j = 0; j < 4; ++j) {
                    const auto& so = qi->obj[j];
                    const bool item = ob.kind == questdb::kItem;
                    const bool go = (so.creatureOrGo & 0x80000000u) != 0;
                    if (item ? (!so.item || so.item != ob.id || g.itemCount(so.item) >= so.itemCount)
                             : (!so.creatureOrGo || (so.creatureOrGo & 0x7FFFFFFFu) != ob.id || le->kills[j] >= so.count || go != (ob.kind == questdb::kObject))) continue;
                    done = true; break;
                }
            }
            if (done) continue;
            for (const auto& b : ob.blobs) {
                float wx = b.x, wy = b.y;
                if (qd->world) { if (b.area != mapId) continue; }
                else {
                    const auto z = ui::assets().zoneByArea(b.area);
                    if (!z.ok() || z.m->mapId != mapId || z.m->left == z.m->right) continue;
                    wy = z.m->left - b.x / 10000.0f * (z.m->left - z.m->right);
                    wx = z.m->top - b.y / 10000.0f * (z.m->top - z.m->bottom);
                }
                QuestBlip bp; bp.x = wx; bp.y = wy; bp.color = col; bp.kind = (ob.kind == questdb::kKill) ? 1 : 0; bp.entry = ob.id;
                blips.push_back(bp);
                if (blips.size() > 80) return;
            }
        }
    }
}

// Sounds of the frame: the session's events (loot money, quests, whispers, mail, invites), a level gained, a new
// target (hostile / friendly / neutral / lost) and the touch screen itself: a window opening or closing (NPC windows,
// the auction house, the menu), the tab turned (bags, spell book, quest log have their own), else a button's click.
void GameUi::soundEvents(w3n::GameSession& g, const Input& in, Output& out) {
    for (const char* e : g.sounds) out.sounds.push_back(e);
    g.sounds.clear();
    if (const w3n::WorldObject* me = g.objects.find(g.selfGuid())) {
        const uint32_t lv = me->level();
        if (soundLevel_ && lv > soundLevel_) out.sounds.push_back("levelup");
        if (lv) soundLevel_ = lv;
    }
    const uint64_t t = g.target();
    if (t != soundTarget_) {
        const w3n::WorldObject* o = t ? g.objects.find(t) : nullptr;
        if (!t) out.sounds.push_back("targetlost");
        else if (o && !o->self) {
            const int r = (int)g.reactionTo(*o);
            out.sounds.push_back(g.enemyLike(*o) ? "targethostile" : r >= (int)w3n::Rank::Friendly ? "targetfriend" : "targetneutral");
        }
        soundTarget_ = t;
    }
    const uint8_t p = (uint8_t)panel(g), tb = (uint8_t)tab_;
    auto panelSound = [](Panel q, bool open) -> const char* {
        switch (q) {
            case Panel::Vendor: case Panel::Gossip: case Panel::Quest: case Panel::Trainer: case Panel::Binder:
            case Panel::Wardrobe: case Panel::Bank: case Panel::Taxi: case Panel::Mail: case Panel::Trade:
                return open ? "npcopen" : "npcclose";
            case Panel::Auction: return open ? "auctionopen" : "auctionclose";
            case Panel::Menu: case Panel::Settings: return open ? "open" : "close";
            default: return nullptr;
        }
    };
    const char* ui = nullptr;
    if (soundPanel_ != 0xFF && p != soundPanel_) {
        ui = panelSound((Panel)p, true);
        if (!ui) ui = panelSound((Panel)soundPanel_, false);
    }
    if (!ui && soundTab_ != 0xFF && tb != soundTab_ && (clicked_ || (in.pad && in.pad->tabDelta))) {
        switch (tab_) {
            case Tab::Bags: ui = "bagsopen"; break;
            case Tab::Spells: ui = "spellsopen"; break;
            case Tab::Quests: ui = "questsopen"; break;
            default: ui = "tab"; break;
        }
    }
    if (!ui && clicked_) ui = "click";
    if (ui) out.sounds.push_back(ui);
    soundPanel_ = p;
    soundTab_ = tb;
}

GameUi::Output GameUi::updateInner(w3n::GameSession& g, const Input& in, bool walking) {
    Output out;
    const w3n::Life life = g.life();
    out.blockMove = life == w3n::Life::Dead;
    if (in.cfg) { ui::setLanguage(in.cfg->lang); bigText_ = in.cfg->bigText; windowEnlarged_ = in.cfg->enlargedWindows; }
    barsView_ = in.bars;
    craftTick(g, in);   // 6.38: Create All
    if (g.wardrobe.revision != wardrobeSeen_) {
        wardrobeSeen_ = g.wardrobe.revision;
        lookTarget_ = 0; lookDraft_.fill(0); lookPreset_ = 0; lookSlot_ = 0;
        lookPage_ = 0; dirty_ = true;
    }
    if (g.wardrobe.npc && g.wardrobe.loaded) {
        const auto& targets = g.wardrobe.targets;
        bool found = false;
        for (const auto& t : targets) if (t.guid == lookTarget_) { found = true; break; }
        if (!found) {
            lookTarget_ = targets.empty() ? 0 : targets.front().guid;
            lookDraft_.fill(0);
            if (!targets.empty()) lookDraft_ = targets.front().look;
            lookPage_ = 0; dirty_ = true;
        }
    }
    if (const uint32_t isp = g.takeItemPick()) {   // a spell that goes on an item (Disenchant, Pick Lock): which one?
        const std::vector<w3n::InvItem> ts = g.spellItemTargets(isp);
        if (ts.empty()) refuse(g, tr("No item to use this on.", "Не на что применить."), in.nowMs);
        else if (ts.size() == 1) g.castSpellOnItem(isp, ts[0].guid, in.nowMs);
        else { setTab(Tab::Bags); subBags_ = 0; useOnSpell_ = isp; useOnPick_ = true; page_ = 0; dirty_ = true; }
    }
    if (!gamePage_) {   // the debug page (console): the top-right corner comes back
        if (in.touched && in.touchY < 16 && in.touchX >= 260) { gamePage_ = true; dirty_ = true; }
        return out;
    }
    // a new vendor / quest window starts at its top
    if (g.vendor.open && g.vendor.npc != vendorNpc_) { vendorNpc_ = g.vendor.npc; vendorMode_ = 0; vendorSel_ = -1; vendorPage_ = 0; dirty_ = true; }
    if (!g.vendor.open) vendorNpc_ = 0;
    if (!g.trainer.open) trainerSel_ = -1;
    {
        uint32_t key = g.questDialog.open() ? ((uint32_t)g.questDialog.kind << 24) ^ g.questDialog.quest ^ (uint32_t)g.questDialog.npc : 0;
        if (key != questKey_) { questKey_ = key; questScroll_ = 0; rewardPick_ = -1; dirty_ = true; }
    }
    {   // stage-6 windows start fresh for every NPC / object
        uint64_t w = g.bank.open ? g.bank.npc : g.taxi.open ? g.taxi.npc : g.mail.open ? g.mail.box : g.auction.open ? g.auction.npc : 0;
        if (w != windowNpc_) {
            windowNpc_ = w;
            bankSel_ = -1; bankMode_ = 0; bankBagSel_ = -1; taxiSel_ = -1; mailSel_ = -1; mailView_ = 0; auctionMode_ = 0; auctionSel_ = -1;
            auctionSellItem_ = -1; page_ = 0;
            if (g.auction.open) g.listOwnAuctions(in.nowMs);
            dirty_ = true;
        }
    }
    // the last enemy we had selected (New 3DS: R + B)
    if (const w3n::WorldObject* t = g.objects.find(g.target()))
        if (g.enemyLike(*t)) lastHostile_ = g.target();
    if (phrases_ && (panel(g) != Panel::Tabs || tab_ != Tab::Chat)) phrases_ = false;   // a modal replaced the chat: no stale phrases eating nav / Circle
    touch(g, in, out);
    deathTab(g, in);
    autoTabs(g, in);
    if (kb_.on) {   // the on-screen keyboard: the character stands still, B closes it
        out.blockMove = out.blockJump = true;
        g.mover.stopAll(in.nowMs);
        if (in.pad && in.pad->cancel) closeKeyboard();
        return out;
    }
    float yaw;
    if (g.takeFacingRequest(&yaw)) { out.faceYaw = true; out.yaw = yaw; }
    const PadOut* p = in.pad;
    const bool new3ds = in.cfg && in.cfg->scheme == PadScheme::New3DS;
    if (p) {
        int set = p->set;   // New 3DS: the modifiers; Old 3DS: X cycled it
        if (set != shownSet_) { shownSet_ = set; dirty_ = true; }
    }
    if (p && p->compSet != shownCompSet_) {   // WoWVita: the rear touchpad's companion set came / went (the Orders page shows it)
        shownCompSet_ = p->compSet;
        dirty_ = true;
    }
    if (p) {   // WoWVita: a section becoming active moves the assignment window to its tier, so the window
               // always shows where a button press would bind; letting go leaves the tier (and the
               // window) as picked, and a tab tap while holding is not fought until the section changes
        const int section = p->compSet ? rearSetSection(p->compSet) : p->set ? 1 : 0;
        if (section && section != shownSection_ && (bindArmed_ || drag_.active)) {
            bindTier_ = section;
            dirty_ = true;
        }
        shownSection_ = section;
    }
    // The menu overlays live on the tabs: turning a tab, opening the target menu or the
    // START menu under an NPC window / confirm / death page / keyboard would change
    // something invisible that surfaces later. Those panels keep the keys to themselves.
    const Panel pnlNow = panel(g);
    const bool menuPanel = pnlNow == Panel::Tabs || pnlNow == Panel::Menu || pnlNow == Panel::Context ||
                           pnlNow == Panel::Buffs || pnlNow == Panel::Pet || pnlNow == Panel::Inspect ||
                           pnlNow == Panel::ItemInfo || pnlNow == Panel::SpellInfo;
    if (p && p->menu && menuPanel && !cancelPending()) { open_ = open_ == Panel::Menu ? Panel::Tabs : Panel::Menu; if (focusOn_) focusStale_ = true; ++focusGen_; dirty_ = true; }   // not over a bind/drag/card/ground spell
    if (p && p->freeCamera) out.freeCamera = true;
    if (p && p->tabDelta && menuPanel && !cancelPending()) {   // SELECT + D-pad left / right (not under a card/bind/drag/ground spell)
        std::vector<Tab> order = tabOrder();
        Tab cur = tab_ == Tab::Gear ? Tab::Bags : tab_;
        int k = 0;
        for (size_t i = 0; i < order.size(); ++i)
            if (order[i] == cur) k = (int)i;
        k = (k + p->tabDelta + (int)order.size()) % (int)order.size();
        setTab(order[k]);
        if (open_ != Panel::Tabs && open_ != Panel::Confirm) open_ = Panel::Tabs;
    }
    if (!walking || !p) return out;
    const Panel pnl = panel(g);
    if (p->jump && bindArmed_) { refuse(g, tr("That button is fixed: pick another", "Эта кнопка занята: выберите другую"), in.nowMs); out.blockJump = true; dirty_ = true; }
    else if (p->jump) {
        // Old 3DS: B closes the window; nobody jumps while dead. Cover first, as
        // Circle/Square have it: B under a drag / item card cancels that, and
        // declines or closes nothing it was covering.
        if (!new3ds && drag_.active) { if (press_.active) press_.cancelled = true; drag_ = Drag(); out.blockJump = true; }
        else if (!new3ds && card_) { card_ = false; out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Loot) { g.closeLoot(in.nowMs); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Wardrobe) { g.closeWardrobe(); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Gossip) { g.closeGossip(); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Quest) { g.closeQuestDialog(in.nowMs); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Vendor) { g.closeVendor(); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Trainer) { g.closeTrainer(); out.blockJump = true; }
        else if (!new3ds && pnl == Panel::Invite) {
            // whichever question is up, as Circle declines it: a duel, a group
            // invite, or a guild invite (the group answer alone left the other
            // two standing)
            if (g.duel.challenged || g.duel.asked) g.answerDuel(false, in.nowMs);
            else if (!g.groupInviteFrom.empty()) g.answerGroupInvite(false, in.nowMs);
            else g.answerGuildInvite(false, in.nowMs);
            out.blockJump = true;
        }
        if (life == w3n::Life::Dead) out.blockJump = true;
        dirty_ = true;
    }
    if (p->cancel) {
        // WoWVita: a window with a Back button goes back (as tapping it) - only with nothing else to cancel first,
        // and only when that button belongs to the page as it stands: a back button from a stale draw
        // (the panel changed under it) must not fire its old action on the new page.
        const Button* back = nullptr;
        if (!drag_.active && !bindArmed_ && !place_.on && !card_ && !kb_.on && backButtonUp(g))
            for (const Button& b : buttons_)
                if (b.back && hit(b.cx(), b.cy()) == &b) { back = &b; break; }
        if (back) { const Act a = back->act; const int arg = back->arg; doAction(g, in, a, arg, out); }
        else cancelAction(g, in);
        dirty_ = true;
    }
    if (p->interact && bindArmed_) { refuse(g, tr("That button is fixed: pick another", "Эта кнопка занята: выберите другую"), in.nowMs); dirty_ = true; }
    else if (p->interact) { interactAction(g, in, out); dirty_ = true; }
    if (p->context && menuPanel && !cancelPending()) { open_ = open_ == Panel::Context ? Panel::Tabs : Panel::Context; if (focusOn_) focusStale_ = true; ++focusGen_; dirty_ = true; }
    if (p->chat) openChat(g, in, out);
    if (p->nextTarget) {
        uint64_t t = g.pickTarget(in.pos, in.yaw, 50.0f, g.target(), in.nowMs);
        if (t) g.setTarget(t, in.nowMs);
        dirty_ = true;
    }
    if (p->clearTarget && bindArmed_) {   // Triangle held into an armed bind: fixed, not a target clear
        refuse(g, tr("That button is fixed: pick another", "Эта кнопка занята: выберите другую"), in.nowMs); dirty_ = true;
    } else if (p->clearTarget) { g.setTarget(0, in.nowMs); aim_ = 0; dirty_ = true; }   // 7.26: Old 3DS Y tap
    if (p->toggleAttack || p->attack) { pressSpell(g, w3n::kSpellAttack, in, out); dirty_ = true; }
    if (p->pageDelta && in.bars) {
        in.bars->turnPage(p->pageDelta);
        hint("Hotbar page " + std::to_string(in.bars->page + 1) + "/" + std::to_string(ActionLayout::kPages), in.nowMs);
    }
    // targeting modes (New 3DS L / R)
    if (p->aiming) {
        uint64_t a = aimUnit(g, in, p->aimYaw, p->mode == PadOut::Enemy);
        if (a != aim_) { aim_ = a; dirty_ = true; }
    } else if (p->mode == PadOut::None && p->released == PadOut::None) {
        aim_ = 0;
    }
    if (p->released != PadOut::None) {
        if (aim_) g.setTarget(aim_, in.nowMs);
        aim_ = 0;
        dirty_ = true;
    }
    if (p->lastHostile) {
        const w3n::WorldObject* o = g.objects.find(lastHostile_);
        if (o && !o->dead()) g.setTarget(lastHostile_, in.nowMs);
        else refuse(g, "No recent enemy", in.nowMs);
    }
    if (p->assist) {
        uint64_t tt = g.targetOf(g.target());
        if (tt) g.setTarget(tt, in.nowMs);
        else refuse(g, "Your target has no target", in.nowMs);
    }
    if (p->selfTarget) g.setTarget(g.selfGuid(), in.nowMs);
    if (p->partyPick >= 0) {   // stage 5.17: L + D-pad up/right/down/left = party member 1..4 (else the next friend)
        if (p->partyPick < (int)g.party.members.size()) g.setTarget(g.party.members[p->partyPick].guid, in.nowMs);
        else if (!g.party.inGroup) { uint64_t t = cycleUnits(g, in, false); if (t) g.setTarget(t, in.nowMs); }
        dirty_ = true;
    }
    if (p->cycle && bindArmed_ && p->mode == PadOut::None) {   // bare Triangle while binding: fixed, not next enemy
        refuse(g, tr("That button is fixed: pick another", "Эта кнопка занята: выберите другую"), in.nowMs);
        dirty_ = true;
    } else if (p->cycle) {
        uint64_t t = cycleUnits(g, in, p->mode != PadOut::Friend, p->cycleDir);
        if (t) g.setTarget(t, in.nowMs);
        dirty_ = true;
    }
    if (p->slot >= 0 && !p->cancel) useSlot(g, in, p->slot, out);   // Circle + D-pad: the cancel, not the slot too
    if (p->compSlot >= 0 && !p->cancel) useCompanionKey(g, in, p->compSlot, out);
    return out;
}

// WoWVita (#267): a companion order or emote, performed as its page performs it, from whichever set it is bound to
void GameUi::runOrderEmote(w3n::GameSession& g, const Input& in, int cmd, int filter) {
    if (cmd >= kCompCmdCount) {   // an emote bound like an order
        const int id = companionEmoteId(cmd - kCompCmdCount);
        if (id >= 1000) {   // sit / sleep toggle, as on the page
            const w3n::WorldObject* me = g.selfObject();
            const bool down = me && me->standState() != 0;
            g.setStandState(down ? 0 : id == 1003 ? 3 : 1, in.nowMs);
        } else if (id > 0) g.textEmote((uint32_t)id, in.nowMs);
        dirty_ = true;
        return;
    }
    const std::string line = companionCommand(cmd, filter, in.offline);
    if (line.empty()) return;
    g.sendChat(0, line, "", in.nowMs);   // (say: a dot command is the server's, nobody hears it)
    companionSent_ = line;
    dirty_ = true;
}

// WoWVita (#267): a button pressed while a rear key section is active: binds what the assignment
// window has armed (an order/emote from its page, or a spell/item/pet action), or uses the bound
// thing, whatever kind it is
void GameUi::useCompanionKey(w3n::GameSession& g, const Input& in, int slot, Output& out) {
    if (!in.compKeys || slot < 0 || slot >= kCompKeySlots) return;
    const std::string where = std::string(companionSetName(slot / kCompKeyButtons + 1)) + "+" + padButtonGlyph(slot % kCompKeyButtons);
    if (bindArmed_) {
        if (!bindTierGuard(in, rearSetSection(slot / kCompKeyButtons + 1))) return;
        const std::string what = actionName(g, bindWhat_);
        in.compKeys->bind(slot, compKeyOf(bindWhat_));
        bindArmed_ = false;
        out.compKeysChanged = true;
        hint(in.compKeys->at(slot).empty() ? tr("Cleared ", "Очищено: ") + where
                                           : what + tr(" bound to ", " назначено на ") + where, in.nowMs);
        dirty_ = true;
        return;
    }
    const CompanionKey& k = in.compKeys->at(slot);
    if (k.empty()) {
        hint(tr("Empty companion key: hold L2 / R2 on the Orders page (or Chat > More > Emotes), tap one, press a button",
                "Пустая клавиша: удерживайте L2 / R2 на странице приказов (или Чат > Ещё > Эмоции), выберите, нажмите кнопку"), in.nowMs);
        return;
    }
    if (k.kind == 0) { runOrderEmote(g, in, k.cmd, k.filter); return; }
    if (k.kind == ActionSlot::Spell) {
        pressSpell(g, k.id, in, out);
    } else if (k.kind == ActionSlot::Item) {
        w3n::InvItem it;
        if (!in.bars || !in.bars->findItem(g, k.id, &it)) refuse(g, "None left: " + g.itemName(k.id), in.nowMs);
        else if (uint32_t gs = g.itemGroundSpell(k.id)) beginPlace(g, in, gs, k.id, out);
        else useItemFaced(g, it, in, out);
    } else if (k.kind == ActionSlot::PetCmd) {
        doAction(g, in, Act::PetCommand, (int)k.id, out);
    } else if (k.kind == ActionSlot::PetSpell) {
        doAction(g, in, Act::PetCast, (int)k.id, out);
    }
    dirty_ = true;
}

void GameUi::questPrimary(w3n::GameSession& g, const Input& in) {
    const w3n::QuestDialog& d = g.questDialog;
    switch (d.kind) {
        case w3n::QuestDialog::Kind::Details: g.acceptQuest(in.nowMs); break;
        case w3n::QuestDialog::Kind::RequestItems: g.continueQuest(in.nowMs); break;
        case w3n::QuestDialog::Kind::OfferReward:
            if (!d.choices.empty() && rewardPick_ < 0) refuse(g, "Choose a reward first (tap it)", in.nowMs);
            else g.completeQuest((size_t)std::max(0, rewardPick_), in.nowMs);
            break;
        case w3n::QuestDialog::Kind::List:
            if (!d.list.empty()) g.chooseQuest(d.npc, d.list[0], in.nowMs);
            break;
        default: break;
    }
}

std::vector<int> GameUi::trainerRows(const w3n::GameSession& g) const {
    std::vector<int> rows;
    for (size_t i = 0; i < g.trainer.spells.size(); ++i)
        if (trainerAll_ || g.trainer.spells[i].state != 2) rows.push_back((int)i);
    // learnable first, then not yet, then known; by level inside
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        const w3n::TrainerSpell &x = g.trainer.spells[a], &y = g.trainer.spells[b];
        int ka = x.state == 0 ? 0 : x.state == 1 ? 1 : 2, kb = y.state == 0 ? 0 : y.state == 1 ? 1 : 2;
        return ka != kb ? ka < kb : x.reqLevel < y.reqLevel;
    });
    return rows;
}

void GameUi::doAction(w3n::GameSession& g, const Input& in, Act act, int arg, Output& out) {
    clicked_ = true;
    const uint32_t now = in.nowMs;
    dirty_ = true;
    switch (act) {
        case Act::Tab: {   // a tab pressed over an NPC window: the window closes and the tab opens (it only changed the tab underneath before)
            // A modal panel owns the screen until it is answered or closed its own way:
            // a tab tap under it is ignored, never a switch of the tab underneath (and
            // never an implicit cancel - declining an invite, passing a roll or dropping
            // a trade by tapping a tab would be its own surprise).
            const Panel mp = panel(g);
            if (mp == Panel::Confirm || mp == Panel::Invite || mp == Panel::Roll || mp == Panel::Trade ||
                mp == Panel::Loot || mp == Panel::Book || mp == Panel::Keyboard || mp == Panel::Binder ||
                mp == Panel::Death || mp == Panel::ItemInfo || mp == Panel::SpellInfo || mp == Panel::Wardrobe)
                break;
            for (int i = 0; i < 3; ++i) {
                const Panel pp = panel(g);
                if (pp != Panel::Gossip && pp != Panel::Vendor && pp != Panel::Trainer && pp != Panel::Quest && pp != Panel::Bank &&
                    pp != Panel::Taxi && pp != Panel::Mail && pp != Panel::Auction && pp != Panel::Stable) break;
                cancelAction(g, in);
            }
            setTab((Tab)arg);
            break;
        }
        case Act::Enlarge:
            // One switch controls the large layout for every hotbar page and its submenus.
            // #184: it is a saved preference (pad.txt 'bigwindows'), not session state, so it
            // survives logout to character select, re-entering the world, and restarts.
            windowEnlarged_ = !windowEnlarged_;
            if (in.cfg) { in.cfg->enlargedWindows = windowEnlarged_; out.configChanged = true; }
            break;
        case Act::Pin: pinned_ = !pinned_; hint(pinned_ ? tr("Tab pinned: no automatic switching", "Вкладка закреплена: без автопереключения")
                                                     : tr("Tabs switch with combat again", "Вкладки снова переключаются по бою"), now); break;
        case Act::SubView: {
            const bool bagChip = tab_ == Tab::Bags && arg == 10;   // the bag filter is view, not a sub-page: its repeats queue and the focus stays
            if (!bagChip) ++focusGen_;   // a new sub-page: a queued press from the old one must not fire here
            bindArmed_ = false;
            useOnPick_ = false; useOnSpell_ = 0;
            if (tab_ == Tab::Bags && arg == 10) cycleBagFilter(g);   // 6.95: the bag chip
            else if (tab_ == Tab::Bags) { subBags_ = arg; selected_ = page_ = 0; }
            else if (tab_ == Tab::Spells) { subSpells_ = arg; page_ = 0; talentSel_ = -1; skillSel_ = 0; craftPick_ = false; }
            else if (tab_ == Tab::Social) {
                subSocial_ = arg; socialSel_ = -1; page_ = 0;
                if (!in.offline && arg == 1) g.requestGuildRoster(now);
                if (!in.offline && arg >= 2 && !g.friendsSeen) g.requestFriendList(now);
            } else if (tab_ == Tab::Settings) {
                subSettings_ = arg;
                if (focusOn_) {   // land on the new page's sub-tab: the pinned More / overview
                                  // button and the "< ..." back button share one rect, so keeping
                                  // the old focus spot put it on the inverse action
                    const int t = arg == 5 ? 2 : arg == 6 ? 0 : arg;
                    if (t >= 0 && t < 5) { focusX_ = 2 + t * (320 / 5) + (320 / 5 - 2) / 2; focusY_ = kTop + 2 + 9; }
                }
            }
            else if (tab_ == Tab::Quests) { logView_ = arg; page_ = 0; }
            if (focusOn_ && tab_ != Tab::Settings && !bagChip) focusStale_ = true;   // Settings lands on its sub-tab above
            if (tab_ == Tab::Settings) { focusSig_ = pageSignature(g, false); viewSig_ = pageSignature(g, false, false, true); backSig_ = pageSignature(g, false, true, true); focusSigInit_ = true; }   // adopted: draw must not re-land the focus SubView just placed
            break;
        }
        case Act::TargetUnit:
            if (arg >= 0 && arg < (int)rows_.size() && rows_[arg]) g.setTarget(rows_[arg], now);
            break;
        case Act::CancelCast: g.cancelCast(now); break;
        case Act::ConfirmYes: {
            open_ = confirmReturn_ == Panel::Confirm ? Panel::Tabs : confirmReturn_;
            // The question was about one target: if the selection/list/price moved
            // under it, Yes cancels instead of acting on whatever took its place.
            if (confirmBound_ && confirmTargetKey(g, confirmAct_, confirmArg_) != confirmKey_) break;
            confirmed_ = true;
            doAction(g, in, confirmAct_, confirmArg_, out);
            confirmed_ = false;
            break;
        }
        case Act::ConfirmNo: open_ = confirmReturn_ == Panel::Confirm ? Panel::Tabs : confirmReturn_; break;
        case Act::Release: g.releaseSpirit(now); break;
        case Act::Reclaim: {
            std::string why = g.interact(0, in.pos, now);
            if (!why.empty()) refuse(g, why, now);
            break;
        }
        case Act::ResAccept: g.answerResurrect(true, now); break;
        case Act::ResDecline: g.answerResurrect(false, now); break;
        case Act::HealerTalk: {   // 6.82
            std::string why = g.talkToHealer(in.pos, now);
            if (!why.empty()) refuse(g, why, now);
            break;
        }
        case Act::HealerYes: g.acceptSpiritHealer(now); break;
        case Act::HealerNo: g.spiritHealerConfirm = 0; break;
        case Act::LootEquip:
            if (arg >= 0 && arg < (int)g.lootWindow.items.size()) {
                if (arg < 16 && lootSingle_[arg]) g.companionLootGive(lootSingle_[arg], g.lootWindow.items[(size_t)arg].slot, true, now);
                else lootPick_ = arg;
            }
            break;
        case Act::LootPickGo:
            if (lootPick_ >= 0 && lootPick_ < (int)g.lootWindow.items.size() && arg >= 0 && arg < (int)g.companionGearCache.size())
                g.companionLootGive(g.companionGearCache[(size_t)arg].guid, g.lootWindow.items[(size_t)lootPick_].slot, true, now);
            lootPick_ = -1;
            break;
        case Act::LootPickClose: lootPick_ = -1; break;
        case Act::LootPick: break;
        case Act::LootItem: g.takeLoot((size_t)arg, now); break;
        case Act::LootMoney: g.takeLootMoney(now); break;
        case Act::LootAll: g.takeAllLoot(now); break;
        case Act::LootClose: g.closeLoot(now); break;
        case Act::GossipOption:
            if (arg >= 0 && arg < (int)g.gossip.options.size() && g.gossip.options[(size_t)arg].coded) {
                // a coded option asks for its entry first (the original's password box)
                const uint64_t npc = g.gossip.npc;
                const std::string hint = g.gossip.options[(size_t)arg].text;
                askText(in, hint, "", false, [npc, arg](w3n::GameSession& gg, uint32_t n, const std::string& code) {
                    if (gg.gossip.open && gg.gossip.npc == npc) gg.selectGossip((size_t)arg, n, code);
                });
            } else g.selectGossip((size_t)arg, now);
            break;
        case Act::GossipQuest: g.selectGossipQuest((size_t)arg, now); break;
        case Act::GossipClose: g.closeGossip(); break;
        case Act::VendorMode: vendorMode_ = arg; vendorSel_ = -1; vendorPage_ = 0; break;
        case Act::VendorPick:
            if (arg == vendorSel_ && vendorMode_ < 2) doAction(g, in, Act::ItemInfo, vendorMode_ == 0 ? 1 : 2, out);
            vendorSel_ = arg;
            break;
        case Act::VendorBuy:
            if (vendorSel_ >= 0 && vendorSel_ < (int)g.vendor.items.size()) g.buyItem((size_t)vendorSel_, (uint32_t)arg, now);
            break;
        case Act::VendorSell: {
            std::vector<w3n::InvItem> items = sellable(g);
            if (vendorSel_ < 0 || vendorSel_ >= (int)items.size()) break;
            const w3n::ItemInfo* info = g.itemInfoIfKnown(items[vendorSel_].entry);
            if (info && info->quality >= 3 && !confirmed_) {   // rare and better: ask first
                confirm(std::string(tr("Sell ", "Продать ")) + g.itemName(items[vendorSel_].entry) + "?", Act::VendorSell, 0, confirmTargetKey(g, Act::VendorSell, 0));
                break;
            }
            g.sellItem(items[vendorSel_], now);
            vendorSel_ = -1;
            break;
        }
        case Act::VendorSellJunk: {   // 6.95: all grey items of the bags
            std::vector<w3n::InvItem> items = sellable(g);
            std::vector<w3n::InvItem> junk;
            uint32_t total = 0;
            for (const w3n::InvItem& it : items) {
                const w3n::ItemInfo* ji = g.itemInfoIfKnown(it.entry);
                if (ji && !ji->missing && ji->quality == 0 && g.sellValue(it)) { junk.push_back(it); total += g.sellValue(it); }
            }
            if (junk.empty()) break;
            if (!confirmed_ && junk.size() > 1) {
                char b[96];
                snprintf(b, sizeof b, "%s %u (%u%s %u%s %u%s)?", tr("Sell grey items:", "Продать хлам:"), (unsigned)junk.size(),
                         (unsigned)(total / 10000), "g", (unsigned)(total / 100 % 100), "s", (unsigned)(total % 100), "c");
                confirm(b, Act::VendorSellJunk, 0, confirmTargetKey(g, Act::VendorSellJunk, 0));
                break;
            }
            for (const w3n::InvItem& it : junk) g.sellItem(it, now);
            vendorSel_ = -1;
            break;
        }
        case Act::VendorBuyback: {
            std::vector<w3n::BuybackItem> bb = g.buybackItems();
            if (vendorSel_ >= 0 && vendorSel_ < (int)bb.size()) { g.buybackItem(bb[vendorSel_], now); vendorSel_ = -1; }
            break;
        }
        case Act::VendorRepair: {
            // Repair-all pays item by item until the money runs out, so a quote
            // past the purse (or no quote at all) must never spend silently on
            // a partial repair: ask, saying so. A reputation discount can only
            // lower the "up to" quote, so this stays a question, not a refusal.
            const int64_t cost = g.repairAllCost();
            if (!confirmed_ && (cost < 0 || cost > (int64_t)g.money())) {
                confirm(cost < 0 ? std::string(tr("Repair price unknown: it may fix only some items, spending what you have. Repair?",
                                                  "Цена ремонта неизвестна: починят лишь часть вещей, потратив ваши деньги. Ремонтировать?"))
                                 : ui::trFormat("Repair up to %s is more than you have: it may fix only some items, spending it all. Repair?",
                                                "Ремонт до %s дороже ваших денег: починят лишь часть вещей, потратив всё. Ремонтировать?",
                                                {w3n::moneyText((uint32_t)cost).c_str()}),
                        Act::VendorRepair, 0, confirmTargetKey(g, Act::VendorRepair, 0));
                break;
            }
            g.repairAll(now);
            break;
        }
        case Act::VendorCompRepair:
            if (!in.offline) break;
            vendorMode_ = arg ? 3 : 0; vendorPage_ = 0;
            g.companionRepairQuotes.clear();
            if (arg) {
                g.companionRepair(0, false, now);
                for (const auto& v : g.party.members) g.companionRepair(v.guid, false, now);
            }
            break;
        case Act::VendorCompPage: vendorPage_ = std::max(0, vendorPage_ + arg); break;
        case Act::VendorCompPay:
            if (!in.offline) break;
            if (!confirmed_) { confirm(tr("Repair equipped companion gear?", "Отремонтировать снаряжение спутников?"), Act::VendorCompPay, arg, confirmTargetKey(g, Act::VendorCompPay, arg)); break; }
            if (arg == -1) g.companionRepair(0, true, now);
            else if (arg >= 0 && arg < (int)g.party.members.size()) g.companionRepair(g.party.members[arg].guid, true, now);
            g.companionRepairQuotes.clear();
            g.companionRepair(0, false, now);
            for (const auto& v : g.party.members) g.companionRepair(v.guid, false, now);
            break;
        case Act::VendorClose: g.closeVendor(); break;
        case Act::TrainerPick: trainerSel_ = arg; break;
        case Act::TrainerTrain: if (trainerSel_ >= 0) g.trainSpell((size_t)trainerSel_, now); break;
        case Act::TrainerClose: g.closeTrainer(); break;
        case Act::TrainerFilter: trainerAll_ = !trainerAll_; page_ = 0; trainerSel_ = -1; break;   // the filter may hide the pick: Train must not teach it unseen
        case Act::BinderYes: g.acceptBinder(now); break;
        case Act::BinderNo: g.binderConfirm = 0; break;
        case Act::InfoBack: open_ = (infoReturn_ == Panel::ItemInfo || infoReturn_ == Panel::SpellInfo) ? Panel::Tabs : infoReturn_; break;
        case Act::BuffPick:
            buffSel_ = (uint32_t)arg;
            if (panel(g) != Panel::Buffs) { infoReturn_ = open_; infoSpell_ = (uint32_t)arg; open_ = Panel::SpellInfo; }
            break;
        case Act::BuffCancel: if (buffSel_ && g.cancelAura(buffSel_, now)) buffSel_ = 0; break;
        case Act::RollVote: g.rollLoot(0, (uint8_t)arg, now); break;   // 6.88
        case Act::InviteYes:
            if (g.duel.challenged) g.answerDuel(true, now);
            else if (!g.groupInviteFrom.empty()) g.answerGroupInvite(true, now);
            else g.answerGuildInvite(true, now);
            break;
        case Act::InviteNo:
            if (g.duel.challenged || g.duel.asked) g.answerDuel(false, now);
            else if (!g.groupInviteFrom.empty()) g.answerGroupInvite(false, now);
            else g.answerGuildInvite(false, now);
            break;
        case Act::InspectSlot: {
            Button b{};
            b.infoKind = 1;
            b.infoId = (uint32_t)arg;
            showInfo(g, b);
            break;
        }
        case Act::ItemInfo: {
            infoReturn_ = open_;
            itemTipScroll_ = 0;
            infoEntry_ = 0;
            infoItem_ = w3n::InvItem();
            if (arg == 0) {   // the selected bag / gear item
                std::vector<w3n::InvItem> items = listed(g);
                if (selected_ >= 0 && selected_ < (int)items.size()) { infoItem_ = items[selected_]; infoEntry_ = infoItem_.entry; }
            } else if (arg == 1 && vendorSel_ >= 0 && vendorSel_ < (int)g.vendor.items.size()) {
                infoEntry_ = g.vendor.items[vendorSel_].entry;
            } else if (arg == 2) {
                std::vector<w3n::InvItem> items = sellable(g);
                if (vendorSel_ >= 0 && vendorSel_ < (int)items.size()) { infoItem_ = items[vendorSel_]; infoEntry_ = infoItem_.entry; }
            } else if (arg >= 100 && arg - 100 < (int)g.questDialog.choices.size()) {
                infoEntry_ = g.questDialog.choices[arg - 100].item;
            } else if (arg == 999 && press_.button.infoId) {   // a quest's fixed reward / wanted item: its line
                infoEntry_ = press_.button.infoId;
            }
            infoReturn_ = Panel::Tabs;
            if (infoEntry_) card_ = true;   // 6.91: the mini window, not a page of its own
            break;
        }
        case Act::AmmoPick:
            setTab(Tab::Bags);   // through setTab: a bind/drag/picker/focus generation must not ride along unseen
            subBags_ = 0; bagFilter_ = -1;
            selected_ = page_ = 0; selTapped_ = false;
            moveOpen_ = splitOpen_ = false;
            dirty_ = true;
            break;
        case Act::AmmoClear: g.setAmmo(0, now); break;
        case Act::ItemCard: openCard((uint32_t)arg); break;   // 6.91
        case Act::ItemTipScroll: itemTipScroll_ = std::max(0, itemTipScroll_ + arg); break;
        case Act::CardClose: card_ = false; break;
        case Act::CardLink: {   // 6.94: "|cffRRGGBB|Hitem:ENTRY:0:0:0|h[Name]|h|r" (the 1.12 form) at the start of a chat message
            const uint32_t entry = infoEntry_;
            card_ = false;
            if (!entry) break;
            const w3n::ItemInfo* info = g.itemInfo(entry);
            static const char* kQ[] = {"9d9d9d", "ffffff", "1eff00", "0070dd", "a335ee", "ff8000", "e5cc80"};
            const unsigned q = info && info->quality < 7 ? (unsigned)info->quality : 1u;
            const std::string name = g.itemName(entry);
            const std::string link = std::string("|cff") + kQ[q] + "|Hitem:" + std::to_string(entry) + ":0:0:0|h[" + name + "]|h|r";
            openChat(g, in, out, "", link);
            break;
        }
        case Act::SpellPick:
            infoReturn_ = open_;
            infoSpell_ = (uint32_t)arg;
            open_ = Panel::SpellInfo;
            break;
        case Act::QuestPick:
            if (arg >= 0 && arg < (int)g.questDialog.list.size()) g.chooseQuest(g.questDialog.npc, g.questDialog.list[arg], now);
            break;
        case Act::QuestAccept: g.acceptQuest(now); break;
        case Act::QuestContinue: g.continueQuest(now); break;
        case Act::QuestComplete:
            if (!g.questDialog.choices.empty() && rewardPick_ < 0) refuse(g, "Choose a reward first.", now);
            else g.completeQuest((size_t)std::max(0, rewardPick_), now);
            break;
        case Act::QuestReward:   // 6.91: choosing a reward shows it too
            rewardPick_ = arg;
            if (arg >= 0 && arg < (int)g.questDialog.choices.size()) openCard(g.questDialog.choices[arg].item);
            break;
        case Act::QuestClose: g.closeQuestDialog(now); break;
        case Act::QuestScroll: questScroll_ = std::max(0, questScroll_ + arg); break;
        case Act::LogSelect: logSel_ = arg; logView_ = 1; questScroll_ = 0; break;
        case Act::SkillPick: skillSel_ = skillSel_ == (uint32_t)arg ? 0 : (uint32_t)arg; break;
        case Act::SkillHeader: skillFolded_ ^= 1u << arg; page_ = 0; break;
        case Act::SkillAbandon: {   // (the server lets only the professions go: SKILL_FLAG_UNLEARNABLE, anything else is reported as a cheat)
            const w3n::SkillLine* sl = skillSel_ ? g.skills.find(skillSel_) : nullptr;
            if (!sl || sl->category != 11) break;
            if (!confirmed_) {
                confirm(std::string(tr("Unlearn ", "Забыть навык «")) + sl->name + tr("? Its progress is lost.", "»? Прогресс будет потерян."),
                        Act::SkillAbandon, 0, confirmTargetKey(g, Act::SkillAbandon, 0));
                break;
            }
            g.unlearnSkill(skillSel_, now);
            skillSel_ = 0;
            break;
        }
        case Act::TalentWipe: g.acceptTalentWipe(now); break;
        case Act::LogBack: logView_ = 0; page_ = 0; break;
        case Act::LogReputation: logView_ = 2; page_ = 0; break;
        case Act::TrackQuest: {   // Track/Untrack: tracker membership only (#185)
            std::vector<w3n::QuestLogEntry> log = g.questLog();
            if (logSel_ >= 0 && logSel_ < (int)log.size()) {
                if (!questwatch::toggleTracked(watch_, log[logSel_].id))
                    hint(tr("Only 5 quests can be followed.", "Следить можно за 5 заданиями."), now);
            }
            break;
        }
        case Act::CompassQuest: {   // compass button: the single compass target only, separate from tracking
            std::vector<w3n::QuestLogEntry> log = g.questLog();
            if (logSel_ >= 0 && logSel_ < (int)log.size())
                questwatch::toggleCompass(compassQuest_, log[logSel_].id);
            break;
        }
        case Act::LogAbandon: {
            std::vector<w3n::QuestLogEntry> log = g.questLog();
            if (logSel_ < 0 || logSel_ >= (int)log.size()) break;
            const w3n::QuestLogEntry& e = log[logSel_];
            if (!confirmed_) {
                confirm(std::string(tr("Abandon \"", "Отказаться от «")) + ui::trText(g.questTitle(e.id)) + tr("\"?", "»?"), Act::LogAbandon, 0, confirmTargetKey(g, Act::LogAbandon, 0));
                break;
            }
            g.abandonQuest(e.slot, now);
            watch_.remove(e.id);
            if (compassQuest_ == e.id) compassQuest_ = 0;
            logView_ = 0;
            break;
        }
        case Act::MoveItem: moveOpen_ = !moveOpen_; splitOpen_ = false; break;
        case Act::SplitItem: {
            std::vector<w3n::InvItem> items = listed(g);
            splitOpen_ = !splitOpen_;
            moveOpen_ = false;
            if (selected_ >= 0 && selected_ < (int)items.size()) splitCount_ = std::max<int>(1, (int)items[selected_].count / 2);
            break;
        }
        case Act::SplitStep: splitCount_ = std::max(1, splitCount_ + arg); break;
        case Act::SplitDo: {
            std::vector<w3n::InvItem> items = listed(g);
            if (selected_ >= 0 && selected_ < (int)items.size()) g.splitItem(items[selected_], (uint32_t)splitCount_, now);
            splitOpen_ = false;
            break;
        }
        case Act::MoveTo: {
            std::vector<w3n::InvItem> items = listed(g);
            if (selected_ >= 0 && selected_ < (int)items.size()) g.moveItemToBag(items[selected_], (uint8_t)arg, now);
            moveOpen_ = false;
            break;
        }
        case Act::SelectItem:   // a second tap on the selected item shows its tooltip (stage 5.15)
            if (arg == selected_ && selTapped_) doAction(g, in, Act::ItemInfo, 0, out);
            selected_ = arg;
            selTapped_ = true;
            moveOpen_ = false;
            splitOpen_ = false;
            break;
        case Act::PagePrev:
        case Act::PageNext: {
            const int d = act == Act::PageNext ? 1 : -1;
            const Panel pp = panel(g);
            if (pp == Panel::Vendor) { vendorPage_ = std::max(0, vendorPage_ + d); vendorSel_ = -1; }
            else {
                page_ = std::max(0, page_ + d);
                // the action buttons must not act on a selection the page turn hid
                if (pp == Panel::Trainer) trainerSel_ = -1;
                else if (pp == Panel::Bank) { bankSel_ = -1; bankBagSel_ = -1; }
                else if (pp == Panel::Taxi) taxiSel_ = -1;   // Fly must not fly to the hidden destination
                else if (pp == Panel::Trade) tradeSel_ = -1;   // Offer must not offer the hidden item
                else if (pp == Panel::Auction) { auctionSel_ = -1; auctionSellItem_ = -1; }   // Bid / Cancel / Create likewise
                else if (pp == Panel::Tabs && tab_ == Tab::Social) socialSel_ = -1;
            }
            break;
        }
        case Act::BarCell: useSlot(g, in, arg, out); break;
        case Act::CompCell: bindCompCell(g, in, arg, out); break;   // WoWVita: a rear tier's cell in the window
        case Act::BindTier:   // WoWVita: the assignment window's tier tab (a greyed tier has no region)
            if (arg >= 1 && arg <= 3 && tierEnabled(in, arg)) bindTier_ = arg;
            break;
        case Act::BindSpell:
            if (g.spellNames.passive((uint32_t)arg)) {   // 6.95: passives are never bound
                hint(tr("Passive: cannot be put on a bar", "Пассивное: нельзя поставить на панель"), now);
                break;
            }
            armBind(in, {ActionSlot::Spell, (uint32_t)arg});
            hint("Press a button (or tap a bar cell) for " + g.spellNames.name((uint32_t)arg), now);
            break;
        case Act::ClearSlot:
            armBind(in, ActionSlot());
            hint(tr("Press the button (or tap the cell) to clear", "Нажмите кнопку (или ячейку), чтобы очистить"), now);
            break;
        case Act::MenuItem:
            if (arg == 9 && !confirmed_) { confirm(tr("Quit the game?", "Выйти из игры?"), Act::MenuItem, 9); break; }
            if (arg == 13 && !confirmed_) { confirm(tr("Log out to the character list?", "Выйти к списку персонажей?"), Act::MenuItem, 13); break; }
            open_ = Panel::Tabs;
            switch (arg) {
                case 0: setTab(Tab::Chat); openChat(g, in, out); break;
                case 1: setTab(Tab::Bags); subBags_ = 0; break;
                case 2: setTab(Tab::Bags); subBags_ = 1; break;
                case 3: setTab(Tab::Spells); break;
                case 4: setTab(Tab::Quests); logView_ = 0; break;
                case 5: open_ = Panel::Buffs; buffSel_ = 0; break;
                case 6: setTab(Tab::Settings); break;
                case 8: gamePage_ = false; out.showDebug = true; break;
                case 9: out.quit = true; break;
                case 13: out.characters = true; break;
                case 10: setTab(Tab::Map); break;
                case 11: setTab(Tab::Social); break;
                case 12: open_ = Panel::Pet; petFeedList_ = false; petSel_ = -1; break;
            }
            selected_ = page_ = 0;
            break;
        case Act::ContextItem:
            open_ = Panel::Tabs;
            switch (arg) {
                case 0: pressSpell(g, w3n::kSpellAttack, in, out); break;
                case 1: interactAction(g, in, out); break;
                case 2: { uint64_t t = g.targetOf(g.target()); if (t) g.setTarget(t, now); break; }
                case 3: {
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    if (t && t->type == w3n::ObjType::Player && !t->name.empty()) {
                        const std::string nm = t->name;
                        askText(in, std::string(tr("Whisper to ", "Шёпот: ")) + nm, "", false, [nm](w3n::GameSession& gg, uint32_t n, const std::string& text) {
                            if (!text.empty()) { gg.lastWhisperTo = nm; gg.sendChat(w3n::Chat::Whisper, text, nm, n); }
                        });
                    }
                    break;
                }
                case 4: g.setTarget(0, now); break;
                case 5: case 6: case 7: {   // stage 5.17: party
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    std::string nm = t ? (t->name.empty() ? g.objects.nameOf(t->guid) : t->name) : std::string();
                    if (!t || t->type != w3n::ObjType::Player || nm.empty()) { refuse(g, "Target a player first", now); break; }
                    if (arg == 5) g.inviteToGroup(nm, now);
                    else if (arg == 6) g.uninvite(nm, now);
                    else g.promoteLeader(t->guid, now);
                    break;
                }
                case 8: g.leaveGroup(now); break;
                case 9: {   // multiplayer trade
                    if (in.offline) { refuse(g, "Use the companion Gear menu instead", now); break; }
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    if (t && t->type == w3n::ObjType::Player && !t->self) g.proposeTrade(t->guid, now);
                    else refuse(g, "Target a player first", now);
                    break;
                }
                case 10: {
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    std::string nm = t ? (t->name.empty() ? g.objects.nameOf(t->guid) : t->name) : std::string();
                    if (t && t->type == w3n::ObjType::Player && !nm.empty()) g.addFriend(nm, now);
                    else refuse(g, "Target a player first", now);
                    break;
                }
                case 11: {
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    std::string nm = t ? (t->name.empty() ? g.objects.nameOf(t->guid) : t->name) : std::string();
                    if (t && t->type == w3n::ObjType::Player && !nm.empty()) g.guildInvite(nm, now);
                    else refuse(g, "Target a player first", now);
                    break;
                }
                case 12:   // UI stage 9: inspect, follow, duel, ignore, stop following
                    if (g.inspect(g.target(), in.pos, now)) { inspect_ = g.target(); open_ = Panel::Inspect; }
                    break;
                case 13: g.startFollow(g.target(), in.pos, now); break;
                case 14: g.challengeDuel(now); break;
                case 15: {
                    const w3n::WorldObject* t = g.objects.find(g.target());
                    std::string nm = t ? (t->name.empty() ? g.objects.nameOf(t->guid) : t->name) : std::string();
                    if (t && t->type == w3n::ObjType::Player && !nm.empty()) { g.addIgnore(nm, now); g.setTarget(0, now); }
                    else refuse(g, "Target a player first", now);
                    break;
                }
                case 16: g.stopFollow(now); break;
            }
            break;
        case Act::Setting:
            if (!in.cfg) break;
            switch (arg) {
#if !defined(W3D_COMPAT)
                case 0: in.cfg->scheme = PadScheme::New3DS; break;
                case 1: in.cfg->scheme = PadScheme::Old3DS; break;
#endif
                case 10: case 11: case 12: in.cfg->runThreshold = 0.3f + 0.2f * (arg - 10); break;
                case 20: in.cfg->faceMovement = true; break;
                case 21: in.cfg->faceMovement = false; break;
                case 30: in.cfg->toggleModifiers = false; break;
                case 31: in.cfg->toggleModifiers = true; break;
                case 40: in.cfg->invertY = !in.cfg->invertY; break;
                case 50: if (in.cfg->camSpeed > 0.6f) in.cfg->camSpeed = std::max(0.6f, in.cfg->camSpeed - 0.3f); break;   // a hand-edited value past the end stays, never jumps back
                case 51: if (in.cfg->camSpeed < 4.5f) in.cfg->camSpeed = std::min(4.5f, in.cfg->camSpeed + 0.3f); break;
                case 60: in.cfg->questTracker = true; break;
                case 61: in.cfg->questTracker = false; break;
                case 190: in.cfg->groundCast = 0; break;
                case 191: in.cfg->groundCast = 1; break;
                case 180: in.cfg->showStats = true; break;
                case 181: in.cfg->showStats = false; break;
                case 200: in.cfg->perfLog = true; break;
                case 201: in.cfg->perfLog = false; break;
                case 202: in.cfg->perfLog = !in.cfg->perfLog; break;
                case 203: in.cfg->gpuKick = !in.cfg->gpuKick; break;   // stage 6.3
                case 204: in.cfg->pace = (in.cfg->pace + 1) % 3; break;   // 6.71: the frame pacer: off -> 30 -> auto (was VSync, stage 6.4)
                case 205: in.cfg->fadeIn = !in.cfg->fadeIn; break;     // stage 6.11 (the renderer reads it every frame)
                case 70: case 71: case 72: case 73: in.cfg->drawDist = arg - 70; out.graphicsChanged = true; break;
                case 75: in.cfg->autoDetail = !in.cfg->autoDetail; break;   // 6.72 (main.cpp reads it every frame)
                case 210: case 211: case 212: in.cfg->horizon = arg - 210; out.graphicsChanged = true; break;   // 6.34b
                case 260: in.cfg->pvs = !in.cfg->pvs; out.graphicsChanged = true; break;               // WoWVita
                case 261:   // WoWVita: One mesh off/on keeps the distance it had (a hand-edited 'hlod' included)
                    if (in.cfg->hlod) { in.cfg->hlodOn = in.cfg->hlod; in.cfg->hlod = 0; }
                    else in.cfg->hlod = in.cfg->hlodOn >= 80 && in.cfg->hlodOn <= 600 ? in.cfg->hlodOn : 160;
                    out.graphicsChanged = true; break;
                case 262: in.cfg->dayLight = !in.cfg->dayLight; break;   // WoWVita (main.cpp reads both every frame)
                case 263: in.cfg->zoneFog = !in.cfg->zoneFog; break;
                case 273: in.cfg->grass = (in.cfg->grass + 1) % 4; break;   // WoWVita: grass density
                case 269: in.cfg->grassDist = (in.cfg->grassDist + 1) % 4; if (!in.cfg->grass) in.cfg->grass = 1; break;   // WoWVita: grass distance; with density none it would cycle invisibly, so grass comes on low
                case 266: in.cfg->glare = !in.cfg->glare; break;       // WoWVita
                case 272: g_unstuckRequest = true; break;   // WoWVita: main.cpp moves the character to the last solid ground (or up)
                case 274: in.cfg->companionClassIcons = !in.cfg->companionClassIcons; break;
                case 270: if (in.cfg->barOpacity > 25) in.cfg->barOpacity = std::max(25, in.cfg->barOpacity - 5); break;   // WoWVita: the folded window's bar
                case 271: if (in.cfg->barOpacity < 100) in.cfg->barOpacity = std::min(100, in.cfg->barOpacity + 5); break;
                case 267: in.cfg->godRays = !in.cfg->godRays; break;   // WoWVita
                case 268: {   // WoWVita: my own day length (real hours): realm's -> 24 h (the real clock) -> 12 -> 6 -> 4 -> 3 -> 2 -> 1 -> 0.5 -> realm's
                    static const float kOwn[] = {24.0f, 12.0f, 6.0f, 4.0f, 3.0f, 2.0f, 1.0f, 0.5f, 0.0f};
                    float next = 24.0f;   // realm's day -> 24 -> ... -> 0.5 -> realm's; a hand-edited value steps to the next shorter
                    for (float v : kOwn) if (v < in.cfg->dayOwn - 0.01f) { next = v; break; }
                    in.cfg->dayOwn = next;
                    break;
                }
                case 265: in.cfg->weather = !in.cfg->weather; break;   // WoWVita
                case 264: in.cfg->shadows = (in.cfg->shadows + 1) % 4; break;   // WoWVita: shadow quality
                case 80: case 81: case 82: case 83: in.cfg->crowd = arg - 80; out.graphicsChanged = true; break;
                case 95: case 96: case 97: in.cfg->topMode = arg - 95; out.graphicsChanged = true; break;
                case 62: in.cfg->questTracker = !in.cfg->questTracker; break;      // WoWVita: toggles
                case 182: in.cfg->showStats = !in.cfg->showStats; break;
                case 275: in.cfg->compass = !in.cfg->compass; break;
                case 276:   // quest direction: with no compass it would toggle invisibly
                    if (!in.cfg->compass) { in.cfg->compass = true; in.cfg->compassQuest = true; }
                    else in.cfg->compassQuest = !in.cfg->compassQuest;
                    break;
                case 277: in.cfg->companionKeys = !in.cfg->companionKeys; break;   // WoWVita (#267): L2 / R2 key section
                case 282: in.cfg->l3r3Keys = !in.cfg->l3r3Keys; break;             // WoWVita (#267): L3 / R3 key section
                case 283: in.cfg->darkMode = !in.cfg->darkMode; ui::setDarkMode(in.cfg->darkMode); break;   // WoWVita: dark mode, applies at once
                case 286: case 287: case 288: case 289: in.cfg->shadows = arg - 286; break;   // shadow quality, picked directly
                case 290: in.cfg->bigText = false; break;
                case 291: in.cfg->bigText = true; break;
                case 292: in.cfg->darkMode = true; ui::setDarkMode(true); break;
                case 293: in.cfg->darkMode = false; ui::setDarkMode(false); break;
                case 285: in.cfg->screenChat = !in.cfg->screenChat; break;         // WoWVita: on-screen chat
                case 284: in.cfg->cameraFollow = !in.cfg->cameraFollow; break;     // WoWVita (#339): camera behind the character (284: 283 is dark mode)
                case 278: in.cfg->fourthCore = !in.cfg->fourthCore; break;   // WoWVita: fourth CPU core (main.cpp applies it live)
                case 279: in.cfg->npcNames = !in.cfg->npcNames; break;       // WoWVita: NPC/mob nameplates
                case 281: in.cfg->spellAllRanks = !in.cfg->spellAllRanks; page_ = 0; break;   // WoWVita (#175): Book tab all ranks / highest only
                case 254: in.cfg->minimap = !in.cfg->minimap; break;   // WoWVita
                case 256: in.cfg->tapClear = !in.cfg->tapClear; break;   // WoWVita: a tap on empty space clears the target
                case 255: in.cfg->tapPortrait = !in.cfg->tapPortrait; break;   // WoWVita: a tap on your portrait targets you
                // WoWVita: UI scale / buttons. Step to the next tenth that way: rounding
                // skipped the end value when stepping back in from a hand-edited value
                // just past it (0.59 + went to 0.7, never showing 0.6).
                case 250: if (in.cfg->uiScale > 0.6f) in.cfg->uiScale = std::max(0.6f, (ceilf(in.cfg->uiScale * 10 - 0.001f) - 1) / 10); break;
                case 251: if (in.cfg->uiScale < 1.2f) in.cfg->uiScale = std::min(1.2f, (floorf(in.cfg->uiScale * 10 + 0.001f) + 1) / 10); break;
                case 252: if (in.cfg->touchScale > 0.8f) in.cfg->touchScale = std::max(0.8f, (ceilf(in.cfg->touchScale * 10 - 0.001f) - 1) / 10); break;
                case 253: if (in.cfg->touchScale < 1.3f) in.cfg->touchScale = std::min(1.3f, (floorf(in.cfg->touchScale * 10 + 0.001f) + 1) / 10); break;
                case 220: case 221: case 222: case 223: case 224: in.cfg->fsr = arg - 220; out.graphicsChanged = true; break;   // 7.27
                case 90: in.cfg->doodads = !in.cfg->doodads; out.graphicsChanged = true; break;
                case 170: case 171: case 172: in.cfg->effects = arg - 170; out.graphicsChanged = true; break;
                case 100: case 101: case 102: case 103: case 104: case 105:
                    in.cfg->lang = arg == 100 ? (in.cfg->lang + 1) % ui::kLangCount : arg - 100;
                    if (applyLanguageChoice(in.cfg->lang))
                        hint(tr("Could not save the language choice.", "Не удалось сохранить выбор языка."), now);
                    break;
                case 110: in.cfg->bigText = !in.cfg->bigText; break;
                case 120: in.cfg->dimHud = !in.cfg->dimHud; break;
                case 121: in.cfg->chatBubbles = !in.cfg->chatBubbles; break;
                case 130: in.cfg->autoTabs = !in.cfg->autoTabs; break;
                case 140: case 141: case 150: case 151: case 160: case 161: {
                    int& v = arg < 150 ? in.cfg->musicVol : arg < 160 ? in.cfg->sfxVol : in.cfg->ambVol;
                    v = std::clamp(v + ((arg & 1) ? 1 : -1), 0, 10);
                    out.soundChanged = true;
                    break;
                }
            }
            out.configChanged = true;
            break;
        case Act::ClosePanel: if (panel(g) == Panel::Wardrobe) g.closeWardrobe(); open_ = Panel::Tabs; bindArmed_ = false; break;
        case Act::OpenItem: {
            std::vector<w3n::InvItem> items = listed(g);
            if (selected_ >= 0 && selected_ < (int)items.size()) g.openItem(items[selected_], now);
            break;
        }
        case Act::Companion: {   // WoWVita: the companions page's command, said in chat (the server reads ".z ...")
            // 4..9 are orders that take Microbot's role filter (the page's "Who" row); companion_keys.cpp has the words
            if (arg < 0 || arg >= kCompCmdCount) break;
            if (in.pad && ((in.pad->keySection == 1 && in.pad->set) || (in.pad->compSet && in.compKeys))) {
                // #267: a section is active: the order goes to the assignment window instead of chat,
                // opening on that section's tier; its tabs reach the other tiers from there
                armBind(in, {ActionSlot::Order, (uint32_t)arg | ((uint32_t)std::clamp(compFilter_, 0, kCompFilterCount - 1) << 8)});
                hint(actionName(g, bindWhat_) + tr(": press a button for ", ": нажмите кнопку для ") +
                     (in.pad->compSet ? companionSetName(in.pad->compSet) : padSetName(in.pad->set)), now);
                break;
            }
            const std::string cmd = companionCommand(arg, compFilter_, in.offline);
            g.sendChat(0, cmd, "", now);   // (say: a dot command is the server's, nobody hears it)
            companionSent_ = cmd;
            break;
        }
        case Act::CompKeyClear:   // WoWVita (#267): clear a key, picked in the assignment window (any tier)
            if (!in.pad || !((in.pad->keySection == 1 && in.pad->set) || (in.pad->compSet && in.compKeys))) break;
            armBind(in, ActionSlot());
            hint(std::string(tr("Press the button to clear on ", "Нажмите кнопку для очистки на ")) +
                 (in.pad->compSet ? companionSetName(in.pad->compSet) : padSetName(in.pad->set)), now);
            break;
        case Act::CompPage: {
            compPage_ = std::max(0, std::min(3, arg));
            if (compPage_ == 3 && in.offline && !g.party.members.empty()) {
                if (!compGearGuid_) compGearGuid_ = g.party.members[0].guid;
                g.requestCompanionGear(compGearGuid_, now);
            }
            break;
        }
        case Act::CompGearMember:
            if (arg >= 0 && arg < (int)g.party.members.size()) {
                compGearGuid_ = g.party.members[(size_t)arg].guid;
                compGearSlot_ = -1; compGearSel_ = -1; compGearScroll_ = 0; compGiveOpen_ = false; compGiveSel_ = -1;
                g.requestCompanionGear(compGearGuid_, now);
            }
            break;
        case Act::CompGearSlot:
            compGearSlot_ = std::max(-1, std::min(18, arg));
            compGearSel_ = -1; compGearScroll_ = 0;
            break;
        case Act::CompGearTab:
            compGearView_ = arg ? 1 : 0; compGearSel_ = -1; compGearScroll_ = 0;
            break;
        case Act::CompGearAuto:
            g.companionGearAction(1, compGearGuid_, 0, now);
            break;
        case Act::CompGearGive:
            compChangeBag_ = arg == 1;
            compGiveOpen_ = true; compGiveSel_ = -1; compGivePage_ = 0; compGiveQty_ = 1;
            break;
        case Act::CompGearView:
            break;
        case Act::CompGearScroll:
            compGearScroll_ = std::max(0, compGearScroll_ + arg);
            break;
        case Act::CompGearItem:
            compGearSel_ = arg;
            break;
        case Act::CompGearEquip:
            if (!compGearGuid_ || compPickArg_ < 0) break;
            if (compPickHeirloom_ && compGearSlot_ >= 0) g.companionBagAction(11, compGearGuid_, (uint16_t)((compGearSlot_ << 8) | compPickArg_), now);
            else if (compPickInBag_) g.companionBagAction(5, compGearGuid_, (uint16_t)compPickArg_, now);
            else g.companionBagAction(4, compGearGuid_, (uint16_t)compPickArg_, now, 1, true);
            compGearSel_ = -1;
            break;
        case Act::CompGearTake:
            if (compGearGuid_ && compGearView_ == 0 && compGearSlot_ >= 0) {
                g.companionGearAction(8, compGearGuid_, (uint8_t)compGearSlot_, now);
                break;
            }
            if (compGearGuid_ && compGearView_ == 1 && compPickInBag_ && compPickArg_ >= 0) {
                g.companionBagAction(6, compGearGuid_, (uint16_t)compPickArg_, now);
                compGearSel_ = -1;
            }
            break;
        case Act::CompGiveItem:
            compGiveSel_ = arg; compGiveQty_ = 1;
            break;
        case Act::CompGivePage:
            compGivePage_ = std::max(0, compGivePage_ + arg);
            break;
        case Act::CompGiveQty:
            compGiveQty_ = std::max(1, compGiveQty_ + arg);
            break;
        case Act::CompGiveGo:
            if (compGearGuid_ && compGiveSel_ >= 0) {
                g.companionBagAction(compChangeBag_ ? 10 : 4, compGearGuid_, (uint16_t)compGiveSel_, now, (uint16_t)compGiveQty_, false);
                if (compChangeBag_) { compGiveOpen_ = false; compChangeBag_ = false; }
                compGiveSel_ = -1; compGiveQty_ = 1;
            }
            break;
        case Act::CompGiveClose:
            compGiveOpen_ = false; compGiveSel_ = -1;
            break;
        case Act::CompGearLock:
            if (compGearGuid_ && compGearSlot_ >= 0)
                g.companionGearAction(2, compGearGuid_, (uint8_t)compGearSlot_, now);
            break;
        case Act::LookTarget:
            if (arg >= 0 && arg < (int)g.wardrobe.targets.size()) {
                const auto& target = g.wardrobe.targets[(size_t)arg];
                if (lookTarget_ != target.guid) { lookTarget_ = target.guid; lookDraft_ = target.look; lookPage_ = 0; }
            }
            break;
        case Act::LookPreset:
            lookPreset_ = std::max(0, std::min(9, arg));
            if (g.wardrobe.used & (1u << lookPreset_)) lookDraft_ = g.wardrobe.outfits[(size_t)lookPreset_];
            else lookDraft_.fill(0);
            lookPage_ = 0;
            break;
        case Act::LookSlot: lookSlot_ = std::max(0, std::min(18, arg)); lookPage_ = 0; break;
        case Act::LookPick:   // arg: the entry of the item (0 = bare)
            lookDraft_[(size_t)lookSlot_] = (uint32_t)arg;
            break;
        case Act::LookPage: lookPage_ = std::max(0, lookPage_ + arg); break;
        case Act::LookSave: g.wardrobeSave((uint8_t)lookPreset_, lookDraft_, now); break;
        case Act::LookApply:
            if (lookTarget_ && (g.wardrobe.used & (1u << lookPreset_)) && lookDraft_ == g.wardrobe.outfits[(size_t)lookPreset_])
                g.wardrobeApply((uint8_t)lookPreset_, lookTarget_, now);
            break;
        case Act::LookClear: lookDraft_.fill(0); g.wardrobeClear(lookTarget_, now); break;
        case Act::CompFilter: compFilter_ = std::max(0, std::min(4, arg)); break;
        case Act::CompClass: {   // a class: its first spec's role (so Hire is never "a rogue cannot tank" by default)
            static const int kDefRole[9] = {0, 0, 3, 2, 1, 2, 3, 3, 0};
            if (compClass_ != arg) { compSpec_ = -1; compRole_ = kDefRole[std::max(0, std::min(8, arg))]; }
            compClass_ = std::max(0, std::min(8, arg));
            break;
        }
        case Act::CompSpec: {   // a spec: its role, unless the chosen one fits it too
            static const int kSpecRoles[9][3] = {{1 << 0, 1 << 2, 1 << 2}, {(1 << 0) | (1 << 2), 1 << 1, 0}, {1 << 3, 1 << 3, 0},
                {1 << 2, 0, 0}, {1 << 1, 1 << 3, 0}, {(1 << 2) | (1 << 0), 1 << 3, 1 << 1}, {1 << 3, 1 << 3, 1 << 3}, {1 << 3, 0, 0},
                {(1 << 0) | (1 << 2), 1 << 3, 1 << 1}};
            compSpec_ = std::max(-1, std::min(2, arg));
            if (compSpec_ >= 0) {
                const int m = kSpecRoles[compClass_ % 9][compSpec_];
                if (m && !(m & (1 << compRole_)))
                    for (int r = 0; r < 4; ++r)
                        if (m & (1 << r)) { compRole_ = r; break; }
            }
            break;
        }
        case Act::CompRole: compRole_ = std::max(0, std::min(3, arg)); break;
        case Act::CompHire:
        case Act::CompSetRole: {
            if (act == Act::CompSetRole && in.offline && subSocial_ == 0) {
                if (socialSel_ < 0 || socialSel_ >= (int)g.party.members.size()) break;
                compRole_ = std::max(0, std::min(3, arg));
                g.setTarget(g.party.members[socialSel_].guid, now);
            }
            static const char* kClass[9] = {"warrior", "paladin", "hunter", "rogue", "priest", "shaman", "mage", "warlock", "druid"};
            static const char* kRole[4] = {"tank", "healer", "mdps", "rdps"};
            static const char* kSpec[9][3] = {{"protection", "arms", "fury"}, {"might", "magic", nullptr},
                {"marksmanship", "beastmastery", nullptr}, {"combat", nullptr, nullptr}, {"holy", "shadow", nullptr},
                {"enhancement", "elemental", "restoration"}, {"fire", "frost", "arcane"}, {"destruction", nullptr, nullptr},
                {"feral", "balance", "restoration"}};
            std::string cmd = act == Act::CompHire ? std::string(".z add ") + kClass[compClass_ % 9] + " " + kRole[compRole_ % 4]
                                                   : std::string(".z set ") + kRole[compRole_ % 4];
            if (act == Act::CompHire && compSpec_ >= 0 && compSpec_ < 3 && kSpec[compClass_ % 9][compSpec_])
                cmd += std::string(" ") + kSpec[compClass_ % 9][compSpec_];
            g.sendChat(0, cmd, "", now);
            companionSent_ = cmd;
            break;
        }
        case Act::CompMark: {   // 0..7 focus, 8..15 crowd control: Microbot's raid mark names
            static const char* kMarks[8] = {"star", "circle", "diamond", "triangle", "moon", "square", "cross", "skull"};
            if (arg < 0 || arg >= 16) break;
            const int cmd = arg < 8 ? 18 : 19;
            const int mark = arg & 7;
            if (in.pad && ((in.pad->keySection == 1 && in.pad->set) || (in.pad->compSet && in.compKeys))) {
                // #267: a section is active: bind this mark, picked in the assignment window (any tier)
                armBind(in, {ActionSlot::Order, (uint32_t)cmd | ((uint32_t)(mark + 1) << 8)});   // filter 1-8: mark + 1
                hint(actionName(g, bindWhat_) + tr(": press a button for ", ": нажмите кнопку для ") +
                     (in.pad->compSet ? companionSetName(in.pad->compSet) : padSetName(in.pad->set)), now);
                break;
            }
            // Microbot Basics II requires focus/cc; offline retains its own mark commands.
            const std::string cmdstr = std::string(in.offline ? (arg < 8 ? ".z focusmark " : ".z ccmark ")
                                                              : (arg < 8 ? ".z focus " : ".z cc ")) + kMarks[mark];
            g.sendChat(0, cmdstr, "", now);
            companionSent_ = cmdstr;
            break;
        }
        case Act::CompanionsFile: {   // WoWVita: single player's companions on / off (offline_party.txt; login.cpp reads it)
            const std::string pathStr = savepaths::versionFile("offline_party.txt"); const char* path = pathStr.c_str();
            savepaths::ensureVersionSaveDir();   // the file lives in saves/<version>/, not flat saves/
            if (companionsFileOn()) remove(path);
            else if (FILE* f = fopen(path, "wb")) fclose(f);
            companionSent_ = companionsFileOn() ? tr("companions on - from the next time you enter the world", "союзники вкл")
                                                : tr("companions off - from the next time you enter the world", "союзники выкл");
            break;
        }
        case Act::SocialAggro: break; // Retired realm option.
        case Act::Realm: {   // WoWVita: Settings > Realm - step a rule (or all back to the defaults), at once, and keep it
            if (arg == -2) { ++realmPage_; realmSel_ = -1; break; }   // the next page (it wraps)
            if (arg < 0 && !confirmed_) {   // every rule back to the defaults, beside the paging button: ask first
                confirm(tr("Reset all rules to the defaults? The conf file's grid settings and the old companion AutoGear switch reset too.",
                           "Сбросить все правила к умолчанию? Настройки сетки из файла и старый переключатель AutoGear спутников тоже сбросятся."), Act::Realm, -1);
                break;
            }
            if (arg < 0) { w3n::offline::realmResetDefaults(); realmSel_ = -1; }
            else { w3n::offline::realmOptionCycle(arg, +1); realmSel_ = arg; }
            if (!w3n::offline::realmSave())
                hint(tr("Could not save the realm rules.", "Не удалось сохранить правила мира."), now);
            break;
        }
        case Act::Durability: {   // WoWVita: gear wear on / off, at once
            w3n::offline::realmEnsureLoaded();
            w3n::offline::g_durability = !w3n::offline::g_durability;
            if (!w3n::offline::realmSave())
                hint(tr("Could not save the realm rules.", "Не удалось сохранить правила мира."), now);
            companionSent_ = w3n::offline::g_durability ? tr("durability on: gear wears, repair at an anvil", "прочность вкл")
                                                        : tr("durability off: gear never wears", "прочность выкл");
            break;
        }
        case Act::ReadItem: {   // WoWVita
            std::vector<w3n::InvItem> items = listed(g);
            if (selected_ >= 0 && selected_ < (int)items.size()) g.readItem(items[selected_], now);
            break;
        }
        case Act::BookNext: {
            if (arg) bookLine_ += arg;   // (more of this page)
            else { g.bookNext(now); bookLine_ = 0; }
            break;
        }
        case Act::BookPrev: {
            if (arg) bookLine_ = std::max(0, bookLine_ - arg);
            else { g.bookPrev(); bookLine_ = 0; }
            break;
        }
        case Act::BookClose: g.closeBook(); break;
        case Act::BindItem: case Act::Use: case Act::Equip: case Act::Unequip: case Act::Destroy: {
            std::vector<w3n::InvItem> items = listed(g);
            if (selected_ < 0 || selected_ >= (int)items.size()) break;
            const w3n::InvItem& it = items[selected_];
            if (act == Act::BindItem) {
                armBind(in, {ActionSlot::Item, it.entry});
                hint("Press a button (or tap a bar cell) for " + g.itemName(it.entry), now);
            } else if (act == Act::Use) useItemFaced(g, it, in, out);
            else if (act == Act::Equip) g.equipItem(it, now);
            else if (act == Act::Unequip) g.unequipItem(it, now);
            else if (!confirmed_) confirm(std::string(tr("Destroy ", "Уничтожить ")) + g.itemName(it.entry) +
                                          (it.count > 1 ? " x" + std::to_string(it.count) : std::string()) + "?", Act::Destroy, 0, confirmTargetKey(g, Act::Destroy, 0));
            else g.destroyItem(it, now);
            break;
        }
        // 7.16: the item chosen for a use-on-item spell (a lure on the fishing pole, a weapon oil on a weapon)
        case Act::UseOnItem: {
            std::vector<w3n::InvItem> targets = useOnSpell_ ? g.spellItemTargets(useOnSpell_) : g.itemOnItemTargets(useOnFrom_);
            if (arg >= 0 && arg < (int)targets.size()) {
                if (useOnSpell_) g.castSpellOnItem(useOnSpell_, targets[arg].guid, now);
                else g.useItemOnItem(useOnFrom_, targets[arg].guid, now);
            }
            useOnPick_ = false; useOnSpell_ = 0;
            useOnSpell_ = 0;
            break;
        }
        case Act::UseOnBack: useOnPick_ = false; useOnSpell_ = 0; break;
        // ---- chat (UI stage 3)
        case Act::ChatChannel: {
            chatChannel_ = arg;
            chatScroll_ = 0;
            // the tab picks the matching destination when there is one (the Write button then goes there)
            const std::vector<std::string> ds = chatDests(g);
            auto has = [&](const std::string& d) { return std::find(ds.begin(), ds.end(), d) != ds.end(); };
            if (arg == 2) { if (has("p")) chatDest_ = g.party.raid && has("r") ? "r" : "p"; }
            else if (arg == 3) { if (has("g")) chatDest_ = "g"; }
            else if (arg == 4) { if (has("w")) chatDest_ = "w"; }
            else if (arg == 5) { for (const std::string& d : ds) if (d[0] == 'c') { chatDest_ = d; break; } }
            break;
        }
        case Act::ChatScroll: chatScroll_ = std::max(0, chatScroll_ + arg); break;
        case Act::ChatWrite: openChat(g, in, out); break;
        case Act::ChatDest: {   // the Write button's destination: the next one
            const std::vector<std::string> ds = chatDests(g);
            size_t k = 0;
            for (size_t i = 0; i < ds.size(); ++i) if (ds[i] == chatDest_) k = i + 1;
            chatDest_ = ds[k % ds.size()];
            break;
        }
        case Act::ChannelSay: {   // arg = slot: write into that channel
            const std::string d = "c" + std::to_string(arg);
            chatDest_ = d;
            phrases_ = false;
            openChat(g, in, out);
            break;
        }
        case Act::ChannelList: {
            const auto& ch = g.channelSlots();
            if (arg >= 1 && (size_t)arg <= ch.size() && !ch[arg - 1].empty()) g.listChannel(ch[arg - 1], now);
            phrases_ = false;
            chatChannel_ = 5;
            break;
        }
        case Act::ChannelLeave: {
            const auto& ch = g.channelSlots();
            if (arg >= 1 && (size_t)arg <= ch.size() && !ch[arg - 1].empty()) {
                g.leaveChannel(ch[arg - 1], now);
                if (chatDest_ == "c" + std::to_string(arg)) chatDest_ = "s";
            }
            break;
        }
        case Act::ChannelJoin:
            askText(in, tr("Channel name (then password after a space)", "Канал (через пробел пароль)"), "", false,
                    [](w3n::GameSession& gg, uint32_t n, const std::string& t) {
                        if (!t.empty()) gg.sendTyped("/join " + t, n);
                    }, 40);
            break;
        case Act::KeyboardKey: keyboardKey(g, in, arg); break;
        case Act::ChatPhrases: phrases_ = !phrases_; break;
        case Act::EmotePick:   // 2000 / 2001 the popup's pages, 999 stand up, 1000 sit, 1003 lie down, else a text emote
            if (arg >= 2000) { phrasePage_ = arg - 2000; break; }
            if (in.pad && ((in.pad->keySection == 1 && in.pad->set) || (in.pad->compSet && in.compKeys))) {
                // #267: a section is active: bind the emote, picked in the assignment window (any tier)
                const int idx = companionEmoteIndexForId(arg);
                if (idx >= 0) {
                    armBind(in, {ActionSlot::Emote, (uint32_t)idx});
                    hint(actionName(g, bindWhat_) + tr(": press a button for ", ": нажмите кнопку для ") +
                         (in.pad->compSet ? companionSetName(in.pad->compSet) : padSetName(in.pad->set)), now);
                    break;
                }
            }
            if (arg >= 999) g.setStandState(arg == 999 ? 0 : arg == 1003 ? 3 : 1, now);
            else g.textEmote((uint32_t)arg, now);
            phrases_ = false;
            break;
        case Act::PhrasePick: {
            // the phrase goes where the Write button goes (a channel or a whisper too)
            g.sendTyped(chatDestPrefix(g, chatDest_) + gameUiPhrase(arg), now);
            phrases_ = false;
            break;
        }
        // ---- map (UI stage 3)
        case Act::MapMode:
            mapPanned_ = false;
            if (arg == 1 && mapMode_ == 3) {   // "Continent" from a picked zone: its continent
                mapPickArea_ = 0;
                if (mapPickMap_ == in.mapId) mapMode_ = 1;
            } else {
                mapMode_ = arg;
            }
            break;
        case Act::MapTap: mapTap(in); break;
        case Act::MapZoom: mapZoom_ = std::clamp(arg, 1, 4); if (mapZoom_ == 1) mapPanned_ = false; break;
        case Act::MapUnits: mapUnits_ = arg != 0; break;
        case Act::MapQuests: mapQuests_ = arg != 0; break;
        // ---- talents (UI stage 4)
        case Act::TalentTree: talentTree_ = arg; talentSel_ = -1; break;
        case Act::TalentPick: talentSel_ = arg; break;
        case Act::TalentLearn: if (talentSel_ > 0) g.learnTalent((uint32_t)talentSel_, now); break;
        // ---- social (UI stage 6)
        case Act::SocialPick: socialSel_ = arg; break;
        case Act::FriendAdd: case Act::IgnoreAdd: case Act::GroupInvite: {
            const char* h = act == Act::FriendAdd ? tr("Friend's name", "Имя друга") : act == Act::IgnoreAdd ? tr("Name to ignore", "Кого игнорировать")
                                                                                     : tr("Invite whom?", "Кого пригласить?");
            const Act a0 = act;
            const bool guild = subSocial_ == 1;
            askText(in, h, "", false, [a0, guild](w3n::GameSession& gg, uint32_t n, const std::string& name) {
                if (name.empty()) return;
                if (a0 == Act::FriendAdd) gg.addFriend(name, n);
                else if (a0 == Act::IgnoreAdd) gg.addIgnore(name, n);
                else if (guild) gg.guildInvite(name, n);
                else gg.inviteToGroup(name, n);
            }, 12);
            break;
        }
        case Act::FriendRemove:
            if (arg >= 0 && arg < (int)g.friends.size()) {
                if (!confirmed_) { confirm(std::string(tr("Remove ", "Удалить ")) + g.playerName(g.friends[arg].guid, now) + tr(" from friends?", " из друзей?"), Act::FriendRemove, arg, confirmTargetKey(g, Act::FriendRemove, arg)); break; }
                g.removeFriend(g.friends[arg].guid, now);
                socialSel_ = -1;
            }
            break;
        case Act::IgnoreRemove:
            if (arg >= 0 && arg < (int)g.ignored.size()) { g.removeIgnore(g.ignored[arg], now); socialSel_ = -1; }
            break;
        case Act::Whisper: {
            std::string who;
            if (subSocial_ == 2 && arg >= 0 && arg < (int)g.friends.size()) who = g.playerName(g.friends[arg].guid, now);
            else if (subSocial_ == 1 && arg >= 0 && arg < (int)g.guild.members.size()) who = g.guild.members[arg].name;
            else if (subSocial_ == 0 && arg >= 0 && arg < (int)g.party.members.size()) who = g.party.members[arg].name;
            if (who.empty()) break;
            askText(in, std::string(tr("Whisper to ", "Шёпот: ")) + who, "", false, [who](w3n::GameSession& gg, uint32_t n, const std::string& text) {
                if (!text.empty()) { gg.lastWhisperTo = who; gg.sendChat(w3n::Chat::Whisper, text, who, n); }
            });
            break;
        }
        case Act::GroupLeave:
            if (subSocial_ == 1) {
                if (!confirmed_) { confirm(tr("Leave your guild?", "Покинуть гильдию?"), Act::GroupLeave, 0, confirmTargetKey(g, Act::GroupLeave, 0)); break; }
                g.leaveGuild(now);
            } else {
                g.leaveGroup(now);
            }
            break;
        case Act::ResetInstances:
            if (!confirmed_) { confirm(tr("Reset all your dungeons?", "Сбросить все подземелья?"), Act::ResetInstances, 0); break; }
            g.resetInstances(now);
            break;
        case Act::GroupKick:
            if (arg >= 0 && arg < (int)g.party.members.size()) g.uninvite(g.party.members[arg].name, now);
            break;
        case Act::GroupPromote:
            if (arg >= 0 && arg < (int)g.party.members.size()) g.promoteLeader(g.party.members[arg].guid, now);
            break;
        case Act::GuildRefresh: g.requestGuildRoster(now); break;
        case Act::GuildAccept: g.answerGuildInvite(true, now); break;
        case Act::GuildDecline: g.answerGuildInvite(false, now); break;
        // ---- bank (UI stage 6)
        case Act::BankMode: bankMode_ = arg; bankSel_ = -1; bankBagSel_ = -1; page_ = 0; break;
        case Act::BankPick: bankSel_ = arg; bankBagSel_ = -1; break;
        case Act::BankPickBag: bankBagSel_ = bankBagSel_ == arg ? -1 : arg; bankSel_ = -1; break;
        case Act::BankEquipBag: {
            const auto items = sellable(g);
            if (bankMode_ == 1 && bankSel_ >= 0 && bankSel_ < (int)items.size()) {
                g.equipBankBag(items[bankSel_], arg, now);
                bankSel_ = -1;
            }
            break;
        }
        case Act::BankDeposit: {
            std::vector<w3n::InvItem> items = sellable(g);
            if (bankSel_ >= 0 && bankSel_ < (int)items.size()) { g.depositItem(items[bankSel_], now); bankSel_ = -1; }
            break;
        }
        case Act::BankWithdraw: {
            if (bankBagSel_ >= 0) {   // an empty bank bag back into the bags (CMSG_AUTOSTORE_BANK_ITEM from slot 63 + j)
                for (const w3n::InvItem& it : g.bankItems())
                    if (it.bag == w3n::kBagSelf && it.slot == w3n::kSlotBankBagFirst + bankBagSel_) { g.withdrawItem(it, now); break; }
                bankBagSel_ = -1;
                break;
            }
            std::vector<w3n::InvItem> items = g.bankItems();
            items.erase(std::remove_if(items.begin(), items.end(), [](const w3n::InvItem& it) {
                return it.bag == w3n::kBagSelf && it.slot >= w3n::kSlotBankBagFirst;
            }), items.end());
            if (bankSel_ >= 0 && bankSel_ < (int)items.size()) { g.withdrawItem(items[bankSel_], now); bankSel_ = -1; }
            break;
        }
        case Act::BankBuySlot:
            if (!confirmed_) {
                const uint32_t price = g.bankBagSlotPrice();
                confirm(price ? ui::trFormat("Buy a bank bag slot for %s?", "Купить ячейку для сумки в банке за %s?",
                                         {w3n::moneyText(price).c_str()})
                              : std::string(tr("Bank slot price unknown: it may cost more than you expect. Buy a bank bag slot?",
                                               "Цена ячейки в банке неизвестна: может стоить дороже, чем вы думаете. Купить ячейку?")),
                        Act::BankBuySlot, 0, confirmTargetKey(g, Act::BankBuySlot, 0));
                break;
            }
            g.buyBankSlot(now);
            break;
        case Act::BankClose: g.closeBank(); break;
        // ---- flight master (UI stage 6)
        case Act::TaxiPick: taxiSel_ = arg; break;
        case Act::TaxiFly: if (taxiSel_ > 0) { if (g.dbgPlaces.open) teleportPick(g, now); else g.flyTo((uint32_t)taxiSel_, now); } break;
        case Act::TaxiClose: g.closeTaxi(); break;
        // ---- pets (UI stage 13)
        case Act::PetOpen: open_ = Panel::Pet; petFeedList_ = false; page_ = 0; break;
        case Act::PetCommand: {
            petSel_ = arg;
            if (!g.pet.active) { refuse(g, tr("You have no pet", "У вас нет питомца"), now); break; }
            switch (arg) {
                case kPetCmdAttack: g.petCommand(w3n::kPetAttack, now); break;
                case kPetCmdFollow: g.petCommand(w3n::kPetFollow, now); break;
                case kPetCmdStay: g.petCommand(w3n::kPetStay, now); break;
                case kPetCmdPassive: g.petReaction(w3n::kPetPassive, now); break;
                case kPetCmdDefensive: g.petReaction(w3n::kPetDefensive, now); break;
                case kPetCmdAggressive: g.petReaction(w3n::kPetAggressive, now); break;
            }
            break;
        }
        case Act::PetCast:
            petSel_ = 100000 + arg;
            if (!g.pet.active) refuse(g, tr("You have no pet", "У вас нет питомца"), now);
            else g.petCastSpell((uint32_t)arg, now);
            break;
        case Act::PetAuto: g.petSetAutocast((uint32_t)arg, !g.petAutocast((uint32_t)arg), now); break;
        case Act::PetBind:
            if (arg >= 100000) armBind(in, {ActionSlot::PetSpell, (uint32_t)(arg - 100000)});
            else if (arg >= 1 && arg <= 6) armBind(in, {ActionSlot::PetCmd, (uint32_t)arg});
            else break;
            hint("Press a button (or tap a bar cell) for " + actionName(g, bindWhat_), now);
            break;
        case Act::PetRename: {
            askText(in, tr("Pet's name (2-12 letters)", "Имя питомца (2-12 букв)"), g.petName(), false,
                    [](w3n::GameSession& gg, uint32_t n, const std::string& name) { if (!name.empty()) gg.petRename(name, n); }, 12);
            break;
        }
        case Act::PetDismiss:
            if (!g.pet.active) break;
            if (!confirmed_) {
                confirm(g.petCanAbandon() ? tr("Abandon the pet FOR GOOD? It cannot be called back.", "Бросить питомца НАВСЕГДА? Его не вернуть.")
                                          : tr("Dismiss the pet?", "Отпустить питомца?"),
                        Act::PetDismiss, 0, confirmTargetKey(g, Act::PetDismiss, 0));
                break;
            }
            g.petDismiss(now);
            open_ = Panel::Tabs;
            break;
        case Act::PetSendAway:   // 7.07: a hunter's pet sent away with Dismiss Pet (Call Pet brings it back) - not abandoned
            if (g.pet.active && g.petDismissHunter(now)) open_ = Panel::Tabs;
            break;
        case Act::PetFeed: petFeedList_ = arg != 0; page_ = 0; break;
        case Act::PetFeedPick: {
            // 7.19: feed the row that was drawn (its guid), not "the nth item of the list right now"
            if (arg >= 0 && arg < (int)petFeedShown_.size()) {
                const uint64_t guid = petFeedShown_[arg];
                std::vector<w3n::InvItem> food = g.petFoodCandidates();
                for (const w3n::InvItem& it : food)
                    if (it.guid == guid) { if (g.feedPet(it, now)) petFeedList_ = false; break; }
            }
            break;
        }
        case Act::StablePick: stableSel_ = arg; break;
        case Act::CraftChips: craftChipOff_ = std::max(0, arg); break;
        case Act::CraftSkill: craftSkill_ = (uint32_t)arg; craftSel_ = 0; craftPick_ = false; craftLeft_ = 0; page_ = 0; break;
        case Act::CraftPick:
            if (arg == 0) { craftPick_ = false; page_ = 0; }
            else { craftSel_ = (uint32_t)arg; craftLeft_ = 0; }
            break;
        case Act::CraftMake: {
            const w3n::Recipe* r = g.recipes.find(craftSel_);
            if (!r) break;
            if (r->kind == 1) { craftPick_ = true; page_ = 0; break; }
            craftLeft_ = 0;
            for (const w3n::Recipe::Part& p : r->reagents)
                if (g.itemCount(p.entry) < p.count) { refuse(g, tr("You do not have the reagents", "Не хватает реагентов"), now); return; }
            craftCast(g, in, r->spell, 0);   // (a refusal prints its own line)
            break;
        }
        case Act::CraftAll: {
            const w3n::Recipe* r = g.recipes.find(craftSel_);
            if (!r || r->kind != 0) break;
            uint32_t most = 9999;
            for (const w3n::Recipe::Part& p : r->reagents) most = std::min<uint32_t>(most, g.itemCount(p.entry) / p.count);
            if (r->reagents.empty()) most = 1;
            if (most == 0) break;
            if (craftCast(g, in, r->spell, 0)) craftLeft_ = (int)most - 1;
            break;
        }
        case Act::CraftStop: craftLeft_ = 0; g.cancelCast(now); break;
        case Act::CraftHaveMats: craftHaveMats_ = !craftHaveMats_; page_ = 0; break;   // 6.90
        case Act::CraftItem: {
            const std::vector<w3n::InvItem> items = enchantTargets(g, g.recipes.find(craftSel_));   // the picker's own list
            if (arg >= 0 && arg < (int)items.size()) {
                craftPick_ = false;
                craftCast(g, in, craftSel_, items[arg].guid);
            }
            break;
        }
        case Act::StableStable: g.stableCurrentPet(now); stableSel_ = -1; break;
        case Act::StableUnstable:
            for (const w3n::StabledPet& p : g.stable.pets)
                if ((int)p.slot == stableSel_) { g.unstablePet(p, now); stableSel_ = -1; break; }
            break;
        case Act::StableBuy: {
            if (!confirmed_) {
                const uint32_t price = g.stableSlotPrice();
                confirm(price ? ui::trFormat("Buy a stable slot for %s?", "Купить место в стойле за %s?",
                                         {w3n::moneyText(price).c_str()})
                              : std::string(tr("Stable slot price unknown: it may cost more than you expect. Buy a stable slot?",
                                               "Цена места в стойле неизвестна: может стоить дороже, чем вы думаете. Купить место?")),
                        Act::StableBuy, 0, confirmTargetKey(g, Act::StableBuy, 0));
                break;
            }
            g.buyStableSlot(now);
            break;
        }
        case Act::StableClose: g.closeStable(); break;
        // ---- mail (UI stage 6)
        case Act::MailPick: {
            mailSel_ = arg;
            mailView_ = 1;
            questScroll_ = 0;
            if (arg >= 0 && arg < (int)g.mail.mails.size()) g.markMailRead(g.mail.mails[arg].id, now);
            break;
        }
        case Act::MailBack: mailView_ = 0; break;
        case Act::MailTakeMoney: if (mailSel_ >= 0 && mailSel_ < (int)g.mail.mails.size()) g.takeMailMoney(g.mail.mails[mailSel_].id, now); break;
        case Act::MailTakeItem: if (mailSel_ >= 0 && mailSel_ < (int)g.mail.mails.size()) g.takeMailItem(g.mail.mails[mailSel_].id, now); break;
        case Act::MailDelete:
            if (mailSel_ >= 0 && mailSel_ < (int)g.mail.mails.size()) {
                const w3n::MailEntry& m = g.mail.mails[mailSel_];
                if ((m.item || m.money) && !confirmed_) {
                    confirm(tr("Delete the letter with what is attached?", "Удалить письмо вместе с вложением?"), Act::MailDelete, 0, confirmTargetKey(g, Act::MailDelete, 0));
                    break;
                }
                g.deleteMail(m.id, now);
                mailView_ = 0;
                mailSel_ = -1;
            }
            break;
        case Act::MailCompose: mailView_ = 2; mailItem_ = -1; mailMoney_ = 0; break;
        case Act::MailField: {
            std::string* f = arg == 0 ? &mailTo_ : arg == 1 ? &mailSubject_ : arg == 2 ? &mailBody_ : nullptr;
            if (f) {
                askText(in, arg == 0 ? tr("To", "Кому") : arg == 1 ? tr("Subject", "Тема") : tr("Text", "Текст"), *f, false,
                        [f](w3n::GameSession&, uint32_t, const std::string& t) { *f = t; }, arg == 2 ? 500 : arg == 1 ? 64 : 12);
                break;
            }
            if (arg == 3) {   // money in copper via the numpad
                askText(in, tr("Copper (100 = 1s)", "Медь (100 = 1с)"), mailMoney_ ? std::to_string(mailMoney_) : "", true,
                        [this](w3n::GameSession&, uint32_t, const std::string& v) { mailMoney_ = (uint32_t)strtoul(v.c_str(), nullptr, 10); });
            }
            if (arg == 4) { mailItem_ = mailItem_ + 1 >= (int)sellable(g).size() ? -1 : mailItem_ + 1; }   // next item to attach
            break;
        }
        case Act::MailSend: {
            std::vector<w3n::InvItem> items = sellable(g);
            uint64_t item = mailItem_ >= 0 && mailItem_ < (int)items.size() ? items[mailItem_].guid : 0;
            if (g.sendMail(mailTo_, mailSubject_, mailBody_, item, mailMoney_, now)) {
                mailView_ = 0;
                mailSubject_.clear();
                mailBody_.clear();
                mailMoney_ = 0;
                mailItem_ = -1;
            }
            break;
        }
        case Act::MailClose: g.closeMail(); break;
        // ---- auction house (UI stage 6)
        case Act::AuctionMode:
            auctionMode_ = arg;
            auctionSel_ = -1;
            if (arg == 1) g.listOwnAuctions(now);
            break;
        case Act::AuctionSearch: {
            if (arg == 0) {
                askText(in, tr("Item name (empty = all)", "Название (пусто = все)"), auctionQuery_, false,
                        [this](w3n::GameSession& gg, uint32_t n, const std::string& q) {
                            auctionQuery_ = q;
                            gg.searchAuctions(q, 0, n);
                            auctionSel_ = -1;
                        }, 40);
                break;
            }
            g.searchAuctions(auctionQuery_, (uint32_t)(arg - 1), now);
            auctionSel_ = -1;
            break;
        }
        case Act::AuctionFilter: auctionCycle(g, arg, 1, now); break;
        case Act::AuctionPick: auctionSel_ = arg; break;
        case Act::AuctionBuyout: case Act::AuctionBid: {
            if (auctionSel_ < 0 || auctionSel_ >= (int)g.auction.results.size()) break;
            const w3n::AuctionItem& a = g.auction.results[auctionSel_];
            uint32_t price = act == Act::AuctionBuyout ? a.buyout : a.nextBid();
            if (!price) break;
            if (!confirmed_) {
                char b[160];
                snprintf(b, sizeof b, "%s %s %s?", act == Act::AuctionBuyout ? tr("Buy out", "Выкупить") : tr("Bid", "Ставка"),
                         g.itemName(a.item).c_str(), w3n::moneyText(price).c_str());
                confirm(b, act, arg, confirmTargetKey(g, act, arg));
                break;
            }
            g.bidAuction(a, price, now);
            break;
        }
        case Act::AuctionSellPick: auctionSellItem_ = arg; auctionBid_ = auctionBuyout_ = 0; break;
        case Act::AuctionPrice: {
            if (arg == 2) { auctionHours_ = (auctionHours_ + 1) % 3; break; }
            uint32_t* v = arg == 0 ? &auctionBid_ : &auctionBuyout_;
            askText(in, arg == 0 ? tr("Starting bid, copper", "Начальная ставка, медь") : tr("Buyout, copper (0 = none)", "Выкуп, медь (0 = нет)"),
                    *v ? std::to_string(*v) : "", true,
                    [v](w3n::GameSession&, uint32_t, const std::string& s) { *v = (uint32_t)strtoul(s.c_str(), nullptr, 10); });
            break;
        }
        case Act::AuctionSell: {
            std::vector<w3n::InvItem> items = sellable(g);
            if (auctionSellItem_ < 0 || auctionSellItem_ >= (int)items.size()) break;
            static const uint32_t kMin[3] = {120, 480, 1440};
            if (g.sellAuction(items[auctionSellItem_], auctionBid_, auctionBuyout_, kMin[auctionHours_], now)) {
                auctionSellItem_ = -1;
                g.listOwnAuctions(now);
            }
            break;
        }
        case Act::AuctionCancel:
            if (arg >= 0 && arg < (int)g.auction.owned.size()) {
                if (!confirmed_) {   // name the lot (and its count): the deposit is lost, so Yes must say whose
                    const w3n::AuctionItem& a = g.auction.owned[arg];
                    const std::string what = g.itemName(a.item) + (a.count > 1 ? " x" + std::to_string(a.count) : std::string());
                    confirm(ui::trFormat("Cancel the auction of %s? The deposit is lost.", "Снять лот %s? Залог не вернётся.", {what.c_str()}),
                            Act::AuctionCancel, arg, confirmTargetKey(g, Act::AuctionCancel, arg));
                    break;
                }
                g.cancelAuction(g.auction.owned[arg].id, now);
            }
            break;
        case Act::AuctionClose: g.closeAuction(); break;
        // ---- trade (UI stage 6)
        case Act::TradeAnswer: g.answerTrade(arg != 0, now); break;
        case Act::TradePick: tradeSel_ = arg; break;
        case Act::TradeOffer: {
            std::vector<w3n::InvItem> items = sellable(g);
            if (tradeSel_ < 0 || tradeSel_ >= (int)items.size()) { refuse(g, tr("Tap one of your items first", "Сначала выберите свой предмет"), now); break; }
            int slot = -1;
            for (int i = 0; i < 6 && slot < 0; ++i)
                if (!g.trade.myItems[i].guid) slot = i;
            if (slot < 0) { refuse(g, tr("All six slots are used", "Все шесть ячеек заняты"), now); break; }
            g.offerTradeItem(slot, items[tradeSel_], now);
            tradeSel_ = -1;
            break;
        }
        case Act::TradeClear: g.clearTradeItem(arg, now); break;
        case Act::TradeGold: {
            const uint64_t partner = g.trade.with;   // the keyboard outlives the window: gold for this partner only, never the next trade's
            askText(in, tr("Copper to give", "Сколько меди отдать"), g.trade.mine.gold ? std::to_string(g.trade.mine.gold) : "", true,
                    [partner](w3n::GameSession& gg, uint32_t n, const std::string& v) {
                        if (gg.trade.open() && gg.trade.with == partner)
                            gg.offerTradeGold((uint32_t)strtoul(v.c_str(), nullptr, 10), n);
                    });
            break;
        }
        case Act::TradeAccept: g.acceptTrade(now); break;
        case Act::TradeCancel: g.cancelTrade(now); break;
        default: break;
    }
}

bool companionsFileOn() {   // WoWVita
    if (FILE* f = fopen(savepaths::versionFile("offline_party.txt").c_str(), "rb")) { fclose(f); return true; }
    return false;
}
