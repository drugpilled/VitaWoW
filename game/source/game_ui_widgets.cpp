// game_ui_widgets.cpp — the touch screen's frame (header, tab bar, overlays) and the widgets every tab and window
// is built from: buttons, windows (9-slice from the client's dialog / tooltip borders, flat in the stub skin), icon
// boxes (the client's icons, initials in the stub skin), money with coins, pagers, the hotbar picker.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

#include <algorithm>

#include "game_ui.hpp"
#include "buttons.hpp"
#include "text.hpp"
#include "ui_style.hpp"

using namespace ui;

namespace {

std::string initials(const std::string& name) {
    std::string out;
    size_t i = 0;
    while (i < name.size() && out.size() < 4) {
        while (i < name.size() && (name[i] == ' ' || name[i] == '(' || name[i] == '-' || name[i] == '\'')) ++i;
        if (i >= name.size()) break;
        size_t j = i;
        uint32_t cp = ui::nextCodepoint(name, j);   // the first letter (UTF-8)
        std::string word;
        size_t k = i;
        while (k < name.size() && name[k] != ' ') ++k;
        word = name.substr(i, k - i);
        if (word != "of" && word != "the" && word != "and" && cp != '0') out.append(name, i, j - i);
        i = k;
        if (HudList::width(out, Font::Small) > 18) break;
    }
    return out.empty() ? "?" : out;
}

uint32_t nameTint(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return hudRgba(40 + (int)(h & 63), 34 + (int)((h >> 8) & 47), 28 + (int)((h >> 16) & 63));
}

}  // namespace

ui::Font GameUi::listFont() const { return (bigText_ || windowEnlarged()) ? Font::Normal : Font::Small; }

ui::Image GameUi::spellIcon(uint32_t spell) const {
    // 6.99: the weapon in hand first, as the game does - Attack and Shoot have icons of their own in SpellIcon.dbc (a generic
    // fist / placeholder), which the game never shows while a weapon is held; the spell's own icon only without one.
    // 7.13: only the actual weapon swings take the weapon icon - Arcane Shot, Serpent Sting and the other ranged abilities
    // keep theirs (the server marks every ranged ability for the shooting animation, not only Auto Shot / Shoot).
    int w = -1;
    const bool weaponSwing = gameSess_ && w3n::weaponSwingSpell(gameSess_->spellNames, spell, &w);
    if (weaponSwing && weaponIcon_[w].ok()) return weaponIcon_[w];
    ui::Image im = assets().spellIcon(spell);
    if (im.ok()) return im;
    // an old / partial pack without this spell's picture: a ranged ability still shows the ranged weapon rather than nothing
    if (gameSess_ && spell != w3n::kSpellAttack && weaponIcon_[1].ok() &&
        (gameSess_->spellNames.combat(spell) & w3n::SpellNames::kCombatRanged))
        return weaponIcon_[1];
    if (spell == w3n::kSpellAttack) im = assets().namedIcon("attack");
    return im;
}

ui::Image GameUi::itemIcon(w3n::GameSession& g, uint32_t entry) {
    const w3n::ItemInfo* info = entry ? g.itemInfo(entry) : nullptr;
    return info ? assets().itemIcon(info->displayId) : ui::Image();
}

std::string GameUi::spellLabel(const w3n::GameSession& g, uint32_t spell) const {
    std::string n = g.spellNames.name(spell);
    std::string r = g.spellNames.rank(spell);
    if (r.rfind("Rank ", 0) == 0) n += " " + r.substr(5);
    return n;
}

GameUi::Button& GameUi::region(int x, int y, int w, int h, Act act, int arg) {
    Button b{x, y, w, h, act, arg};
    // Queued-press identity for arg-only rows, stamped here so every tab/window
    // gets it without each draw site remembering: view state (a page turn, a
    // filter, a fold) no longer bumps the generation, so a press queued on a row
    // must drop by identity when another row takes its spot - arg alone repeats
    // (a phrase index, a mail/auction row) or names a slot whose contents moved.
    // A caller that knows a better identity (an item guid, a money stamp) still
    // overwrites this on the returned button. Steppers/pagers/filters are never
    // stamped with the state they change: their queued repeats must survive it.
    auto fold = [](uint64_t a, uint64_t v) {   // a nonzero stamp, never a bare small id another act could share
        uint64_t h = 0x9e3779b97f4a7c15ull ^ a;
        h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
        return h | (1ull << 63);
    };
    const w3n::GameSession* g = gameSess_;
    switch (act) {
        case Act::PhrasePick: {   // the destination it will speak to, captured at the draw:
            // a queued destination change (or a new whisper target / channel in the
            // slot) drops the phrase instead of sending it somewhere unseen
            uint64_t h = fold((uint64_t)act, (uint64_t)(phrasePage_ + 1));
            for (char c : chatDest_) h = fold(h, (unsigned char)c);
            if (g && chatDest_ == "w")
                for (char c : whisperTarget(*g)) h = fold(h, (unsigned char)c);
            else if (g && chatDest_.size() >= 2 && chatDest_[0] == 'c') {
                const size_t n = (size_t)atoi(chatDest_.c_str() + 1);
                if (n >= 1 && n <= g->channelSlots().size())
                    for (char c : g->channelSlots()[n - 1]) h = fold(h, (unsigned char)c);
            }
            b.guid = h;
            break;
        }
        case Act::ChannelSay: case Act::ChannelList: case Act::ChannelLeave:
            // the channel in that slot at the draw, not whoever takes the slot later
            if (g && arg >= 1 && (size_t)arg <= g->channelSlots().size()) {
                uint64_t h = fold((uint64_t)act, (uint64_t)arg);
                for (char c : g->channelSlots()[(size_t)arg - 1]) h = fold(h, (unsigned char)c);
                b.guid = h;
            }
            break;
        case Act::MailPick:
            if (g && arg >= 0 && arg < (int)g->mail.mails.size()) b.guid = fold((uint64_t)act, g->mail.mails[arg].id);
            break;
        case Act::AuctionPick:
            if (g) {
                const auto& rows = auctionMode_ == 1 ? g->auction.owned : g->auction.results;
                if (arg >= 0 && arg < (int)rows.size()) b.guid = fold((uint64_t)act, rows[arg].id);
            }
            break;
        case Act::QuestPick:
            if (g && arg >= 0 && arg < (int)g->questDialog.list.size()) b.guid = fold((uint64_t)act, g->questDialog.list[arg].id);
            break;
        case Act::GossipQuest:
            if (g && arg >= 0 && arg < (int)g->gossip.quests.size()) b.guid = fold(g->gossip.npc, g->gossip.quests[arg].id);
            break;
        case Act::GossipOption:
            if (g && arg >= 0 && arg < (int)g->gossip.options.size()) {
                uint64_t h = fold(g->gossip.npc, g->gossip.options[arg].index);
                for (char c : g->gossip.options[arg].text) h = fold(h, (unsigned char)c);
                b.guid = h;
            }
            break;
        case Act::LootItem:
            if (g && arg >= 0 && arg < (int)g->lootWindow.items.size())
                b.guid = fold(g->lootWindow.guid, (uint64_t)g->lootWindow.items[arg].slot << 32 | g->lootWindow.items[arg].itemId);
            break;
        case Act::PetFeedPick:
            if (arg >= 0 && arg < (int)petFeedShown_.size()) b.guid = fold((uint64_t)act, petFeedShown_[arg]);
            break;
        case Act::CompGiveItem:   // arg is bag<<8|slot: the item in that slot, not the slot
            if (g)
                for (const w3n::InvItem& it : g->inventory())
                    if (((it.bag << 8) | it.slot) == arg) { b.guid = it.guid; break; }
            break;
        case Act::LootPickGo:
            if (g && arg >= 0 && arg < (int)g->companionGearCache.size()) b.guid = g->companionGearCache[arg].guid;
            break;
        case Act::Companion:   // the order, the Who filter it goes to, and the target it acts on
            if (g) b.guid = fold(fold((uint64_t)act, (uint64_t)(arg + 1) + 64 * (uint64_t)(compFilter_ + 1)), g->target());
            break;
        case Act::CompMark:   // the mark, on the target it was shown for
            if (g) b.guid = fold(fold((uint64_t)act, (uint64_t)(arg + 1)), g->target());
            break;
        case Act::CompHire: case Act::CompSetRole:   // the class / role / spec picked, and who a set-role acts on
            b.guid = fold((uint64_t)act, (uint64_t)(arg + 1) + 64 * (uint64_t)(compClass_ + 1) +
                                             4096 * (uint64_t)(compRole_ + 1) + 262144 * (uint64_t)(compSpec_ + 2) +
                                             16777216ull * (uint64_t)(socialSel_ + 1));
            break;
        case Act::LookPick:   // the appearance, into the slot it was shown for (arg 0: bare)
            b.guid = fold((uint64_t)act, (uint64_t)(arg + 1) + (1ull << 32) * (uint64_t)(lookSlot_ + 1));
            break;
        default: break;
    }
    buttons_.push_back(b);
    return buttons_.back();
}

void GameUi::window(int x, int y, int w, int h, bool dialog) {
    list_.rect(x, y, w, h, kPanel);
    ui::Image fr = assets().sprite(dialog ? "dialog" : "panel");
    if (fr.ok()) {
        // The frame artwork is gold; in dark mode tint just that wrapping steel (kFrameArtTint),
        // leaving buttons and everything inside the window as they are.
        list_.nine(x, y, w, h, fr, kFrameArtTint, false);
    } else {
        list_.outline(x, y, w, h, dialog ? kFrame : kFrameDim);
        if (dialog) list_.outline(x + 2, y + 2, w - 4, h - 4, hudAlpha(kFrameDim, 160));
    }
}

GameUi::Button& GameUi::btn(int x, int y, int w, int h, const std::string& label, Act act, int arg, Style st, Font f) {
    const bool pressed = press_.active && press_.onButton && press_.button.act == act && press_.button.arg == arg &&
                         press_.button.x == x && press_.button.y == y;
    uint32_t text = kText;
    ui::Image skin;
    switch (st) {
        case Style::Primary: case Style::Danger: case Style::Normal:   // 7.03: every push button wears the game's red one (as UIPanelButton)
            skin = assets().sprite(pressed ? "button_down" : "button");
            if (skin.ok()) list_.nine(x, y, w, h, skin);
            else {
                list_.rect(x, y, w, h, darkMode() ? (pressed ? hudRgba(38, 44, 52) : st == Style::Danger ? hudRgba(52, 30, 32)
                                                                     : st == Style::Normal ? hudRgba(34, 39, 46) : hudRgba(44, 51, 60))
                                                  : pressed ? hudRgba(80, 10, 10) : st == Style::Danger ? hudRgba(110, 18, 14)
                                                                     : st == Style::Normal ? hudRgba(100, 20, 14) : hudRgba(120, 22, 16));
                list_.outline(x, y, w, h, kFrame);
                list_.rect(x + 1, y + 1, w - 2, 1, hudAlpha(kWhite, 50));
            }
            text = st == Style::Danger ? hudRgba(255, 200, 190) : st == Style::Normal ? kText : kGold;
            break;
        case Style::Disabled:
            skin = assets().sprite("button_off");
            if (skin.ok()) list_.nine(x, y, w, h, skin);
            else { list_.rect(x, y, w, h, kRowAlt); list_.outline(x, y, w, h, kFrameDim); }
            text = kGrey;
            break;
        case Style::Toggle:
            list_.rect(x, y, w, h, pressed ? kRowSel : kRow);
            list_.outline(x, y, w, h, kFrameDim);
            text = kGrey;
            break;
        case Style::ToggleOn:
            list_.rect(x, y, w, h, kRowSel);
            list_.outline(x, y, w, h, kGold);
            text = kGold;
            break;
        case Style::Flat:
            if (pressed) list_.rect(x, y, w, h, hudAlpha(kRowSel, 160));
            break;
        default:
            list_.rect(x, y, w, h, pressed ? kRowSel : kBgLight);
            list_.outline(x, y, w, h, kFrameDim);
            list_.rect(x + 1, y + 1, w - 2, 1, hudAlpha(kWhite, 25));
            break;
    }
    if (!label.empty()) {
        const int tw = HudList::width(label, f);
        const int ty = y + (h - HudList::lineHeight(f)) / 2 + (pressed ? 1 : 0);
        if (tw <= w - 6) {
            list_.textCentered(x + w / 2, ty, label, text, true, f);
        } else {
            // WoWVita: a long (translated) label shrinks to fit whole instead of being cut
            // with ".." - on a Realm rule that hid the value itself. Only a label still too
            // long at the smallest readable scale is cut.
            const float raw = (float)(w - 6) / (float)tw;
            const float k = std::max(0.65f, raw);
            // Unclamped, the whole label fits by construction: budget it at its own width.
            // (w - 6) / k in float can land a hair under tw, and truncating that to tw - 1
            // made fit() cut the last character and add ".." to a label that fit whole.
            // Clamped at the smallest readable scale, ceil so the budget is not a pixel short.
            const std::string t = HudList::fit(label, raw >= 0.65f ? tw : (int)ceilf((float)(w - 6) / k), f);
            list_.textScaled(x + (w - (int)(HudList::width(t, f) * k)) / 2,
                             ty + (int)((1.0f - k) * (float)HudList::lineHeight(f) / 2.0f), t, text, k, true, f);
        }
    }
    if (st == Style::Disabled) {   // shown, not tappable: no region, and the caller stamps a scratch button
        disabledBtn_ = Button{x, y, w, h, act, arg};
        return disabledBtn_;
    }
    Button& rb = region(x, y, w, h, act, arg);
    // WoWVita: a window's Back button - Circle presses it (the pad's cancel) instead of closing the window
    if (label == tr("Back", "Назад") || label == tr("< Back", "< Назад") ||
        label == tr("< Controls", "< Управление") || label == tr("< Graphics", "< Графика")) rb.back = true;
    return rb;
}

void GameUi::iconBox(int x, int y, int size, const ui::Image& icon, const std::string& name, uint32_t border, bool dim) {
    if (icon.ok()) {
        list_.image(x, y, size, size, icon);
    } else {
        list_.rect(x, y, size, size, nameTint(name));
        Font f = size >= 30 ? Font::Normal : Font::Small;
        std::string t = initials(name);
        while (t.size() > 1 && HudList::width(t, f) > size - 2) {
            size_t k = t.size() - 1;
            while (k > 0 && ((unsigned char)t[k] & 0xC0) == 0x80) --k;   // drop the last UTF-8 character
            t.resize(k);
        }
        list_.textCentered(x + size / 2, y + (size - HudList::lineHeight(f)) / 2, t, kText, true, f);
    }
    if (dim) list_.rect(x, y, size, size, hudRgba(0, 0, 0, 150));
    list_.outline(x - 1, y - 1, size + 2, size + 2, border);
}

// 7.17: an item with an enchantment (a lure on the fishing pole, an oil on a weapon) glows green in the bags and on the
// paper doll, as a hint of the original client's item buttons. The glow goes behind the icon; without the interface
// pack's glow sprite (made before 7.18) a soft green halo stands in for it.
void GameUi::itemGlow(const w3n::InvItem& it, int x, int y, int size) {
    if (!it.enchanted()) return;
    const ui::Image glow = assets().sprite("enchant_glow");
    if (glow.ok()) {
        list_.imageAdd(x - 8, y - 8, size + 16, size + 16, glow, hudRgba(110, 255, 140, 190));
    } else {   // no 7.18 pack yet: a soft green halo, so the enchantment is still visible
        for (int k = 0; k < 4; ++k)
            list_.outline(x - 2 - k, y - 2 - k, size + 4 + 2 * k, size + 4 + 2 * k, hudRgba(70, 250, 100, 140 - 28 * k));
    }
}

int GameUi::money(int xRight, int y, uint32_t copper, Font f) {
    const uint32_t gold = copper / 10000, silver = (copper / 100) % 100, cop = copper % 100;
    ui::Image coins[3] = {assets().sprite("coin_gold"), assets().sprite("coin_silver"), assets().sprite("coin_copper")};
    const uint32_t colors[3] = {hudRgba(255, 215, 40), hudRgba(210, 210, 220), hudRgba(220, 140, 70)};
    const char* letters[3] = {tr("g", "з"), tr("s", "с"), tr("c", "м")};
    uint32_t parts[3] = {gold, silver, cop};
    int x = xRight;
    const int lh = HudList::lineHeight(f), cs = std::min(lh - 2, 11);
    for (int k = 2; k >= 0; --k) {
        if (!parts[k] && !(k == 2 && !gold && !silver)) continue;
        if (coins[k].ok()) {
            x -= cs;
            list_.image(x, y + (lh - cs) / 2, cs, cs, coins[k]);
            x -= 1;
            std::string n = std::to_string(parts[k]);
            x -= HudList::width(n, f);
            list_.text(x, y, n, kText, true, f);
        } else {
            std::string n = std::to_string(parts[k]) + letters[k];
            x -= HudList::width(n, f);
            list_.text(x, y, n, colors[k], true, f);
        }
        x -= 4;
    }
    return xRight - x;
}

void GameUi::pager(int y, int page, int pages) {
    if (pages <= 1) return;
    char b[32];
    snprintf(b, sizeof b, "%d/%d", page + 1, pages);
    btn(kTouchW - 92, y, 28, 22, "◀", Act::PagePrev, 0, page > 0 ? Style::Normal : Style::Disabled);
    list_.textCentered(kTouchW - 47, y + 5, b, kGrey);
    btn(kTouchW - 32, y, 28, 22, "▶", Act::PageNext, 0, page + 1 < pages ? Style::Normal : Style::Disabled);
}

void GameUi::header(w3n::GameSession& g, const std::string& title) {
    list_.rect(0, 0, kTouchW, kTop, kBgLight);
    list_.rect(0, kTop - 1, kTouchW, 1, kFrameDim);
    // pin (right corner): no automatic tab switching while on
    list_.rect(kTouchW - 22, 2, 20, kTop - 5, pinned_ ? kRowSel : kRow);
    list_.outline(kTouchW - 22, 2, 20, kTop - 5, pinned_ ? kGold : kFrameDim);
    list_.textCentered(kTouchW - 12, 3, "◆", pinned_ ? kGold : kGrey);
    region(kTouchW - 26, 0, 26, kTop, Act::Pin, 0);
    const Panel current = panel(g);
    // Normal hotbar pages and their submenus all use Panel::Tabs; modal NPC windows do not.
    const bool hotbarWindow = current == Panel::Tabs || current == Panel::Keyboard ||
                              current == Panel::ItemInfo || current == Panel::SpellInfo;
    const bool resizeAvailable = hotbarWindow || compResizeAvailable_;
    const bool enlarged = windowEnlarged_;
    const int resizeWidth = resizeAvailable ? 24 : 0;
    if (resizeAvailable) {
        const int x = kTouchW - 48;
        list_.rect(x, 2, 20, kTop - 5, enlarged ? kRowSel : kRow);
        list_.outline(x, 2, 20, kTop - 5, kFrameDim);
        if (enlarged) list_.outline(x + 8, 4, 8, 8, kGrey);
        list_.outline(x + 5, enlarged ? 7 : 5, 10, 9, kGold);
        region(x, 0, 22, kTop, Act::Enlarge, 0);
    }
    int mw = money(kTouchW - 28 - resizeWidth, 4, g.money(), Font::Small);
    const bool hinting = !hint_.empty() && lastDrawMs_ - hintMs_ < 4000;
    std::string t = hinting ? trText(hint_) : title;
    Font f = hinting ? Font::Small : Font::Normal;
    list_.textFit(6, hinting ? 5 : 2, t, kTouchW - 40 - mw - resizeWidth, hinting ? kCyan : kGold, true, f);
}

std::vector<GameUi::Tab> tabOrderStatic() {
    return {GameUi::Tab::Combat, GameUi::Tab::Map, GameUi::Tab::Bags, GameUi::Tab::Spells, GameUi::Tab::Quests,
            GameUi::Tab::Chat, GameUi::Tab::Social, GameUi::Tab::Settings};
}

void GameUi::tabBar() {
    static const char* kIcon[8] = {"tab_combat", "tab_map", "tab_bags", "tab_spells", "tab_quests", "tab_chat", "tab_social", "tab_settings"};
    const char* labels[8] = {tr("Fight", "Бой"), tr("Map", "Карта"), tr("Bags", "Сумки"), tr("Spells", "Книга"),
                             tr("Quests", "Квесты"), tr("Chat", "Чат"), tr("Social", "Люди"), tr("Setup", "Настройки")};
    std::vector<Tab> order = tabOrderStatic();
    const Tab cur = tab_ == Tab::Gear ? Tab::Bags : tab_;
    list_.rect(0, kTabY, kTouchW, kTabH, kBg);
    for (int i = 0; i < 8; ++i) {
        const int x = i * 40, y = kTabY;
        const bool on = order[i] == cur;
        list_.rect(x + 1, y + 2, 38, kTabH - 3, on ? kRowSel : kPanel);
        list_.rect(x + 1, y, 38, on ? 2 : 1, on ? kGold : kFrameDim);
        ui::Image icon = assets().namedIcon(kIcon[i]);
        if (icon.ok()) {
            list_.image(x + 6, y + 4, 28, 28, icon, on ? 0xFFFFFFFFu : hudRgba(170, 170, 170));
            list_.outline(x + 5, y + 3, 30, 30, on ? kGold : kFrameDim);
        } else {   // stub skin: the first letter, large
            list_.rect(x + 6, y + 4, 28, 28, on ? kRowSel : kBgLight);
            list_.outline(x + 5, y + 3, 30, 30, on ? kGold : kFrameDim);
            size_t j = 0;
            std::string l(labels[i]);
            ui::nextCodepoint(l, j);
            list_.textCentered(x + 20, y + 9, l.substr(0, j), on ? kGold : kGrey, true, Font::Large);
        }
        {   // a long translated tab name shrinks into its 40 px instead of overlapping its neighbours
            const int tw = HudList::width(labels[i], Font::Small);
            if (tw <= 38) list_.textCentered(x + 20, y + 33, labels[i], on ? kGold : kGrey, true, Font::Small);
            else {
                const float k = 38.0f / (float)tw;
                list_.textScaled(x + (40 - (int)(tw * k)) / 2, y + 33, labels[i], on ? kGold : kGrey, k, true, Font::Small);
            }
        }
        region(x, y, 40, kTabH, Act::Tab, (int)order[i]);
    }
}

// What a hotbar entry looks like (UI stage 13: the pet's commands and spells too).
ui::Image GameUi::actionIcon(w3n::GameSession& g, const ActionSlot& a) {
    switch (a.type) {
        case ActionSlot::Spell: case ActionSlot::PetSpell: return spellIcon(a.id);
        case ActionSlot::Item: return itemIcon(g, a.id);
        case ActionSlot::PetCmd: return assets().namedIcon(petCmdIcon(a.id));
        default: return ui::Image();
    }
}

std::string GameUi::actionName(w3n::GameSession& g, const ActionSlot& a) const {
    switch (a.type) {
        case ActionSlot::Spell: case ActionSlot::PetSpell: return g.spellNames.name(a.id);
        case ActionSlot::Item: return g.itemName(a.id);
        case ActionSlot::PetCmd: return petCmdName(a.id);
        case ActionSlot::Order: case ActionSlot::Emote: {   // #267
            CompanionKey k;
            k.cmd = (int8_t)(a.type == ActionSlot::Order ? (a.id & 0xFF) : kCompCmdCount + a.id);
            k.filter = (uint8_t)(a.id >> 8);
            return companionKeyLabel(k);
        }
        default: return "";
    }
}

// The assignment window over the content: the sets (rows) x 8 buttons of one hotkey tier; tap a cell
// (bind armed) or drop on it. WoWVita: the tier tabs at the top switch tiers in the window - L1/R1
// gold (the hotbars: base, L1, R1, both), L2/R2 purple and L3/R3 cyan (the rear sections, three sets
// each) - so binding to another tier needs no section held. A rear tier whose section is switched
// off in Settings stays greyed and untappable. The Old 3DS scheme has no tiers: its four X sets only.
void GameUi::crossbarPicker(w3n::GameSession& g, const Input& in) {
    const size_t firstButton = buttons_.size();   // everything registered below is the window's own (focusable)
    region(2, kTop + 1, kTouchW - 4, kContentH - 2, Act::ModalBlock, 1);   // the covered area first: gaps/title tap nothing under it
    const ActionLayout* bars = barsView_;
    const bool old = in.cfg && in.cfg->scheme == PadScheme::Old3DS;   // 7.21: X cycles the sets, the face buttons are fixed
    if (old || !tierEnabled(in, bindTier_)) bindTier_ = 1;
    const int tier = bindTier_;
    // the tiers' colours, as on the bars (hud_game.cpp): gold L1/R1, purple L2/R2, cyan L3/R3
    const uint32_t kTier[4] = {0, kGold, hudRgba(190, 110, 255), hudRgba(90, 230, 255)};   // L1/R1 follows theme (gold / steel)
    const uint32_t kTierFill[4] = {0, hudAlpha(kRowSel, 245), hudRgba(70, 30, 120, 245), hudRgba(20, 80, 100, 245)};
    window(2, kTop + 1, kTouchW - 4, kContentH - 2, true);
    std::string what;
    if (drag_.active) what = actionName(g, ActionSlot{drag_.kind >= 1 && drag_.kind <= 4 ? drag_.kind : (uint8_t)ActionSlot::Item, drag_.id});
    else if (bindWhat_.type == ActionSlot::Spell) what = spellLabel(g, bindWhat_.id);
    else if (bindWhat_.type != ActionSlot::Empty) what = actionName(g, bindWhat_);
    std::string title = bindWhat_.type == ActionSlot::Empty && !drag_.active ? tr("Clear which button?", "Какую кнопку очистить?")
                                                                              : std::string(tr("Bind: ", "Привязать: ")) + what;
    list_.textFit(10, kTop + 6, title, 220, kTier[tier], true, Font::Normal);
    if (!drag_.active) btn(kTouchW - 74, kTop + 4, 66, 20, tr("Cancel", "Отмена"), Act::ClosePanel, 0, Style::Normal, Font::Small);
    const int cell = old ? 32 : 28, gap = 3, x0 = old ? 40 : 52, y0 = kTop + (old ? 30 : 42);
    if (!old) {   // the tier tabs, over the grid; regions, so the pad's menu focus reaches them too
        static const char* const kTierName[4] = {"", "L1/R1", "L2/R2", "L3/R3"};
        for (int t = 1; t <= 3; ++t) {
            const int x = x0 + (t - 1) * 82, y = kTop + 23, w = 79, h = 16;
            const bool on = tierEnabled(in, t), sel = t == tier;
            const bool pressed = press_.active && press_.onButton && press_.button.act == Act::BindTier && press_.button.arg == t;
            list_.rect(x, y, w, h, !on ? kRowAlt : sel || pressed ? kTierFill[t] : kRow);
            list_.outline(x, y, w, h, !on ? kFrameDim : sel ? kTier[t] : hudAlpha(kTier[t], 140));
            if (sel) list_.outline(x - 1, y - 1, w + 2, h + 2, hudAlpha(kTier[t], 160));
            list_.textCentered(x + w / 2, y + 3, kTierName[t], !on ? kGrey : sel ? kTier[t] : hudAlpha(kTier[t], 190), true, Font::Small);
            if (on) region(x, y, w, h, Act::BindTier, t);   // a switched-off tier is shown, not tappable
        }
    }
    const int sets = tier == 1 ? 4 : 3;
    for (int row = 0; row < sets; ++row) {
        const int set = tier == 1 ? row : (tier - 2) * 3 + row + 1;   // gold 0..3, L2/R2 1..3, L3/R3 4..6
        const int y = y0 + row * (cell + gap);
        const std::string setLabel = old ? std::string(btnName(Btn::X)) + std::to_string(set + 1)
                                         : tier == 1 ? (set ? padSetName(set) : "—") : companionSetName(set);
        const bool active = in.pad && (tier == 1 ? !in.pad->compSet && set == shownSet_ : set == in.pad->compSet);
        list_.textRight(x0 - 4, y + (cell - 12) / 2, setLabel, active ? kTier[tier] : kGrey);
        for (int b = 0; b < 8; ++b) {
            const int x = x0 + b * (cell + gap);
            if (b == 4) list_.rect(x - 2, y, 1, cell, kFrameDim);   // D-pad | face buttons
            if (tier == 1 && (!padSlotBindable(set * 8 + b) || (old && b >= 4))) {
                // the base set's face buttons (Old 3DS: every set's) keep their fixed actions
                list_.rect(x, y, cell, cell, kRowAlt);
                list_.textCentered(x + cell / 2, y + 2, btnSlotGlyph(b), kGrey);
                list_.textCentered(x + cell / 2, y + cell - 13, HudList::fit(padFixedName(b, old), cell - 2), hudRgba(110, 106, 98));
                continue;
            }
            const int slot = tier == 1 ? set * 8 + b : (set - 1) * kCompKeyButtons + b;
            ActionSlot a;
            if (tier == 1) {
                if (bars) a = bars->at(slot);
            } else if (in.compKeys) {   // a rear key as the action it holds (order/emote, or spell/item/pet)
                const CompanionKey& k = in.compKeys->at(slot);
                if (!k.empty())
                    a = k.kind ? ActionSlot{k.kind, k.id}
                               : k.emote() ? ActionSlot{ActionSlot::Emote, (uint32_t)(k.cmd - kCompCmdCount)}
                                           : ActionSlot{ActionSlot::Order, (uint32_t)k.cmd | ((uint32_t)k.filter << 8)};
            }
            const int hoverArg = tier == 1 ? slot : 100 + slot;
            const bool hover = drag_.active && drag_.hoverSlot == hoverArg;
            if (a.type != ActionSlot::Empty) iconBox(x, y, cell, actionIcon(g, a), actionName(g, a), hover ? kTier[tier] : kFrameDim, true);
            else { list_.rect(x, y, cell, cell, kRow); list_.outline(x - 1, y - 1, cell + 2, cell + 2, hover ? kTier[tier] : kFrameDim); }
            if (hover) list_.outline(x - 2, y - 2, cell + 4, cell + 4, kTier[tier]);
            list_.text(x + 2, y + cell - 12, btnSlotGlyph(b), kTier[tier]);
            Button& r = region(x, y, cell, cell, tier == 1 ? Act::BarCell : Act::CompCell, slot);
            pickerCells_.push_back(r);
            pickerCells_.back().arg = hoverArg;   // the drag reads this copy (100 + companion slot)
        }
    }
    list_.textCentered(kTouchW / 2, y0 + (sets - 1) * (cell + gap) + cell + 2,
                       drag_.active ? tr("Drop it on a button", "Отпустите на кнопке")
                       : old ? tr("Tap a D-pad cell (X changes the set)", "Нажмите ячейку крестовины (X меняет набор)")
                             : tr("Tap a cell or press the button", "Нажмите ячейку или кнопку"),
                       kGrey);
    for (size_t i = firstButton; i < buttons_.size(); ++i) buttons_[i].picker = true;
}

std::string GameUi::panelTitle(w3n::GameSession& g, Panel p) const {
    auto npcName = [&](uint64_t guid, const char* def) {
        const w3n::WorldObject* o = g.objects.find(guid);
        return o && !o->name.empty() ? o->name : std::string(def);
    };
    switch (p) {
        case Panel::Death: return g.life() == w3n::Life::Ghost ? tr("Ghost", "Призрак") : g.life() == w3n::Life::Dead ? tr("Dead", "Смерть") : tr("Resurrection", "Воскрешение");
        case Panel::Loot: return std::string(tr("Loot: ", "Добыча: ")) + npcName(g.lootWindow.guid, tr("corpse", "труп"));
        case Panel::Gossip: return npcName(g.gossip.npc, "NPC");
        case Panel::Vendor: return npcName(g.vendor.npc, tr("Vendor", "Торговец"));
        case Panel::Quest: return npcName(g.questDialog.npc, tr("Quest", "Задание"));
        case Panel::Trainer: return npcName(g.trainer.npc, tr("Trainer", "Учитель"));
        case Panel::Binder: return npcName(g.binderConfirm, tr("Innkeeper", "Хозяин таверны"));
        case Panel::Book: return g.book.title.empty() ? std::string(tr("Reading", "Чтение")) : g.book.title;
        case Panel::Bank: return tr("Bank", "Банк");
        case Panel::Wardrobe: return "Transmogrification";
        case Panel::Taxi: return g.dbgPlaces.open ? std::string("Teleport") : std::string(tr("Flight master", "Распорядитель полётов"));
        case Panel::Mail: return tr("Mailbox", "Почтовый ящик");
        case Panel::Auction: return tr("Auction house", "Аукцион");
        case Panel::Trade: return tr("Trade", "Обмен");
        case Panel::ItemInfo: return tr("Item", "Предмет");
        case Panel::SpellInfo: return tr("Spell", "Заклинание");
        case Panel::Buffs: return tr("Buffs and debuffs", "Эффекты");
        case Panel::Roll: return g.lootRolls.size() > 1 ? std::string(tr("Loot roll ", "Розыгрыш добычи ")) + "1/" + std::to_string(g.lootRolls.size())
                                                        : std::string(tr("Loot roll", "Розыгрыш добычи"));
        case Panel::Invite: return g.duel.challenged || g.duel.asked ? tr("Duel", "Дуэль") : !g.groupInviteFrom.empty() ? tr("Group invitation", "Приглашение в группу") : tr("Guild invitation", "Приглашение в гильдию");
        case Panel::Menu: return tr("Menu", "Меню");
        case Panel::Confirm: return tr("Are you sure?", "Вы уверены?");
        case Panel::Context: return npcName(g.target(), tr("Target", "Цель"));
        case Panel::Inspect: return npcName(inspect_, tr("Inspect", "Осмотр"));
        case Panel::Keyboard: return kb_.hint;
        case Panel::Pet: return g.petName().empty() ? tr("Pet", "Питомец") : g.petName();
        case Panel::Stable: return npcName(g.stable.npc, tr("Stable master", "Хозяин стойл"));
        default: break;
    }
    switch (tab_) {
        case Tab::Combat: return tr("Combat", "Бой");
        case Tab::Map: return tr("Map", "Карта");
        case Tab::Bags: case Tab::Gear: return subBags_ ? tr("Equipment", "Экипировка") : tr("Bags", "Сумки");
        case Tab::Spells: return subSpells_ == 3 ? tr("Crafting", "Ремёсла") : subSpells_ == 2 ? tr("Skills", "Навыки") : subSpells_ ? tr("Talents", "Таланты") : tr("Spellbook", "Книга заклинаний");
        case Tab::Quests: return tr("Quest log", "Журнал заданий");
        case Tab::Chat: return tr("Chat", "Чат");
        case Tab::Social: return tr("Social", "Общение");
        case Tab::Settings: return tr("Settings", "Настройки");
    }
    return "";
}

void GameUi::drawPanel(w3n::GameSession& g, const Input& in) {
    const Panel p = panel(g);
    switch (p) {
        case Panel::Death: drawDeath(g, in); break;
        case Panel::Loot: drawLoot(g, in); break;
        case Panel::Roll: drawRoll(g, in); break;
        case Panel::Gossip: drawGossip(g); break;
        case Panel::Vendor: drawVendor(g, in); break;
        case Panel::Quest: drawQuest(g); break;
        case Panel::Trainer: drawTrainer(g); break;
        case Panel::ItemInfo: drawItemInfo(g); break;
        case Panel::SpellInfo: drawSpellInfo(g, in); break;
        case Panel::Buffs: drawBuffs(g, in); break;
        case Panel::Confirm: drawConfirm(); break;
        case Panel::Bank: drawBank(g, in); break;
        case Panel::Wardrobe: drawWardrobe(g, in); break;
        case Panel::Taxi: drawTaxi(g, in); break;
        case Panel::Mail: drawMail(g, in); break;
        case Panel::Auction: drawAuction(g, in); break;
        case Panel::Trade: drawTrade(g, in); break;
        case Panel::Invite: {
            window(20, kTop + 30, kTouchW - 40, 110, true);
            const bool n3 = in.cfg && in.cfg->scheme == PadScheme::New3DS;
            if (g.duel.challenged || g.duel.asked) {   // UI stage 9: a duel - theirs (Accept / Decline) or ours (Cancel)
                const std::string who = g.duel.opponentName.empty() ? std::string("?") : g.duel.opponentName;
                list_.textCentered(kTouchW / 2, kTop + 48, who, kGold, true, Font::Large);
                if (g.duel.challenged) {
                    list_.textCentered(kTouchW / 2, kTop + 72, tr("challenges you to a duel.", "вызывает вас на дуэль."), kText, true, Font::Normal);
                    btn(36, kTop + 100, 116, 28, std::string(tr("Accept", "Принять")) + (n3 ? (std::string(" (") + btnName(Btn::Y) + ")") : (std::string(" (") + btnName(Btn::A) + ")")), Act::InviteYes, 0, Style::Primary);
                    btn(168, kTop + 100, 116, 28, std::string(tr("Decline", "Отказать")) + (n3 ? (std::string(" (") + btnName(Btn::A) + ")") : (std::string(" (") + btnName(Btn::B) + ")")), Act::InviteNo, 0, Style::Normal);
                } else {
                    list_.textCentered(kTouchW / 2, kTop + 72, tr("Duel requested. Waiting...", "Вызов на дуэль отправлен. Ждём..."), kText, true, Font::Normal);
                    btn(102, kTop + 100, 116, 28, std::string(tr("Cancel", "Отменить")) + (n3 ? (std::string(" (") + btnName(Btn::A) + ")") : (std::string(" (") + btnName(Btn::B) + ")")), Act::InviteNo, 0, Style::Normal);
                }
                break;
            }
            const bool group = !g.groupInviteFrom.empty();
            std::string who = group ? g.groupInviteFrom : g.guildInviteFrom;
            list_.textCentered(kTouchW / 2, kTop + 48, who, kGold, true, Font::Large);
            list_.textCentered(kTouchW / 2, kTop + 72,
                               group ? tr("invites you to a group.", "приглашает вас в группу.")
                                     : std::string(tr("invites you to the guild ", "приглашает вас в гильдию ")) + g.guildInviteName,
                               kText, true, Font::Normal);
            btn(36, kTop + 100, 116, 28, std::string(tr("Accept", "Принять")) + (n3 ? (std::string(" (") + btnName(Btn::Y) + ")") : (std::string(" (") + btnName(Btn::A) + ")")), Act::InviteYes, 0, Style::Primary);
            btn(168, kTop + 100, 116, 28, std::string(tr("Decline", "Отказать")) + (n3 ? (std::string(" (") + btnName(Btn::A) + ")") : (std::string(" (") + btnName(Btn::B) + ")")), Act::InviteNo, 0, Style::Normal);
            break;
        }
        case Panel::Binder:
            window(20, kTop + 30, kTouchW - 40, 110, true);
            list_.textCentered(kTouchW / 2, kTop + 50, tr("Do you want to make this inn", "Сделать эту таверну"), kText, true, Font::Normal);
            list_.textCentered(kTouchW / 2, kTop + 68, tr("your new home?", "вашим домом?"), kText, true, Font::Normal);
            btn(36, kTop + 100, 116, 28, tr("Yes", "Да"), Act::BinderYes, 0, Style::Primary).guid = g.binderConfirm;   // this innkeeper, not the next
            btn(168, kTop + 100, 116, 28, tr("No", "Нет"), Act::BinderNo, 0, Style::Normal).guid = g.binderConfirm;
            break;
        case Panel::Book: drawBook(g, in); break;   // WoWVita
        case Panel::Menu: drawMenu(g); break;
        case Panel::Context: drawContext(g, in); break;
        case Panel::Inspect: drawInspect(g); break;
        case Panel::Keyboard: drawKeyboard(g, in); break;
        case Panel::Pet: drawPet(g, in); break;
        case Panel::Stable: drawStable(g, in); break;
        default:
            switch (tab_) {
                case Tab::Combat: drawCombat(g, in); break;
                case Tab::Map: drawMap(g, in); break;
                case Tab::Chat: drawChat(g, in); break;
                case Tab::Bags: case Tab::Gear: if (subBags_) drawPaperDoll(g, in); else drawItems(g, in); break;
                case Tab::Spells: if (subSpells_ == 3) drawCraft(g, in); else if (subSpells_ == 2) drawSkills(g, in); else if (subSpells_) drawTalents(g, in); else drawSpells(g, in); break;
                case Tab::Quests: drawQuestLog(g, in); break;
                case Tab::Social: drawSocial(g, in); break;
                case Tab::Settings: drawSettings(in); break;
            }
            break;
    }
}

bool GameUi::draw(w3n::GameSession& g, const Input& in, float fps, uint32_t latencyMs) {
    (void)fps;
    (void)latencyMs;
    if (!gamePage_) return false;
    // The 250 ms gate never keeps stale buttons: a page that changed by itself (an NPC
    // window, a roll, death - or just its view: a scroll, a stepper) redraws at once,
    // however fresh the last draw is.
    if (!dirty_ && g.chatCount == lastChat_ && in.nowMs - lastDrawMs_ < 250 &&
        (!focusSigInit_ || pageSignature(g, false, false, true) == viewSig_)) return false;
    dirty_ = false;
    lastChat_ = g.chatCount;
    lastDrawMs_ = in.nowMs;
    if (in.cfg) { ui::setLanguage(in.cfg->lang); bigText_ = in.cfg->bigText; windowEnlarged_ = in.cfg->enlargedWindows; }
    barsView_ = in.bars;
    list_.clear();
    buttons_.clear();
    pickerCells_.clear();
    gameSess_ = &g;
    for (int w = 0; w < 2; ++w) {   // 6.95: the weapons in hand (slot 15 main hand, 17 ranged)
        weaponIcon_[w] = ui::Image();
        for (const w3n::InvItem& it : g.inventory())
            if (it.bag == w3n::kBagSelf && it.slot == (w ? 17 : 15)) weaponIcon_[w] = itemIcon(g, it.entry);
    }
    qsOn_ = false;   // 6.94: the quest windows set it when they draw
    list_.rect(0, 0, kTouchW, kTouchH, kBg);
    const Panel p = panel(g);
    drawnPanel_ = p;
    header(g, panelTitle(g, p));
    list_.clip(0, kTop, kTouchW, kContentH);
    drawPanel(g, in);
    list_.noClip();
    if (p != Panel::Wardrobe) tabBar();
    if (p != Panel::Wardrobe && (bindArmed_ || drag_.active)) {
        list_.clip(0, kTop, kTouchW, kContentH);
        crossbarPicker(g, in);
        list_.noClip();
    }
    if (card_) drawItemCard(g);   // 6.91: the item's mini window over everything (its tap region is the last: it takes every tap)
    if (drag_.active) {   // the icon under the finger
        const ActionSlot da{drag_.kind >= 1 && drag_.kind <= 4 ? drag_.kind : (uint8_t)ActionSlot::Item, drag_.id};
        ui::Image im = actionIcon(g, da);
        std::string nm = actionName(g, da);
        list_.fade = 210;
        iconBox(drag_.x - 16, drag_.y - 34, 32, im, nm, kGold);
        list_.fade = 255;
    } else if (press_.active && press_.onButton && press_.button.act != Act::Tab && press_.button.act != Act::ModalBlock) {
        const Button& b = press_.button;   // a thin highlight on what the finger is on
        list_.outline(b.x - 1, b.y - 1, b.w + 2, b.h + 2, hudAlpha(kGold, 200));
    }
    {   // Identity vs view (pageSignature): only an identity change re-lands the focus
        // and bumps the generation, so a queued press from the old page never fires on
        // the new one. A view change (the page turn / scroll / stepper / filter a
        // queued press's own predecessors just made) keeps the generation - the queued
        // press is judged by the button identity at its aim - and keeps the focus
        // where it is while that same button is still under it; a different button
        // there re-lands the focus (no generation bump: the queue is not stale, the
        // highlight just must not silently become another row).
        const uint64_t sig = pageSignature(g, false);   // identity, not selection or view
        const uint64_t vsig = pageSignature(g, false, false, true);
        if (focusSigInit_ && sig != focusSig_) { if (focusOn_) focusStale_ = true; ++focusGen_; }
        else if (focusSigInit_ && vsig != viewSig_ && focusOn_ && !focusStale_ && focusBtnValid_) {
            const Button* b = hit(focusX_, focusY_);
            const bool same = b && b->act == focusBtn_.act &&
                              (b->arg == focusBtn_.arg || argFollowsView(b->act)) &&
                              b->infoKind == focusBtn_.infoKind && b->dragKind == focusBtn_.dragKind &&
                              b->infoId == focusBtn_.infoId && b->dragId == focusBtn_.dragId &&
                              b->guid == focusBtn_.guid && b->back == focusBtn_.back;
            if (!same) focusStale_ = true;
        }
        focusSig_ = sig;
        viewSig_ = vsig;
        backSig_ = pageSignature(g, false, true, true);
        focusSigInit_ = true;
    }
    if (focusOn_ && focusStale_) focusStale_ = !focusFirst();   // the page changed: re-land, or stay stale while nothing is focusable (the old spot is not a focus)
    rememberFocus();
    if (focusOn_ && !focusStale_)   // WoWVita: menu buttons - the focused button, a double gold frame
        if (const Button* b = hit(focusX_, focusY_); b && focusable(*b)) {
            list_.outline(b->x - 2, b->y - 2, b->w + 4, b->h + 4, kGold);
            list_.outline(b->x - 1, b->y - 1, b->w + 2, b->h + 2, hudAlpha(kGold, 160));
        }
    return true;
}

// The signature of the page the buttons belong to (strengths in game_ui.hpp).
// Identity: panel/tab/sub-pages/overlays, whose window it is, and the content rows
// and money under the spots - a change means a press captured on the old page is
// stale (an NPC window opening by itself, a confirm, a card, another stock list).
// View: how that same page is being looked at - its page, scroll, stepper counts,
// filters, folds, zoom, keyboard shift/page, chat destination. A view change is
// what a repeatable press itself does, so it must neither drop the presses queued
// behind it nor yank the focus: those presses are judged by button identity, and
// arg-only rows carry a guid stamp (region()) so a row swapped by a page turn or
// filter still drops. Selection: which row is picked, full strength only.
uint64_t GameUi::pageSignature(const w3n::GameSession& g, bool selection, bool ignoreSet, bool view) const {
    const bool vw = selection || view;   // view state mixes in at view/full strength, never into identity
    uint64_t sig = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { sig ^= v + 0x9e3779b97f4a7c15ull; sig *= 1099511628211ull; };
    auto mixStr = [&](const std::string& s) {   // a whole name, not just its length: another sender of the same length is another page
        mix((uint64_t)s.size());
        for (char c : s) mix((uint64_t)(unsigned char)c);
    };
    mix((uint64_t)panel(g)); mix((uint64_t)tab_); mix((uint64_t)open_);
    mix((uint64_t)(subBags_ + 8 * subSpells_ + 64 * subSocial_ + 512 * logView_ + 4096 * subSettings_));   // Settings sub-page too: a finger held over its change taps nothing (SubView re-lands focus itself)
    mix((uint64_t)(compPage_ + 8 * realmPage_ + 64 * vendorMode_ + 512 * mailView_ + 4096 * auctionMode_ +
                   32768 * bankMode_ + 262144 * talentTree_ + 2097152 * mapMode_ + 16777216 * compGearView_));
    mix((uint64_t)(bindTier_ + (ignoreSet ? 0 : 8 * shownSet_ + 64 * shownCompSet_)));   // the picker tier/set under the focus
    mix((card_ ? 1 : 0) | (bindArmed_ ? 2 : 0) | (drag_.active ? 4 : 0) | (phrases_ ? 8 : 0) |
        (kb_.on ? 16 : 0) | (petFeedList_ ? 32 : 0) | (moveOpen_ ? 64 : 0) | (splitOpen_ ? 128 : 0) |
        (useOnPick_ ? 256 : 0) | (craftPick_ ? 512 : 0) | (lootPick_ >= 0 ? 1024 : 0) | (compGiveOpen_ ? 2048 : 0));
    if (vw) {
        mix((uint64_t)(page_ + 4096 * (bagFilter_ + 1) + 32768 * chatChannel_));
        mix((uint64_t)(4096 * vendorPage_ + 2097152 * questScroll_));
    }
    if (selection) {
        mix((uint64_t)(selected_ + 64 * (socialSel_ + 1) + 4096 * (talentSel_ + 1) + 262144 * (vendorSel_ + 1)));
        mix((uint64_t)((realmSel_ + 1) + 64 * (rewardPick_ + 1)));
    }
    mix(questKey_); mix(windowNpc_); mix(infoEntry_); mix(infoSpell_);
    mix((uint64_t)confirmAct_ + 256 * (uint64_t)(confirmArg_ + 1));
    mix(confirmKey_);   // who/what the question is about, not just which act it runs
    if (open_ == Panel::Confirm) mixStr(confirmText_);
    if (vw) mix((uint64_t)compFilter_ + 8 * (uint64_t)compClass_ + 64 * (uint64_t)compRole_ + 512 * (uint64_t)(compSpec_ + 1));   // companion filters: view
    mix(compGearGuid_); mix((uint64_t)(compGearSlot_ + 1));
    if (selection) mix((uint64_t)(compGearSel_ + 1));
    mix(mapPickMap_); mix(mapPickArea_);
    if (selection) mix(skillSel_);
    // The rest of what decides what sits under a spot (omitted before: a press captured
    // on one of these pages fired on the next - another NPC's window, another roll,
    // a different selection/page of the same panel).
    if (vw) mix((uint64_t)(compGearScroll_ + 1) + 4096 * (uint64_t)compGivePage_ + 262144 * (uint64_t)compGiveQty_);
    if (selection) mix((uint64_t)(compGiveSel_ + 1) + 4096 * (uint64_t)(compPickArg_ + 1));   // compPickArg follows the picked row: selection, not identity
    mix((compPickInBag_ ? 1 : 0) | (compPickHeirloom_ ? 2 : 0) | (compGearReturn_ ? 4 : 0) | (place_.on ? 64 : 0));
    if (vw) mix((trainerAll_ ? 8 : 0) | (craftHaveMats_ ? 16 : 0) | (pinned_ ? 32 : 0));   // filters/pin: view
    // Wardrobe target/slot/page/preset/draft are selections the player just made:
    // identity here yanked the pad focus to the first button after every pick.
    // The wardrobe's content (targets/items, below) is the page identity.
    if (selection) {
        mix(lookTarget_); mix((uint64_t)lookSlot_ + 64 * (uint64_t)lookPage_ + 4096 * (uint64_t)lookPreset_);
        for (uint32_t v : lookDraft_) mix(v);
    }
    if (vw) {
        mix((uint64_t)bookPage_ + 4096 * (uint64_t)bookLine_ + 262144 * (uint64_t)chatScroll_ +
            16777216 * (uint64_t)mapZoom_);
        mix(skillFolded_);
        mix((uint64_t)craftChipOff_ + 64 * (uint64_t)craftLeft_ + 4096 * (uint64_t)splitCount_);
        mix((uint64_t)auctionCat_ + 4096 * (uint64_t)auctionSub_ + 262144 * (uint64_t)auctionHours_);
    }
    mix(craftSkill_);
    if (selection) mix(craftSel_);
    mix(ignoreSet ? 0 : 262144 * (uint64_t)shownSection_ + 16777216 * (uint64_t)shownSet_ + 1073741824ull * (uint64_t)shownCompSet_);
    if (selection) {
        mix((uint64_t)(bankSel_ + 1) + 64 * (uint64_t)(bankBagSel_ + 1) + 4096 * (uint64_t)(taxiSel_ + 1) +
            262144 * (uint64_t)(mailSel_ + 1) + 16777216 * (uint64_t)(auctionSel_ + 1));
        mix((uint64_t)(auctionSellItem_ + 1) + 64 * (uint64_t)(tradeSel_ + 1));
        mix((uint64_t)(petSel_ + 1) + 64 * (uint64_t)(feedSel_ + 1) + 4096 * (uint64_t)(stableSel_ + 1) +
            262144 * (uint64_t)(trainerSel_ + 1) + 16777216 * (uint64_t)(logSel_ + 1));
        mix(buffSel_);
    }
    mix(inspect_); mix(useOnSpell_); mix((uint64_t)deathKey_);
    if (vw) mix((uint64_t)itemTipScroll_);
    mix((uint64_t)infoReturn_ + 16 * (uint64_t)confirmReturn_ + 256 * (uint64_t)kbReturn_);
    // The session's windows themselves: the same panel at another NPC / corpse / roll /
    // invite / trade partner is another page.
    mix(g.vendor.npc); mix(g.trainer.npc); mix(g.gossip.npc); mix((uint64_t)g.gossip.textId);
    mix(g.lootWindow.guid); mix((uint64_t)g.lootWindow.items.size());
    mix((uint64_t)g.lootRolls.size());
    if (!g.lootRolls.empty()) { mix(g.lootRolls[0].looted); mix(g.lootRolls[0].itemId); mix(g.lootRolls[0].slot); }
    mix(g.bank.npc); mix(g.taxi.npc); mix(g.mail.box); mix(g.auction.npc); mix(g.stable.npc);
    mix(g.wardrobe.npc); mix(g.wardrobe.revision);
    if (vw) mix(g.book.page);   // turning a book's page is view: Next repeats
    mix(g.trade.with); mix((uint64_t)g.trade.phase);
    mix(g.binderConfirm);   // whose inn the question is about: another innkeeper is another page
    mix(g.duel.arbiter); mix(g.duel.opponent);
    mix((g.duel.challenged ? 1 : 0) | (g.duel.asked ? 2 : 0));   // theirs to accept vs ours to cancel: not the same question
    if (g.duel.challenged || g.duel.asked) mixStr(g.duel.opponentName);
    mixStr(g.groupInviteFrom); mixStr(g.guildInviteFrom); mixStr(g.guildInviteName);
    // A resurrection offer is who offers it (and whether it sickens), not just that one
    // is up: deathKey_'s bit alone let a queued Accept land on the next offerer, and
    // the same for the spirit healer waiting on a yes.
    mix(g.resurrectOffer.active ? g.resurrectOffer.from : 0);
    mix(g.resurrectOffer.active && g.resurrectOffer.sickness ? 1 : 0);
    if (g.resurrectOffer.active) mixStr(g.resurrectOffer.name);
    mix(g.spiritHealerConfirm);
    mix(g.questDialog.npc); mix(g.questDialog.quest); mix((uint64_t)g.questDialog.kind);
    // Identity the signature used to omit: another bind / picker target / content
    // list under the same panel is another page, and a press or queued press
    // captured on the old one must not fire on it. The keyboard's shift/caps/page,
    // the phrase page, the chat destination, the mail attachment pick and the map
    // pan/toggles are view instead: the press that changes them repeats, and a
    // queued key/row is judged by its own arg/stamp on the new layout.
    mix(kb_.numbers ? 1 : 0);   // which keyboard was asked for is identity; its shift/page below is view
    if (vw) {
        mix((uint64_t)phrasePage_ + 16 * (kb_.shift ? 1 : 0) + 32 * (kb_.caps ? 1 : 0) + 64 * (uint64_t)kb_.page);
        for (char c : chatDest_) mix((uint64_t)(unsigned char)c);
        mix((uint64_t)(mailItem_ + 1));
        mix((uint64_t)(mapCu_ * 4096) + 8192 * (uint64_t)(mapCv_ * 4096) +
            (mapPanned_ ? 1ull << 40 : 0) + (mapUnits_ ? 1ull << 41 : 0) + (mapQuests_ ? 1ull << 42 : 0));
    }
    mix((uint64_t)bindWhat_.type + 256 * (uint64_t)bindWhat_.id);
    mix(useOnFrom_.guid); mix(useOnFrom_.entry); mix(infoItem_.guid); mix(infoItem_.entry);
    mix(vendorNpc_); mix(compassQuest_);
    mix((compChangeBag_ ? 1 : 0) | (compResizeAvailable_ ? 2 : 0) | (bigText_ ? 4 : 0) | (windowEnlarged_ ? 8 : 0));
    if (panel(g) == Panel::Context) mix(g.target());   // the context menu is the target's; elsewhere a target change is a selection, not a new page
    for (const auto& r : g.lootRolls) { mix(r.looted); mix(r.itemId); mix(r.slot); }
    mix((uint64_t)g.gossip.options.size() + 64 * (uint64_t)g.gossip.quests.size());
    mix((uint64_t)g.vendor.items.size()); mix((uint64_t)g.trainer.spells.size());
    mix((uint64_t)g.questDialog.list.size() + 64 * (uint64_t)g.questDialog.choices.size() +
        4096 * (uint64_t)g.questDialog.rewards.size() + 262144 * (uint64_t)g.questDialog.required.size() +
        (g.questDialog.completable ? 1ull << 40 : 0));
    mix((uint64_t)g.mail.mails.size()); mix((uint64_t)g.auction.results.size() + 64 * (uint64_t)g.auction.owned.size());
    mix((uint64_t)g.stable.pets.size()); mix(g.pet.guid); mix((uint64_t)g.pet.spells.size());
    for (const auto& it : g.trade.myItems) mix(it.guid);
    // Dynamic rows themselves, not just their counts: a queued press captures
    // act/arg (often a row index), so a list whose rows changed under the same
    // size - another vendor stock, mail, auction page, gossip menu - is another
    // page, and the queued press must drop instead of pressing the new row.
    // Gated to their own panel: background churn (nearby units come and go,
    // mail arrives, a roster refreshes) must not yank focus in another window.
    // Nearby/party rows carry their guid on the button itself instead.
    const Panel pn = panel(g);
    if (pn == Panel::Vendor || pn == Panel::Confirm)   // under a confirm too: its target rows are not gated out
        for (const auto& it : g.vendor.items) { mix(it.slot); mix(it.entry); mix(it.price); mix(it.stock); mix(it.buyCount); }
    if ((pn == Panel::Vendor || pn == Panel::Confirm) && vendorMode_ == 2)
        for (const auto& it : g.buybackItems()) { mix(it.guid); mix(it.slot); mix(it.entry); mix(it.count); mix(it.price); }
    if (pn == Panel::Vendor && vendorMode_ == 3) {   // companion repair quotes: the money on each Repair button
        for (const auto& m : g.party.members) mix(m.guid);
        for (const auto& q : g.companionRepairQuotes) { mix(q.first); mix(q.second); }
    }
    if (pn == Panel::Trainer || pn == Panel::Confirm) for (const auto& sp : g.trainer.spells) { mix(sp.spell); mix(sp.state); mix(sp.cost); }
    if (pn == Panel::Gossip) {
        for (const auto& o : g.gossip.options) { mix(o.index); for (char c : o.text) mix((uint64_t)(unsigned char)c); }
        for (const auto& q : g.gossip.quests) mix(q.id);
    }
    if (pn == Panel::Quest) {
        for (const auto& q : g.questDialog.list) mix(q.id);
        for (const auto* lines : {&g.questDialog.choices, &g.questDialog.rewards, &g.questDialog.required})
            for (const auto& l : *lines) { mix(l.item); mix(l.count); }
    }
    if (pn == Panel::Loot) for (const auto& it : g.lootWindow.items) { mix(it.slot); mix(it.itemId); mix(it.count); }
    if (pn == Panel::Loot && lootPick_ >= 0) {   // the Give-and-equip picker: its loot row and the companion rows (cache) it lists
        mix((uint64_t)(lootPick_ + 1));
        for (const auto& v : g.companionGearCache) {
            mix(v.guid); mix(v.status); mix(v.cls); mix(v.level);
            for (uint32_t e : v.equipment) mix(e);
        }
    }
    if (pn == Panel::Mail || pn == Panel::Confirm)   // the money on a letter too: Take / Delete queued on one amount must not land on another
        for (const auto& m : g.mail.mails) { mix(m.id); mix(m.sender); mix(m.item); mix(m.money); mix(m.cod); mix(m.itemCount); }
    if (pn == Panel::Auction || pn == Panel::Confirm) {   // the prices too: a bid raised under a queued Bid / Buy must drop it, not pay the new price
        for (const auto& a : g.auction.results) { mix(a.id); mix(a.item); mix(a.bid); mix(a.buyout); mix(a.nextBid()); mix(a.count); }
        for (const auto& a : g.auction.owned) { mix(a.id); mix(a.item); mix(a.bid); mix(a.buyout); mix(a.nextBid()); mix(a.count); }
    }
    if (pn == Panel::Stable || pn == Panel::Confirm) {
        mix(g.stable.slots);
        for (const auto& pet : g.stable.pets) { mix(pet.number); mix(pet.entry); mix(pet.slot); mix(pet.level); }
    }
    if (pn == Panel::Taxi) { mix(g.taxi.current); for (uint32_t w : g.taxi.mask) mix(w); }
    if (pn == Panel::Wardrobe) {
        for (const auto& t : g.wardrobe.targets) mix(t.guid);
        for (uint32_t e : g.wardrobe.items) mix(e);
    }
    // The social lists and the quest log draw under Panel::Tabs on their own tabs,
    // not under Panel::Menu: gated there, their rows could change under a queued
    // press (arg is a row index) and the press landed on whoever took the row.
    if ((pn == Panel::Tabs || pn == Panel::Confirm) && tab_ == Tab::Social) {
        for (const auto& m : g.party.members) mix(m.guid);
        for (const auto& f : g.friends) mix(f.guid);
        for (uint64_t v : g.ignored) mix(v);
        for (const auto& m : g.guild.members) mix(m.guid);
    }
    if ((pn == Panel::Tabs || pn == Panel::Confirm) && tab_ == Tab::Quests)
        for (uint32_t v : logIds_) mix(v);
    if (pn == Panel::Pet) {
        for (uint32_t sp : g.pet.spells) mix(sp);
        for (uint64_t v : petFeedShown_) mix(v);
    }
    if (pn == Panel::Trade) {   // the gold and who has accepted too: an Accept queued on one offer must not seal another
        for (const auto& sl : g.trade.theirs.slots) {
            mix(sl.entry); mix(sl.count); mix(sl.display); mix(sl.enchant); mix(sl.randomProperty);
            mix((uint64_t)sl.durability << 32 | sl.maxDurability);
        }
        for (const auto& sl : g.trade.mine.slots) {
            mix(sl.entry); mix(sl.count); mix(sl.display); mix(sl.enchant); mix(sl.randomProperty);
            mix((uint64_t)sl.durability << 32 | sl.maxDurability);
        }
        mix(g.trade.mine.gold); mix(g.trade.theirs.gold);
        mix((g.trade.weAccepted ? 1 : 0) | (g.trade.theyAccepted ? 2 : 0));
    }
    return sig;
}

// ------------------------------------------------------------------ WoWVita: menu buttons (the D-pad between tap regions)
bool GameUi::focusable(const Button& b) const {
    if (b.w <= 0 || b.h <= 0 || b.act == Act::ModalBlock) return false;   // the covered area itself is never a landing
    // While the item card is up, navigation stays on the card: D-pad focus on a button
    // under it let Cross close the card and tap that button in one press.
    if (card_ && b.act != Act::CardClose && b.act != Act::CardLink && b.act != Act::ItemTipScroll) return false;
    // The quick-phrases window is modal for navigation the same way: it is drawn over
    // the chat lines, and the channel tabs above it and the item links under it stayed
    // highlightable and D-pad reachable through it. Only its own buttons take the
    // focus while it is up (Circle closes it, as a tap on More still does).
    if (!card_ && phrases_ && drawnPanel_ == Panel::Tabs && tab_ == Tab::Chat && !b.phrases) return false;   // only while drawn: a modal over the chat keeps its own nav
    // The assignment window is modal for navigation too: it is drawn over the page
    // (the spellbook, say), whose buttons stay registered underneath, and any whose
    // centre no hotkey cell happens to cover used to stay highlightable and D-pad
    // reachable through the window. Only the window's own buttons - the hotkey
    // cells, its tier tabs and Cancel - take the focus while it is up.
    if (!card_ && (bindArmed_ || drag_.active) && !b.picker) return false;
    if (b.act == Act::Tab && drawnPanel_ != Panel::Tabs) return false;   // a modal panel keeps navigation: Down must not escape to the tab bar
    if (b.act == Act::Pin || b.act == Act::Enlarge) return false;   // header chrome, touch only: Up from a sub-tab landed on it
    const int cx = b.cx(), cy = b.cy();
    if (cx < 0 || cy < 0 || cx >= kTouchW || cy >= kTouchH) return false;
    return hit(cx, cy) == &b;   // (not covered by an overlay drawn later, not scrolled out of a list)
}

void GameUi::setFocus(bool on) {
    if (on == focusOn_) return;
    focusOn_ = on;
    ++focusGen_;
    dirty_ = true;
    focusStale_ = on && !focusFirst();   // nothing focusable yet: stale, not the last session's spot
    rememberFocus();
}

void GameUi::rememberFocus() {
    const Button* b = focusOn_ && !focusStale_ ? hit(focusX_, focusY_) : nullptr;
    focusBtnValid_ = b != nullptr;
    if (b) focusBtn_ = *b;
}

const GameUi::Button* GameUi::safeFocusButton() const {
    // Where a fresh landing (or a re-landing after the focused button vanished) goes:
    // never the destructive half of a pair. Geometry alone put the focus on Yes /
    // Accept / Need - they are drawn left of No / Decline / Pass - so one Cross
    // pressed with the window's arrival, or after a button disappeared under the
    // focus, answered the question the dangerous way. Settings lands on the sub-tab
    // already open (pressing it again changes nothing), not on Controls.
    auto find = [&](Act act, int arg) -> const Button* {
        for (const Button& b : buttons_)
            if (b.act == act && b.arg == arg && focusable(b)) return &b;
        return nullptr;
    };
    switch (drawnPanel_) {
        case Panel::Confirm: return find(Act::ConfirmNo, 0);
        case Panel::Invite: return find(Act::InviteNo, 0);   // Decline, or Cancel for our own duel request
        case Panel::Roll: return find(Act::RollVote, w3n::kRollPass);
        case Panel::Binder: return find(Act::BinderNo, 0);
        case Panel::Trade: return find(Act::TradeAnswer, 0);   // Decline (only the Asked page draws it)
        case Panel::Death:
            if (const Button* b = find(Act::ResDecline, 0)) return b;
            return find(Act::HealerNo, 0);
        case Panel::Tabs:
            if (tab_ == Tab::Settings) {
                // page ids 5/6 are Graphics page 2 / the Controls overview: their sub-tab
                int t = subSettings_;
#if defined(W3D_COMPAT)
                t = t == 5 ? 2 : t == 6 ? 0 : t;
#endif
                if (t < 0 || t > 4) t = 0;
                for (const Button& b : buttons_)   // the sub-tab row only: the pinned More / back
                    if (b.act == Act::SubView && b.arg == t && b.y < kTop + 20 && focusable(b)) return &b;   // buttons share its args at the bottom
            }
            return nullptr;
        default: return nullptr;
    }
}

bool GameUi::focusFirst() {   // the safe default, else the first button of the window's content (top left), else the first there is
    const Button* best = safeFocusButton();
    if (!best) {
        // The safe half is not focusable (covered, say): the destructive half is still
        // never a landing - no default at all beats Yes / Accept / Need by geometry.
        auto excluded = [&](const Button& b) {
            switch (drawnPanel_) {
                case Panel::Confirm: return b.act == Act::ConfirmYes;
                case Panel::Invite: return b.act == Act::InviteYes;
                case Panel::Roll: return b.act == Act::RollVote && b.arg != w3n::kRollPass;
                case Panel::Binder: return b.act == Act::BinderYes;
                case Panel::Trade: return b.act == Act::TradeAnswer && b.arg != 0;
                case Panel::Death: return b.act == Act::ResAccept || b.act == Act::HealerYes;
                case Panel::Tabs:   // Settings: another sub-tab is not the landing either (the first row is)
                    return tab_ == Tab::Settings && b.act == Act::SubView && b.arg < 5 && b.y < kTop + 20;
                default: return false;
            }
        };
        for (const Button& b : buttons_)   // (in the content: not the header's pin, not the tab bar)
            if (focusable(b) && !excluded(b) && b.act != Act::Tab && b.y >= kTop &&
                (!best || b.cy() * 4 + b.cx() < best->cy() * 4 + best->cx()))
                best = &b;
        if (!best)
            for (const Button& b : buttons_)
                if (focusable(b) && !excluded(b)) { best = &b; break; }
    }
    if (best) { focusX_ = best->cx(); focusY_ = best->cy(); focusBtn_ = *best; focusBtnValid_ = true; }
    return best != nullptr;
}

bool GameUi::focusSnap() {
    if (!focusOn_) return false;
    if (focusStale_) { focusStale_ = !focusFirst(); return !focusStale_; }   // no focusable button: still stale, the old spot presses nothing
    if (const Button* b = hit(focusX_, focusY_))
        if (focusable(*b)) return true;
    // The focused button vanished (or was covered) within the page. Snapping to the
    // nearest button put the focus on whatever destructive neighbour was closest -
    // Greed beside a vanished Need, the next setting beside a vanished row - and a
    // Cross pressed that frame fired it. Re-land on the safe default / first button
    // instead, and report false so that frame's press aims nowhere: the next press
    // is a deliberate one on a focus the player has seen.
    focusStale_ = !focusFirst();
    dirty_ = true;
    return false;
}

void GameUi::focusMove(int dx, int dy) {
    if (!focusOn_ || !focusSnap()) return;   // stale / nothing focusable: land first, never move from the old spot
    const Button* cur = hit(focusX_, focusY_);
    const Button* best = nullptr;
    int64_t bestScore = INT64_MAX;   // (build 18: was 1L << 40 - 0 with the Vita's 32-bit long, so nothing ever won)
    // Up/down first takes the nearest row that way, however far its buttons sit to the
    // side: a settings page's rows start right of their labels, so from the leftmost
    // sub-tab the first row is far sideways and a plain cone skipped every row for the
    // full-width button (or the tab bar) at the bottom. Only with no row near does the
    // cone decide, and left/right's cone is tighter: at a row's edge it stays put
    // instead of jumping diagonally to a sub-tab or the tab bar. A left/right move to a
    // button outside the current row is only for a near neighbour, too: the top
    // settings rows sit far right of their labels, so the sub-tabs up-left passed the
    // cone on distance alone and Left teleported diagonally to them.
    for (int tier = 0; tier < 2 && !best; ++tier)
    for (const Button& b : buttons_) {
        if (&b == cur || !focusable(b)) continue;
        // how far that way (from the current button's edge, so a wide row's neighbours count) and how far off the line
        const int ox = b.cx() - focusX_, oy = b.cy() - focusY_;
        const int along = dx ? ox * dx : oy * dy;
        if (along <= 2) continue;
        int off = dx ? oy : ox;
        if (off < 0) off = -off;
        bool sameRow = false;
        if (cur) {   // a button overlapping the current one across the move is straight on, but
                     // the centre distance still breaks ties: a wide button's whole next row
                     // overlaps it, and zeroing the offset sent Down to the row's leftmost
                     // button (the Fight tab, the first sub-tab) wherever the focus sat
            if (dx && b.y < cur->y + cur->h && b.y + b.h > cur->y) { off /= 4; sameRow = true; }
            if (dy && b.x < cur->x + cur->w && b.x + b.w > cur->x) off /= 4;
        }
        if (dx && cur && !sameRow && along > 48) continue;   // no far diagonal jump sideways
        const bool nearRow = dy && along <= 56;
        if ((tier == 0) != nearRow) continue;
        if (!nearRow && off * (dx ? 3 : 2) > along && !(dy && cur && b.x < cur->x + cur->w && b.x + b.w > cur->x)) continue;
        const int64_t score = nearRow ? (int64_t)off + (int64_t)along * 16   // the nearest row first, then the nearest centre in it
                                      : (int64_t)along + (int64_t)off * 3;
        if (score < bestScore) { bestScore = score; best = &b; }
    }
    if (!best) return;
    focusX_ = best->cx();
    focusY_ = best->cy();
    focusBtn_ = *best;
    focusBtnValid_ = true;
    dirty_ = true;
}

// ------------------------------------------------------------------ WoWVita: reading a book, a letter, a plaque
void GameUi::drawBook(w3n::GameSession& g, const Input& in) {
    if (g.book.page != bookPage_) { bookPage_ = g.book.page; bookLine_ = 0; }
    uint32_t next = 0;
    const std::string* text = g.pageText(g.book.page, &next, in.nowMs);
    window(4, kTop + 2, kTouchW - 8, kContentH - 4, true);
    const int x0 = 12, y0 = kTop + 8, lineH = 12, maxW = kTouchW - 24;
    const int rows = (kContentH - 44) / lineH;
    if (!text) {
        list_.textCentered(kTouchW / 2, kTop + 60, tr("Loading...", "Загрузка..."), kGrey, true, Font::Normal);
    } else {
        // the server's codes: $B a line break, $N our name; some books are HTML (<P>, <BR/>): tags out, breaks kept
        std::string t;
        for (size_t i = 0; i < text->size(); ++i) {
            const char c = (*text)[i];
            if (c == '$' && i + 1 < text->size()) {
                const char k = (char)toupper((unsigned char)(*text)[i + 1]);
                if (k == 'B') { t += '\n'; ++i; continue; }
                if (k == 'N') { t += in.selfName ? in.selfName : ""; ++i; continue; }
            }
            if (c == '<') {
                const size_t e = text->find('>', i);
                if (e != std::string::npos) {
                    std::string tag = text->substr(i + 1, e - i - 1);
                    for (char& ch : tag) ch = (char)toupper((unsigned char)ch);
                    if (tag.rfind("BR", 0) == 0 || tag == "/P" || tag.rfind("/H", 0) == 0) t += '\n';
                    i = e;
                    continue;
                }
            }
            if (c == '\r') continue;
            t += c;
        }
        std::vector<std::string> lines;
        size_t s0 = 0;
        while (s0 <= t.size()) {
            const size_t e = t.find('\n', s0);
            const std::string para = t.substr(s0, e == std::string::npos ? std::string::npos : e - s0);
            if (para.empty()) lines.push_back("");
            else for (const std::string& l : HudList::wrap(para, maxW, Font::Small)) lines.push_back(l);
            if (e == std::string::npos) break;
            s0 = e + 1;
        }
        if (bookLine_ > std::max(0, (int)lines.size() - rows)) bookLine_ = std::max(0, (int)lines.size() - rows);
        for (int i = 0; i < rows && bookLine_ + i < (int)lines.size(); ++i)
            list_.text(x0, y0 + i * lineH, lines[bookLine_ + i], kText, false, Font::Small);
        const bool moreBelow = bookLine_ + rows < (int)lines.size();
        // Previous / Next: through this page's lines first, then the pages
        const int by = kTop + kContentH - 30;
        const bool canBack = bookLine_ > 0 || !g.book.back.empty();
        const bool canOn = moreBelow || next != 0;
        btn(10, by, 80, 24, tr("< Back", "< Назад"), Act::BookPrev, bookLine_ > 0 ? rows - 1 : 0,
            canBack ? Style::Normal : Style::Disabled, Font::Small);
        btn(kTouchW / 2 - 40, by, 80, 24, tr("Close", "Закрыть"), Act::BookClose, 0, Style::Normal, Font::Small);
        btn(kTouchW - 90, by, 80, 24, tr("Next >", "Далее >"), Act::BookNext, moreBelow ? rows - 1 : 0,
            canOn ? Style::Primary : Style::Disabled, Font::Small);
        return;
    }
    btn(kTouchW / 2 - 40, kTop + kContentH - 30, 80, 24, tr("Close", "Закрыть"), Act::BookClose, 0, Style::Normal, Font::Small);
}
