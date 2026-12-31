#include "portrait.hpp"
#include "../../common/save_paths.h"   // datapaths: side files live with the chosen version\'s packs
// game_ui_tabs.cpp — the eight tabs of the touch screen (UI stages 3/4/6) and the START menu / target menu.
#include <cstdio>
#include <cmath>
#include <ctime>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <initializer_list>

#include "game_ui.hpp"
#include "game_ui_gear.hpp"
#include "buttons.hpp"
#include "chat_color.hpp"
#include "text.hpp"
#include "ui_style.hpp"
#include "offline/offline_options.hpp"
#include "../../platform/include/cpu_affinity.h"   // WoWVita: fourth CPU core status (Settings > Graphics > More)

using namespace ui;

const char* gameUiPhrase(int i);
const char* equipSlotShort(uint8_t slot);   // defined below (the enchant picker); the use-on-item picker uses it too

namespace {

// The identity a queued press must match (Button::guid) when it is more than
// one number, as in game_ui_windows.cpp.
uint64_t stampId(uint64_t a, uint64_t b, uint64_t c = 0, uint64_t d = 0) {
    uint64_t h = 1469598103934665603ull;
    for (uint64_t v : {a, b, c, d}) { h ^= v + 0x9e3779b97f4a7c15ull; h *= 1099511628211ull; }
    return h;
}

float dist3(const float a[3], const float b[3]) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

uint32_t reactionColor(const w3n::GameSession& g, const w3n::WorldObject& o) {
    if (o.dead()) return kGrey;
    const w3n::Rank r = g.shownReaction(o);
    if (o.type == w3n::ObjType::Player) return (uint8_t)r <= (uint8_t)w3n::Rank::Hostile ? kRed : kBlue;
    if ((uint8_t)r <= (uint8_t)w3n::Rank::Hostile) return kRed;
    if (r == w3n::Rank::Unfriendly) return kOrange;
    if (r == w3n::Rank::Neutral) return kYellow;
    return kGreen;
}

// Chat tabs: 0 all, 1 say (and other nearby speech), 2 group, 3 guild, 4 whispers, 5 channels, 6 system / combat / loot
bool chatInChannel(uint8_t type, int ch) {
    using namespace w3n;
    switch (ch) {
        case 1: return type == Chat::Say || type == Chat::Yell || type == Chat::Emote || type == Chat::TextEmote ||
                       type == Chat::MonsterSay || type == Chat::MonsterYell || type == Chat::MonsterEmote;
        case 2: return type == Chat::Party || type == Chat::Raid || type == Chat::RaidLeader || type == Chat::RaidWarning;
        case 3: return type == Chat::Guild || type == Chat::Officer;
        case 4: return type == Chat::Whisper || type == Chat::WhisperInform || type == Chat::MonsterWhisper || type == Chat::Afk ||
                       type == Chat::Dnd || type == Chat::Ignored;
        case 5: return type == Chat::Channel || type == Chat::ChannelNotice;
        case 6: return type == Chat::System || type == Chat::Local || type == Chat::Loot || type == Chat::Skill;
        default: return true;
    }
}

const char* slotShortName(int s) {
    static const char* en[19] = {"Head", "Neck", "Shoul", "Shirt", "Chest", "Waist", "Legs", "Feet", "Wrist", "Hands",
                                 "Ring", "Ring", "Trink", "Trink", "Back", "Main", "Off", "Range", "Tabard"};
    static const char* ru[19] = {"Голова", "Шея", "Плечи", "Рубаш", "Грудь", "Пояс", "Ноги", "Ступни", "Запяст", "Кисти",
                                 "Кольцо", "Кольцо", "Аксес", "Аксес", "Спина", "Пр.рука", "Лев.рука", "Дальн", "Гербовая"};
    static const char* es[19] = {"Cabeza", "Cuello", "Hombro", "Camisa", "Pecho", "Cintura", "Piernas", "Pies", "Muñeca", "Manos",
                                 "Anillo", "Anillo", "Abalorio", "Abalorio", "Espalda", "Mano der.", "Mano izq.", "Distancia", "Tabardo"};
    static const char* de[19] = {"Kopf", "Hals", "Schulter", "Hemd", "Brust", "Taille", "Beine", "Füße", "Handgelenk", "Hände",
                                 "Ring", "Ring", "Schmuck", "Schmuck", "Rücken", "Haupthand", "Nebenhand", "Distanz", "Wappenrock"};
    static const char* fr[19] = {"Tête", "Cou", "Épaule", "Chemise", "Torse", "Taille", "Jambes", "Pieds", "Poignet", "Mains",
                                 "Anneau", "Anneau", "Bijou", "Bijou", "Dos", "Main droite", "Main gauche", "Distance", "Tabard"};
    static const char* pt[19] = {"Cabeça", "Pescoço", "Ombro", "Camisa", "Peito", "Cintura", "Pernas", "Pés", "Pulso", "Mãos",
                                 "Anel", "Anel", "Berloque", "Berloque", "Costas", "Mão dir.", "Mão esq.", "Distância", "Tabardo"};
    if (s < 0 || s >= 19) return s >= 19 && s < 23 ? tr("Bag", "Сумка") : "";
    // 7.15: the slot short names have their own table: "Back" / "Off" are also buttons and toggles in tr().
    if (g_lang == 1) return ru[s];
    if (g_lang == 2) return es[s];
    if (g_lang == 3) return de[s];
    if (g_lang == 4) return fr[s];
    if (g_lang == 5) return pt[s];
    return en[s];
}

std::string secs(uint32_t ms) {
    unsigned s = (unsigned)((ms + 999) / 1000);
    if (s >= 3600) return std::to_string(s / 3600) + tr("h", "ч");
    if (s >= 60) return std::to_string(s / 60) + tr("m", "м");
    return std::to_string(s);
}

}  // namespace

// ------------------------------------------------------------------ Combat: party, target of target, auras, cooldowns, nearby
void GameUi::drawCombat(w3n::GameSession& g, const Input& in) {
    const int L = 4, LW = 154, R = 164, RW = 152;
    const int stripH = g.pet.active ? 36 : 0;   // UI stage 13: the pet's buttons take the bottom
    const int limitY = kTabY - stripH;
    rows_.clear();
    list_.text(L, kTop + 2, tr("Group and nearby", "Группа и рядом"), kGold);
    int y = kTop + 14;
    // WoWVita batch H: a raid - a compact grid, three to a row (name and a health bar), our subgroup first
    if (g.party.raid && g.party.members.size() > 4) {
        const int cw = LW / 3, ch = 13;
        int k = 0;
        for (const w3n::PartyMember& pm : g.party.members) {
            const int cx = L + (k % 3) * cw, cy = y + (k / 3) * ch;
            if (cy > limitY - ch - 26) break;
            w3n::PartyMember v = g.memberView(pm);
            const bool tgt = g.target() == pm.guid;
            const bool dead = (pm.status & 0xC) || (v.statsKnown && v.maxHp && !v.hp);
            list_.rect(cx, cy, cw - 1, ch - 1, tgt ? kRowSel : ((pm.subgroup & 0x7F) % 2 ? kRowAlt : kRow));
            if (tgt) list_.outline(cx, cy, cw - 1, ch - 1, kGold);
            list_.textFit(cx + 1, cy, pm.name, cw - 3, dead ? kGrey : kText, false, Font::Small);
            if (!dead && v.maxHp) list_.bar(cx + 1, cy + ch - 3, cw - 3, 2, (float)v.hp / v.maxHp, hudRgba(30, 200, 30));
            rows_.push_back(pm.guid);
            region(cx, cy, cw - 1, ch - 1, Act::TargetUnit, (int)rows_.size() - 1).guid = pm.guid;
            ++k;
        }
        y += ((k + 2) / 3) * ch + 2;
    }
    // party members first
    for (const w3n::PartyMember& pm : g.party.members) {
        if (g.party.raid && g.party.members.size() > 4) break;
        if (y > limitY - 26) break;
        w3n::PartyMember v = g.memberView(pm);
        const bool tgt = g.target() == pm.guid;
        list_.rect(L, y, LW, 24, tgt ? kRowSel : kRow);
        if (tgt) list_.outline(L, y, LW, 24, kGold);
        std::string nm = (g.party.leader == pm.guid ? "◆" : "") + pm.name;
        list_.textFit(L + 3, y + 1, nm, 110, !pm.online() ? kGrey : kText, false);
        if (v.level) list_.textRight(L + LW - 3, y + 1, std::to_string(v.level), kGold, false);
        if (!pm.online()) list_.text(L + 3, y + 12, tr("Offline", "Не в сети"), kGrey, false);
        else if (pm.status & 0x8) list_.text(L + 3, y + 12, tr("Ghost", "Призрак"), kCyan, false);
        else if ((pm.status & 0x4) || (v.statsKnown && v.maxHp && !v.hp)) list_.text(L + 3, y + 12, tr("Dead", "Мёртв"), kGrey, false);
        else {
            list_.bar(L + 3, y + 13, LW - 6, 5, v.maxHp ? (float)v.hp / v.maxHp : 0, hudRgba(30, 200, 30));
            if (v.maxPower) list_.rect(L + 3, y + 20, (int)((LW - 6) * (float)v.power / v.maxPower), 2, powerColor(v.powerType));
        }
        rows_.push_back(pm.guid);
        region(L, y, LW, 24, Act::TargetUnit, (int)rows_.size() - 1).guid = pm.guid;
        y += 26;
    }
    // nearby units by distance
    struct Near { float d; const w3n::WorldObject* o; };
    std::vector<Near> near;
    for (auto& [guid, o] : g.objects.all()) {
        if (o.self || !o.hasPos || !o.isUnitLike() || g.inParty(guid)) continue;
        float p[3];
        o.positionAt(in.nowMs, p);
        near.push_back({dist3(p, in.pos), &o});
    }
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    for (const Near& n : near) {
        if (y > limitY - 24) break;
        const w3n::WorldObject& o = *n.o;
        const bool tgt = g.target() == o.guid, aimed = o.guid == aim_;
        list_.rect(L, y, LW, 22, tgt ? kRowSel : kRowAlt);
        if (tgt || aimed) list_.outline(L, y, LW, 22, tgt ? kGold : kCyan);
        std::string nm = o.name.empty() ? std::string("...") : o.name;
        list_.textFit(L + 3, y + 1, nm, 100, reactionColor(g, o), false);
        char b[24];
        snprintf(b, sizeof b, "%.0f%s", n.d, tr("yd", "м"));
        list_.textRight(L + LW - 3, y + 1, b, kGrey, false);
        list_.text(L + 106, y + 1, "L" + std::to_string(o.level()), kGold, false);
        float f = o.maxHealth() ? (float)o.health() / o.maxHealth() : 0;
        list_.rect(L + 3, y + 14, (int)((LW - 6) * f), 4, o.dead() ? kGrey : hudRgba(30, 190, 30));
        rows_.push_back(o.guid);
        region(L, y, LW, 22, Act::TargetUnit, (int)rows_.size() - 1).guid = o.guid;   // queued identity
        y += 24;
    }
    if (rows_.empty()) list_.text(L + 4, kTop + 20, tr("Nobody around.", "Рядом никого."), kGrey);

    // right column: target of target
    int ry = kTop + 2;
    list_.text(R, ry, tr("Target of target", "Цель цели"), kGold);
    ry += 12;
    window(R, ry, RW, 26);
    const w3n::WorldObject* t = g.objects.find(g.target());
    const w3n::WorldObject* tt = t && !t->dead() ? g.objects.find(g.targetOf(t->guid)) : nullptr;
    if (tt) {
        std::string nm = tt->self ? std::string(in.selfName) : tt->name;
        list_.textFit(R + 4, ry + 2, nm, RW - 8, tt->self ? kRed : reactionColor(g, *tt), false);
        list_.bar(R + 4, ry + 16, RW - 8, 5, tt->maxHealth() ? (float)tt->health() / tt->maxHealth() : 0, hudRgba(30, 200, 30));
    } else {
        list_.text(R + 4, ry + 7, t ? tr("(none)", "(нет)") : tr("No target", "Нет цели"), kGrey, false);
    }
    ry += 30;
    // our effects: weapon enchantments (purple, #193) and auras; tap = details (cancel there), long press too
    list_.text(R, ry, tr("Your effects", "Ваши эффекты"), kGold);
    ry += 12;
    std::vector<w3n::GameSession::EffectView> av = g.selfEffects(in.nowMs);
    if (av.empty()) list_.text(R + 2, ry + 4, tr("none", "нет"), kGrey, false);
    for (size_t i = 0; i < av.size() && i < 12; ++i) {
        const w3n::GameSession::EffectView& a = av[i];
        int x = R + (int)(i % 6) * 25, yy = ry + (int)(i / 6) * 30;
        iconBox(x + 1, yy + 1, 22, spellIcon(a.spell), a.name,
                a.weaponEnchant ? hudRgba(160, 90, 255) : a.debuff ? kRed : kFrame);
        if (a.stacks > 1) list_.textRight(x + 24, yy + 12, std::to_string(a.stacks), kYellow, true);
        else if (a.charges > 1) list_.textRight(x + 24, yy + 12, std::to_string(a.charges), kYellow, true);
        if (a.leftMs) list_.textCentered(x + 12, yy + 22, secs(a.leftMs), a.leftMs < 10000 ? kRed : kText, true);
        if (a.spell) {
            Button& b = region(x, yy, 25, 30, Act::BuffPick, (int)a.spell);
            b.infoKind = 3;
            b.infoId = a.spell;
        }
    }
    ry += av.size() > 6 ? 62 : 32;
    // cooldowns of the bars' spells
    list_.text(R, ry, tr("Cooldowns", "Перезарядка"), kGold);
    ry += 12;
    int shown = 0;
    if (barsView_) {
        std::vector<uint32_t> seen;
        for (int s = 0; s < kPadSlots && ry + 20 <= limitY; ++s) {
            const ActionSlot& a = barsView_->at(s);
            if (a.type == ActionSlot::Empty || a.type > ActionSlot::Item) continue;
            const uint32_t key = a.type == ActionSlot::Spell ? a.id : (a.id | 0x80000000u);
            if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
            seen.push_back(key);
            const bool item = a.type == ActionSlot::Item;   // UI stage 12: items too
            uint32_t cd = item ? g.itemCooldownLeftMs(a.id, in.nowMs) : g.cooldownLeftMs(a.id, in.nowMs);
            if (cd <= 1500) continue;   // the global cooldown is not news
            const std::string nm = item ? g.itemName(a.id) : g.spellNames.name(a.id);
            iconBox(R + 1, ry + 1, 16, item ? itemIcon(g, a.id) : spellIcon(a.id), nm, kFrameDim, true);
            list_.textFit(R + 22, ry + 2, nm, RW - 52, kText, false);
            list_.textRight(R + RW - 2, ry + 2, secs(cd), kYellow, false);
            ry += 20;
            ++shown;
        }
    }
    if (!shown) list_.text(R + 2, ry + 2, tr("all ready", "всё готово"), kGrey, false);
    if (g.cast.active) btn(R, limitY - 24, RW, 22, tr("Cancel the cast", "Прервать заклинание"), Act::CancelCast, 0, Style::Danger, Font::Small);
    petStrip(g, in);
}

// ------------------------------------------------------------------ the pet's buttons (UI stage 13)
// Orders (attack / follow / stay), stances (passive / defensive / aggressive), the pet's castable spells (the server's bar
// slots 3..6) and the button that opens the pet window. Tap = do it; drag onto the crossbars = bind it.
int GameUi::petStrip(w3n::GameSession& g, const Input& in) {
    if (!g.pet.active) return 0;
    const int y = kTabY - 31, cell = 26, gap = 2;
    list_.rect(2, y - 4, kTouchW - 4, 34, kRowAlt);
    static const uint32_t kCmds[6] = {kPetCmdAttack, kPetCmdFollow, kPetCmdStay, kPetCmdPassive, kPetCmdDefensive, kPetCmdAggressive};
    int x = 5;
    for (int i = 0; i < 6; ++i) {
        const uint32_t id = kCmds[i];
        const ActionSlot a{ActionSlot::PetCmd, id};
        iconBox(x, y, cell, actionIcon(g, a), petCmdName(id), petCmdActive(g, id) ? kGold : kFrameDim, !g.pet.enabled);
        Button& b = region(x, y, cell, cell, Act::PetCommand, (int)id);
        b.dragKind = 3;
        b.dragId = id;
        x += cell + gap + (i == 2 ? 4 : 0);
    }
    x += 4;
    for (int slot = 3; slot < 7 && x + cell < kTouchW - 34; ++slot) {
        const uint32_t sp = w3n::PetState::spellOf(g.pet.bar[slot]);
        const uint8_t ty = w3n::PetState::typeOf(g.pet.bar[slot]);
        if (!sp || ty == w3n::PetAct::Command || ty == w3n::PetAct::Reaction) continue;
        const uint32_t cd = g.petCooldownLeftMs(sp, in.nowMs);
        iconBox(x, y, cell, spellIcon(sp), g.spellNames.name(sp), ty == w3n::PetAct::Enabled ? kGreen : kFrameDim, cd > 1500 || ty == w3n::PetAct::Passive || !g.pet.enabled);
        if (cd > 1500) list_.textCentered(x + cell / 2, y + 8, secs(cd), kYellow, true);
        if (ty == w3n::PetAct::Enabled) list_.rect(x + cell - 6, y + 1, 5, 5, kYellow);   // auto-cast on
        if (ty != w3n::PetAct::Passive) {
            Button& b = region(x, y, cell, cell, Act::PetCast, (int)sp);
            b.dragKind = 4;
            b.dragId = sp;
            b.infoKind = 2;
            b.infoId = sp;
        }
        x += cell + gap;
    }
    btn(kTouchW - 34, y, 30, cell, "...", Act::PetOpen, 0, Style::Normal, Font::Small);
    return 36;
}


// ------------------------------------------------------------------ Map: the zone (or continent) with us, units, quest givers
void GameUi::drawMap(w3n::GameSession& g, const Input& in) {
    const int mx = 2, my = kTop + 2, mw = 258, mh = 172;
    // 6.69: our zone / our continent / the whole world / what a tap picked (mapMode_)
    ui::MapView mv;
    bool worldView = false;
    switch (mapMode_) {
        case 1: mv = assets().continent(in.mapId); break;
        case 2: mv = assets().world(); worldView = true; break;
        case 3: mv = mapPickArea_ ? assets().zoneByArea(mapPickArea_) : assets().continent(mapPickMap_); break;
        default: mv = assets().zoneAt(in.mapId, in.pos[0], in.pos[1], in.zone); break;
    }
    const bool worldStandIn = worldView && !mv.ok();   // an older pack: no picture of the world, two buttons on a plain panel
    list_.rect(mx, my, mw, mh, hudRgba(20, 26, 30));
    float pu = 0.5f, pv = 0.5f;
    auto worldToUv = [&](float x, float y, float* u, float* v) {
        if (!mv.ok() || mv.m->mapId != in.mapId) return false;   // (the world and the other continent show none of our position)
        *u = (mv.m->left - y) / (mv.m->left - mv.m->right);
        *v = (mv.m->top - x) / (mv.m->top - mv.m->bottom);
        return true;
    };
    // the visible window of the picture (zoom around us)
    float u0 = 0, v0 = 0, span = 1.0f / (float)mapZoom_;
    const bool onMap = mv.ok() && worldToUv(in.pos[0], in.pos[1], &pu, &pv) && pu >= 0 && pu <= 1 && pv >= 0 && pv <= 1;
    if (mv.ok()) {
        if (mapZoom_ > 1) {
            if (mapPanned_) { u0 = mapCu_ - span / 2; v0 = mapCv_ - span / 2; }   // 6.69: moved by the stylus
            else if (onMap) { u0 = pu - span / 2; v0 = pv - span / 2; }
            else { u0 = 0.5f - span / 2; v0 = 0.5f - span / 2; }
            u0 = std::clamp(u0, 0.0f, 1.0f - span);
            v0 = std::clamp(v0, 0.0f, 1.0f - span);
        }
        list_.imagePart(mx, my, mw, mh, mv.image, u0, v0, u0 + span, v0 + span);
    } else if (worldStandIn) {
        list_.rect(mx + mw / 2, my, 1, mh, hudRgba(60, 70, 80));
    } else {   // no map in the pack: a schematic around us, 60 yd to the edge, north up
        for (int k = 1; k < 4; ++k) {
            list_.rect(mx, my + mh * k / 4, mw, 1, hudRgba(40, 50, 56));
            list_.rect(mx + mw * k / 4, my, 1, mh, hudRgba(40, 50, 56));
        }
        char why[96];
        if (!assets().loaded())
            snprintf(why, sizeof why, "%s", tr("no ui.w3dp", "нет ui.w3dp"));
        else if (!assets().mapCount())
            snprintf(why, sizeof why, "%s", tr("ui.w3dp has no maps (log_ui: maps)", "в ui.w3dp нет карт (log_ui: maps)"));
        else
            snprintf(why, sizeof why, "%s", trFormat("no map #%u in ui.w3dp (%u maps)", "нет карты #%u в ui.w3dp (карт: %u)",
                     {(unsigned)in.mapId, (unsigned)assets().mapCount()}).c_str());
        list_.textCentered(mx + mw / 2, my + mh - 12, why, kGrey, false);
    }
    list_.outline(mx - 1, my - 1, mw + 2, mh + 2, kFrame);
    mapShown_ = mv.ok() ? mv.m : nullptr;
    mapU0_ = u0; mapV0_ = v0; mapSpan_ = mv.ok() ? span : 1.0f;
    mapRectX_ = mx; mapRectY_ = my; mapRectW_ = mw; mapRectH_ = mh;
    if (mv.ok() || worldStandIn) region(mx, my, mw, mh, Act::MapTap, 0);   // 6.69: taps open zones, a drag moves the picture
    // world -> screen
    const float yardsPerPx = 60.0f * 2 / mh;
    auto toScreen = [&](float x, float y, int* sx, int* sy) {
        if (mv.ok()) {
            float u = u0, v = v0;
            if (!worldToUv(x, y, &u, &v)) return false;
            *sx = mx + (int)((u - u0) / span * mw);
            *sy = my + (int)((v - v0) / span * mh);
        } else {   // north (+x) up, west (+y) left
            *sx = mx + mw / 2 - (int)((y - in.pos[1]) / yardsPerPx);
            *sy = my + mh / 2 - (int)((x - in.pos[0]) / yardsPerPx);
        }
        return *sx >= mx && *sx < mx + mw && *sy >= my && *sy < my + mh;
    };
    list_.clip(mx, my, mw, mh);
    // 6.63: the areas of the followed quests (Questie's data, questdb.bin): translucent discs in the quest's colour over what its
    // objectives ask for; a finished quest shows where to hand it in
    if (mapQuests_ && !watch_.ids().empty()) {
        openQuestDb();   // the running version's questdb.bin (bundled copy is classic-only)
        auto zoneToWorld = [&](const ui::MapView& zm, float px, float py, float* wx, float* wy) {
            *wy = zm.m->left - (px / 10000.0f) * (zm.m->left - zm.m->right);
            *wx = zm.m->top - (py / 10000.0f) * (zm.m->top - zm.m->bottom);
        };
        std::vector<std::pair<uint32_t, ui::MapView>> zones;   // (the lookups of this frame)
        auto zoneOf = [&](uint32_t area) -> const ui::MapView* {
            for (auto& z : zones) if (z.first == area) return z.second.ok() ? &z.second : nullptr;
            zones.push_back({area, assets().zoneByArea(area)});
            return zones.back().second.ok() ? &zones.back().second : nullptr;
        };
        auto disc = [&](int cx, int cy, int r, uint32_t col) {
            if (cx + r < mx || cx - r > mx + mw || cy + r < my || cy - r > my + mh) return;
            if (r <= 2) { list_.rect(cx - 1, cy - 1, 3, 3, col); return; }
            for (int dy = -r; dy <= r; dy += 2) {
                const int hw = (int)sqrtf((float)(r * r - dy * dy));
                list_.rect(cx - hw, cy + dy, 2 * hw + 1, 2, col);
            }
        };
        int drawn = 0;
        for (uint32_t qid : watch_.ids()) {
            const questdb::Quest* qd = questAreas(qid);
            if (!qd) continue;
            const int slot = watch_.slot(qid);
            const w3n::QuestLogEntry* le = nullptr;
            std::vector<w3n::QuestLogEntry> log = g.questLog();
            for (const w3n::QuestLogEntry& e : log) if (e.id == qid) { le = &e; break; }
            if (!le) continue;
            const w3n::QuestInfo* qi = g.questInfoIfKnown(qid);
            // which of the quest's own objectives (server slots 0..3) is this Questie objective, and is it done. By id first; when the ids
            // differ (a kill credit of another creature, a variant of the object) by position among the objectives of the same kind
            // (6.76: before, an objective that was not found by id counted as not done - so a finished stage kept its areas on the map)
            auto objectiveDone = [&](const questdb::Objective& ob) {
                if (le->complete) return true;
                if (!qi) return false;
                int slotOf = -1;
                std::vector<int> sameKind;   // the server's objectives of this kind, in slot order
                for (int j = 0; j < 4; ++j) {
                    const w3n::QuestInfo::Objective& so = qi->obj[j];
                    if (ob.kind == questdb::kItem) {
                        if (!so.item || !so.itemCount) continue;
                        sameKind.push_back(j);
                        if (so.item == ob.id) slotOf = j;
                    } else if (so.creatureOrGo && so.count) {
                        const bool go = (so.creatureOrGo & 0x80000000u) != 0;
                        if (go != (ob.kind == questdb::kObject)) continue;
                        sameKind.push_back(j);
                        if ((so.creatureOrGo & 0x7FFFFFFFu) == ob.id) slotOf = j;
                    }
                }
                if (slotOf < 0) {   // by position among Questie's objectives of the same kind
                    size_t idx = 0;
                    for (const questdb::Objective& o2 : qd->obj) {
                        if (&o2 == &ob) break;
                        if (o2.kind == ob.kind) ++idx;
                    }
                    if (idx < sameKind.size() && ob.kind != questdb::kExplore) slotOf = sameKind[idx];
                }
                if (slotOf < 0) return false;
                const w3n::QuestInfo::Objective& so = qi->obj[slotOf];
                if (ob.kind == questdb::kItem) return g.itemCount(so.item) >= so.itemCount;
                return le->kills[slotOf] >= so.count;
            };
            auto markAt = [&](const questdb::Pt& p, const char* glyph, uint32_t col) {
                float wx, wy; int sx, sy;
                if (qd->world) {   // version 2: the world position itself
                    if (p.area != in.mapId) return;
                    wx = p.x; wy = p.y;
                } else {
                    const ui::MapView* zm = zoneOf(p.area);
                    if (!zm || zm->m->mapId != in.mapId) return;
                    zoneToWorld(*zm, p.x, p.y, &wx, &wy);
                }
                if (toScreen(wx, wy, &sx, &sy)) { list_.rect(sx - 5, sy - 5, 11, 11, hudRgba(0, 0, 0, 170)); list_.textCentered(sx, sy - 6, glyph, col, true, Font::Normal); }
            };
            if (le->complete) {   // hand it in
                for (const questdb::Pt& p : qd->end) markAt(p, "?", kQuestGold);
                continue;
            }
            for (const questdb::Objective& ob : qd->obj) {
                if (objectiveDone(ob)) continue;
                for (const questdb::Blob& b : ob.blobs) {
                    if (++drawn > 500) break;
                    float wx, wy, rYards; int sx, sy, ex, ey;
                    if (qd->world) {
                        if (b.area != in.mapId) continue;
                        wx = b.x; wy = b.y; rYards = b.r;
                    } else {
                        const ui::MapView* zm = zoneOf(b.area);
                        if (!zm || zm->m->mapId != in.mapId) continue;
                        zoneToWorld(*zm, b.x, b.y, &wx, &wy);
                        rYards = (b.r / 10000.0f) * (zm->m->left - zm->m->right);
                    }
                    if (!toScreen(wx, wy, &sx, &sy) || !toScreen(wx, wy - rYards, &ex, &ey)) continue;   // (off this map's picture)
                    const int r = std::clamp((int)lroundf(sqrtf((float)((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy)))), 2, 40);
                    disc(sx, sy, r, questSlotColor(slot, 85));
                    if (ob.kind != questdb::kKill || r <= 5) list_.rect(sx - 1, sy - 1, 3, 3, questSlotColor(slot));   // (a dot marks the middle)
                }
            }
        }
    }
    // units: quest givers as marks, others as dots by reaction
    for (auto& [guid, o] : g.objects.all()) {
        if (!o.hasPos || o.self || !o.isUnitLike()) continue;
        float p[3];
        o.positionAt(in.nowMs, p);
        int sx, sy;
        if (!toScreen(p[0], p[1], &sx, &sy)) continue;
        uint32_t st = g.questGiverStatus(guid);
        const char* mark = st && !o.dead() ? w3n::questMarkGlyph(st) : "";
        if (mark[0]) {
            ui::Image qi = assets().sprite(mark[0] == '!' ? "quest_new" : "quest_done");
            if (qi.ok() && !w3n::questMarkGrey(st)) list_.image(sx - 6, sy - 6, 12, 12, qi);
            else list_.textCentered(sx, sy - 6, mark, w3n::questMarkGrey(st) ? kGrey : kQuestGold, true, Font::Normal);
        } else if (mapUnits_ || !mv.ok()) {   // 6.63: the creatures' dots only when asked for (the Units button)
            list_.rect(sx - 1, sy - 1, 3, 3, reactionColor(g, o));
            if (guid == g.target()) list_.outline(sx - 3, sy - 3, 7, 7, kGold);
        }
    }
    // party members (also out of range: their last reported position)
    for (const w3n::PartyMember& pm : g.party.members) {
        float px = 0, py = 0;
        const w3n::WorldObject* o = g.objects.find(pm.guid);
        if (o && o->hasPos) { float p[3]; o->positionAt(in.nowMs, p); px = p[0]; py = p[1]; }
        else if (pm.statsKnown && (pm.x || pm.y)) { px = pm.x; py = pm.y; }
        else continue;
        int sx, sy;
        if (toScreen(px, py, &sx, &sy)) { list_.rect(sx - 2, sy - 2, 5, 5, kBlue); list_.outline(sx - 3, sy - 3, 7, 7, kBlack); }
    }
    // our corpse (the place of death): a little skull, while dead or a ghost
    if ((g.life() == w3n::Life::Ghost || g.life() == w3n::Life::Dead) && g.corpse.known && g.corpse.map == in.mapId) {
        int sx, sy;
        if (toScreen(g.corpse.x, g.corpse.y, &sx, &sy)) {
            static const char* const kSkull[8] = {
                "..XXXXX..", ".XXXXXXX.", ".XOOXOOX.", ".XOOXOOX.",
                ".XXXXXXX.", "..XXOXX..", "..XXXXX..", "..X.X.X.."};
            list_.rect(sx - 5, sy - 5, 11, 10, kBlack);
            for (int r = 0; r < 8; r++)
                for (int c = 0; c < 9; c++) {
                    char ch = kSkull[r][c];
                    if (ch == 'X') list_.rect(sx - 4 + c, sy - 4 + r, 1, 1, kWhite);
                    else if (ch == 'O') list_.rect(sx - 4 + c, sy - 4 + r, 1, 1, kBlack);
                }
        }
    }
    // 6.82: the spirit healer (a gold cross) while a ghost
    if (g.life() == w3n::Life::Ghost && g.healer.known && g.healer.map == in.mapId) {
        int sx, sy;
        if (toScreen(g.healer.x, g.healer.y, &sx, &sy)) {
            list_.rect(sx - 4, sy - 1, 9, 3, kGold);
            list_.rect(sx - 1, sy - 4, 3, 9, kGold);
            list_.outline(sx - 5, sy - 5, 11, 11, kBlack);
        }
    }
    // us: the arrow sprite turned to our facing (north up), else a dot with a nose
    {
        int sx, sy;
        if (toScreen(in.pos[0], in.pos[1], &sx, &sy)) {
            int k = (int)lroundf(in.yaw / 0.39269908f);
            k = ((k % 16) + 16) % 16;
            ui::Image ar = assets().sprite(("arrow" + std::to_string(k)).c_str());
            if (ar.ok()) list_.image(sx - 8, sy - 8, 16, 16, ar);
            else {
                list_.rect(sx - 2, sy - 2, 5, 5, kYellow);
                list_.outline(sx - 3, sy - 3, 7, 7, kBlack);
                int nx = sx - (int)lroundf(sinf(in.yaw) * 6), ny = sy - (int)lroundf(cosf(in.yaw) * 6);
                list_.rect(nx - 1, ny - 1, 3, 3, kYellow);
            }
        }
    }
    // 6.69: the world: the two continents' names (ours in gold) over the picture, the stylus on one lights it
    if (worldView) {
        const bool down = press_.active && press_.onButton && press_.button.act == Act::MapTap;
        const int px = down ? (press_.x < mx + mw / 2 ? 0 : 1) : -1;
        const char* nm[2] = {tr("Kalimdor", "Калимдор"), tr("Eastern Kingdoms", "Восточные королевства")};
        const uint32_t mine = in.mapId == 1 ? 0 : 1;
        for (int k = 0; k < 2; ++k) {
            const int cx = mx + (k == 0 ? mw / 4 : mw * 3 / 4);
            if (px == k) list_.rect(mx + (k == 0 ? 0 : mw / 2), my, mw / 2, mh, hudRgba(255, 220, 120, 50));
            const int w = HudList::width(nm[k], Font::Normal);
            list_.rect(cx - w / 2 - 4, my + mh / 2 - 8, w + 8, 16, hudRgba(0, 0, 0, 150));
            list_.textCentered(cx, my + mh / 2 - 7, nm[k], (uint32_t)k == mine && (in.mapId == 0 || in.mapId == 1) ? kGold : kText, true, Font::Normal);
        }
    } else if (mv.ok() && mv.m->areaId == 0) {
        // a continent: while the stylus is down on it, the zone under it is outlined with its name
        if (press_.active && press_.onButton && press_.button.act == Act::MapTap && !press_.moved) {
            const float u = u0 + (float)(press_.x - mx) / mw * span, v = v0 + (float)(press_.y - my) / mh * span;
            const float wy = mv.m->left - u * (mv.m->left - mv.m->right), wx = mv.m->top - v * (mv.m->top - mv.m->bottom);
            uint32_t shapeZone = 0;
            ui::MapView z = zoneUnder(in, mv.m->mapId, wx, wy, &shapeZone);
            if (z.ok() && z.m->areaId && shapeZone) {
                // 7.04: the zone as it is shaped (as the original lights it): the map's pixels whose terrain belongs to it,
                // sampled every 2 px and joined into runs per row, with a gold edge where the zone ends
                const int st = 2, cols = (mw + st - 1) / st, rows = (mh + st - 1) / st;
                std::vector<uint8_t> in2((size_t)cols * rows, 0);
                for (int r = 0; r < rows; ++r) {
                    const float vv = v0 + (r * st + st * 0.5f) / mh * span;
                    const float px = mv.m->top - vv * (mv.m->top - mv.m->bottom);
                    for (int c = 0; c < cols; ++c) {
                        const float uu = u0 + (c * st + st * 0.5f) / mw * span;
                        const float py = mv.m->left - uu * (mv.m->left - mv.m->right);
                        in2[(size_t)r * cols + c] = in.zoneAtPoint(mv.m->mapId, px, py) == shapeZone;
                    }
                }
                auto at = [&](int c, int r) { return c >= 0 && r >= 0 && c < cols && r < rows && in2[(size_t)r * cols + c]; };
                for (int r = 0; r < rows; ++r)
                    for (int c = 0; c < cols;) {
                        if (!at(c, r)) { ++c; continue; }
                        int e = c;
                        while (at(e, r)) ++e;
                        list_.rect(mx + c * st, my + r * st, (e - c) * st, st, hudRgba(255, 220, 120, 60));
                        for (int k = c; k < e; ++k)   // the edge: a cell with a neighbour outside the zone
                            if (!at(k - 1, r) || !at(k + 1, r) || !at(k, r - 1) || !at(k, r + 1))
                                list_.rect(mx + k * st, my + r * st, st, st, kGold);
                        c = e;
                    }
            } else if (z.ok() && z.m->areaId) {   // the terrain's areas are not known here: the zone's rectangle, as before
                auto edge = [&](float zx, float zy, int* sx, int* sy) {
                    *sx = mx + (int)(((mv.m->left - zy) / (mv.m->left - mv.m->right) - u0) / span * mw);
                    *sy = my + (int)(((mv.m->top - zx) / (mv.m->top - mv.m->bottom) - v0) / span * mh);
                };
                int ax, ay, bx2, by2;
                edge(z.m->top, z.m->left, &ax, &ay);
                edge(z.m->bottom, z.m->right, &bx2, &by2);
                list_.rect(ax, ay, bx2 - ax, by2 - ay, hudRgba(255, 220, 120, 45));
                list_.outline(ax, ay, bx2 - ax, by2 - ay, kGold);
            }
            if (z.ok() && z.m->areaId) {
                const int w = HudList::width(z.name, Font::Normal);
                list_.rect(mx + mw / 2 - w / 2 - 4, my + mh - 18, w + 8, 16, hudRgba(0, 0, 0, 170));
                list_.textCentered(mx + mw / 2, my + mh - 17, z.name, kGold, true, Font::Normal);
            }
        }
    }
    list_.noClip();
    list_.clip(0, kTop, kTouchW, kContentH);
    // zone name and the tracked quest over the map
    if (mv.ok() || worldStandIn) {
        std::string title = mv.ok() ? mv.name : std::string("World");
        if (worldView) title = tr("World", "Мир");
        else if (mv.m->areaId == 0 && mv.m->mapId == 0) title = tr("Eastern Kingdoms", "Восточные королевства");
        else if (mv.m->areaId == 0 && mv.m->mapId == 1) title = tr("Kalimdor", "Калимдор");
        int w = HudList::width(title, Font::Normal);
        list_.rect(mx, my, w + 8, 16, hudRgba(0, 0, 0, 140));
        list_.text(mx + 4, my + 1, title, kGold, true, Font::Normal);
    }
    if (mapQuests_ && !watch_.ids().empty()) {   // 6.63: the legend of the followed quests
        const int n = (int)watch_.ids().size();
        const int ty = my + mh - n * 12 - 2;
        list_.rect(mx, ty - 1, mw, n * 12 + 3, hudRgba(0, 0, 0, 150));
        int k = 0;
        for (uint32_t qid : watch_.ids()) {
            bool done = false;
            for (const w3n::QuestLogEntry& e : g.questLog()) if (e.id == qid) done = e.complete;
            list_.rect(mx + 3, ty + 12 * k + 2, 8, 8, questSlotColor(k));
            list_.textFit(mx + 15, ty + 12 * k, trText(g.questTitleKnown(qid)), mw - 20, done ? kGreen : kText, true);
            ++k;
        }
    }
    // controls
    const int bx = 266, bw = 50;
    // 6.69: Zone (ours) / Continent / World; a tap on the world picks a continent, a tap on a continent a zone; "Zone" comes back
    btn(bx, kTop + 2, bw, 19, tr("Zone", "Зона"), Act::MapMode, 0, mapMode_ == 0 ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(bx, kTop + 22, bw, 19, tr("Contin.", "Контин."), Act::MapMode, 1, mapMode_ == 1 || (mapMode_ == 3 && !mapPickArea_) ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(bx, kTop + 42, bw, 19, tr("World", "Мир"), Act::MapMode, 2, mapMode_ == 2 ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(bx, kTop + 63, bw, 20, "+", Act::MapZoom, mapZoom_ * 2, mapZoom_ < 4 ? Style::Normal : Style::Disabled, Font::Large);
    btn(bx, kTop + 84, bw, 20, "-", Act::MapZoom, mapZoom_ / 2, mapZoom_ > 1 ? Style::Normal : Style::Disabled, Font::Large);
    char b[32];
    if (onMap) snprintf(b, sizeof b, "%.1f %.1f", pu * 100, pv * 100);
    else if (mv.ok() && mv.m->mapId == in.mapId) snprintf(b, sizeof b, "%.0f %.0f", in.pos[0], in.pos[1]);
    else b[0] = 0;
    list_.textCentered(bx + bw / 2, kTop + 107, b, kText);
    snprintf(b, sizeof b, "%s", (mapZoom_ > 1 ? trFormat("x%d drag", "x%d тяни", {mapZoom_})
                                               : trFormat("x%d", "x%d", {mapZoom_})).c_str());
    list_.textCentered(bx + bw / 2, kTop + 118, b, kGrey);
    // 6.63: what the map shows: the creatures' dots (off: they hid the map), the followed quests' areas
    btn(bx, kTop + 130, bw, 20, tr("Mobs", "Мобы"), Act::MapUnits, mapUnits_ ? 0 : 1, mapUnits_ ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(bx, kTop + 152, bw, 20, tr("Quests", "Задан."), Act::MapQuests, mapQuests_ ? 0 : 1, mapQuests_ ? Style::ToggleOn : Style::Toggle, Font::Small);
    if (g.newMail) {
        const int w = HudList::width(tr("Mail!", "Почта!"), Font::Normal);
        list_.rect(mx + mw - w - 8, my, w + 8, 16, hudRgba(0, 0, 0, 140));
        list_.text(mx + mw - w - 4, my + 1, tr("Mail!", "Почта!"), kYellow, true, Font::Normal);
    }
}

// ------------------------------------------------------------------ Chat: channel tabs, lines, keyboard, quick phrases
void GameUi::drawChat(w3n::GameSession& g, const Input& in) {
    (void)in;
    const char* names[7] = {tr("All", "Все"), tr("Say", "Рядом"), tr("Group", "Группа"), tr("Guild", "Гильд."), tr("Whisp.", "Шёпот"),
                            tr("Chan.", "Кан."), tr("System", "Систем.")};
    for (int i = 0; i < 7; ++i)
        btn(2 + i * 45, kTop + 2, 43, 18, names[i], Act::ChatChannel, i, chatChannel_ == i ? Style::ToggleOn : Style::Toggle, Font::Small);
    const Font f = listFont();
    const int lh = HudList::lineHeight(f), top = kTop + 24, bottom = kTabY - 28, rows = (bottom - top) / lh;
    // newest lines first, wrapped (cached: see chatCache_ in game_ui.hpp)
    using Line = ChatCacheLine;
    const bool cacheHit = chatCacheCount_ == g.chatCount && chatCacheSize_ == g.chat.size() &&
                          chatCacheNames_ == g.objects.stats.nameAnswers && chatCacheItems_ == g.itemAnswers &&
                          chatCacheChannel_ == chatChannel_ && chatCacheScroll_ == chatScroll_ &&
                          chatCacheFont_ == (int)f && chatCacheLang_ == ui::g_lang;
    std::vector<Line> lines;
    const int want = rows + chatScroll_ + 3;   // (three lines more than shown: the scroll-up button needs to know there is more above)
    if (cacheHit) lines = chatCache_;
    for (size_t i = cacheHit ? 0 : g.chat.size(); i-- > 0 && (int)lines.size() < want;) {
        const w3n::ChatLine& l = g.chat[i];
        if (!chatInChannel(l.type, chatChannel_)) continue;
        // 6.91: the line's items - links (|Hitem:N|h[Name]|h, shown without their codes) or our own loot lines (the entry kept with them)
        const std::string raw = g.lineText(l);
        std::vector<w3n::ItemLink> links = w3n::itemLinks(raw);
        if (links.empty() && l.type == w3n::Chat::Loot && !l.channel.empty()) {
            w3n::ItemLink k;
            k.entry = (uint32_t)strtoul(l.channel.c_str(), nullptr, 10);
            const size_t a = raw.find('['), b = raw.find(']', a == std::string::npos ? 0 : a);
            if (a != std::string::npos && b != std::string::npos) k.shown = raw.substr(a, b - a + 1);
            if (k.entry) links.push_back(k);
        }
        std::vector<std::string> w = HudList::wrap(trText(w3n::stripWowCodes(raw)), kTouchW - 10, f);
        // which item a wrapped row belongs to: the first link whose name (or its start / its end, when it is cut by the wrap) is on it
        auto itemOfRow = [&](const std::string& row) -> uint32_t {
            if (links.size() == 1) return links[0].entry;   // 6.95: one item in the line: every row of it opens that item (a wrap cannot lose it)
            for (const w3n::ItemLink& k : links) {
                if (k.shown.empty()) continue;
                const size_t n = std::min<size_t>(k.shown.size(), 6);
                if (row.find(k.shown) != std::string::npos || row.find(k.shown.substr(0, n)) != std::string::npos ||
                    row.find(k.shown.substr(k.shown.size() - n)) != std::string::npos)
                    return k.entry;
            }
            return 0;
        };
        for (size_t k = w.size(); k-- > 0 && (int)lines.size() < want;) lines.push_back({ui::chatColor(l.type), (k ? "  " : "") + w[k], itemOfRow(w[k])});
    }
    if (!cacheHit) {
        chatCache_ = lines;
        chatCacheCount_ = g.chatCount;
        chatCacheSize_ = g.chat.size();
        chatCacheNames_ = g.objects.stats.nameAnswers;
        chatCacheItems_ = g.itemAnswers;
        chatCacheChannel_ = chatChannel_;
        chatCacheScroll_ = chatScroll_;
        chatCacheFont_ = (int)f;
        chatCacheLang_ = ui::g_lang;
    }
    const int maxScroll = std::max(0, (int)lines.size() - rows);
    chatScroll_ = std::min(chatScroll_, maxScroll);
    list_.rect(2, top - 2, kTouchW - 4, bottom - top + 4, hudRgba(0, 0, 0, 90));
    for (int r = 0; r < rows; ++r) {
        int k = chatScroll_ + (rows - 1 - r);
        if (k < (int)lines.size()) {
            list_.text(5, top + r * lh, lines[k].text, lines[k].color, true, f);
            if (lines[k].item) {   // 6.91: a row with an item: underlined like a link, a tap shows the item
                list_.rect(5, top + r * lh + lh - 2, std::min(kTouchW - 10, HudList::width(lines[k].text, f)), 1, kCyan);
                region(2, top + r * lh, kTouchW - 4, lh, Act::ItemCard, (int)lines[k].item);
            }
        }
    }
    if (lines.empty()) list_.text(8, top + 4, tr("No messages.", "Сообщений нет."), kGrey);
    const int by = kTabY - 24;
    {   // the destination of Write (tap: the next one) - if it went away (left the group, the channel), say
        const std::vector<std::string> ds = chatDests(g);
        if (std::find(ds.begin(), ds.end(), chatDest_) == ds.end()) chatDest_ = "s";
    }
    btn(2, by, 64, 22, tr("Write", "Писать"), Act::ChatWrite, chatChannel_, Style::Primary, Font::Small);
    btn(68, by, 100, 22, chatDestLabel(g, chatDest_), Act::ChatDest, 0, Style::Normal, Font::Small);
    btn(170, by, 56, 22, tr("More", "Ещё"), Act::ChatPhrases, 0, phrases_ ? Style::ToggleOn : Style::Normal, Font::Small);
    btn(230, by, 42, 22, "▲", Act::ChatScroll, 3, chatScroll_ < maxScroll ? Style::Normal : Style::Disabled);
    btn(274, by, 42, 22, "▼", Act::ChatScroll, -3, chatScroll_ > 0 ? Style::Normal : Style::Disabled);
    if (phrases_) {   // quick phrases over the lines
        const size_t firstButton = buttons_.size();   // everything registered below is the window's own (focusable)
        region(20, kTop + 22, kTouchW - 40, 128, Act::ModalBlock, 2);   // the covered area first: gaps tap no chat link under it
        window(20, kTop + 22, kTouchW - 40, 128, true);
        // two pages: phrases, and (the animation stage) emotes (CMSG_TEXT_EMOTE) with sitting down / standing up
        btn(28, kTop + 27, 80, 18, tr("Phrases", "Фразы"), Act::EmotePick, 2000, phrasePage_ == 0 ? Style::ToggleOn : Style::Toggle, Font::Small);
        btn(112, kTop + 27, 80, 18, tr("Emotes", "Эмоции"), Act::EmotePick, 2001, phrasePage_ == 1 ? Style::ToggleOn : Style::Toggle, Font::Small);
        btn(196, kTop + 27, 80, 18, tr("Channels", "Каналы"), Act::EmotePick, 2002, phrasePage_ == 2 ? Style::ToggleOn : Style::Toggle, Font::Small);
        if (phrasePage_ == 2) {   // stage 5.46: the joined channels: write, list who is in, leave; and join another
            const std::vector<std::string>& ch = g.channelSlots();
            int row = 0;
            for (size_t i = 0; i < ch.size() && row < 4; ++i) {
                if (ch[i].empty()) continue;
                const int y = kTop + 49 + row * 20, n = (int)i + 1;
                std::string nm = ch[i];
                size_t dash = nm.find(" - ");
                if (dash != std::string::npos) nm.resize(dash);
                list_.text(30, y + 3, std::to_string(n) + ". " + nm, kText, true, Font::Small);
                btn(138, y, 48, 18, tr("Write", "Писать"), Act::ChannelSay, n, Style::Normal, Font::Small);
                btn(190, y, 40, 18, tr("Who", "Кто"), Act::ChannelList, n, Style::Normal, Font::Small);
                btn(234, y, 42, 18, tr("Leave", "Выйти"), Act::ChannelLeave, n, Style::Normal, Font::Small);
                ++row;
            }
            if (!row) list_.text(30, kTop + 56, tr("Not in any channel.", "Вы не в каналах."), kGrey, true, Font::Small);
            btn(28, kTop + 131, 120, 18, tr("Join channel...", "Войти в канал..."), Act::ChannelJoin, 0, Style::Primary, Font::Small);
        } else if (phrasePage_ == 0) {
            for (int i = 0; i < 8; ++i)
                btn(28 + (i % 2) * 134, kTop + 50 + (i / 2) * 24, 128, 22, gameUiPhrase(i), Act::PhrasePick, i, Style::Normal, Font::Small);
        } else {
            struct Em { const char* en; const char* ru; int id; };
            static const Em kEm[12] = {{"Wave", "Помахать", 101}, {"Bow", "Поклон", 17}, {"Cheer", "Ура", 21}, {"Dance", "Танец", 34},
                                       {"Laugh", "Смех", 60}, {"Point", "Указать", 72}, {"Salute", "Честь", 78}, {"Roar", "Рык", 75},
                                       {"Cry", "Плакать", 31}, {"Kneel", "На колено", 59}, {"Sleep", "Лечь", 1003}, {"Sit", "Сесть", 1000}};
            const w3n::WorldObject* me = g.selfObject();
            const bool down = me && me->standState() != 0;
            for (int i = 0; i < 12; ++i) {
                const bool toggle = kEm[i].id >= 1000;
                btn(28 + (i % 4) * 67, kTop + 50 + (i / 4) * 30, 63, 26, toggle && down ? tr("Stand", "Встать") : tr(kEm[i].en, kEm[i].ru),
                    Act::EmotePick, toggle && down ? 999 : kEm[i].id, Style::Normal, Font::Small);
            }
        }
        for (size_t i = firstButton; i < buttons_.size(); ++i) buttons_[i].phrases = true;
    }
}

// ------------------------------------------------------------------ Bags: a grid of the bags' contents
void GameUi::drawItems(w3n::GameSession& g, const Input& in) {
    (void)in;
    // 7.16: an item that goes on another item (a lure on the fishing pole, a weapon oil / a sharpening stone on a weapon):
    // the items it fits, worn ones first. A single target is used at once, so this page only appears when there is a choice.
    if (useOnPick_) {
        btn(2, kTop + 2, 72, 18, tr("Bags", "Сумки"), Act::SubView, 0, Style::ToggleOn, Font::Small);
        btn(76, kTop + 2, 84, 18, tr("Equipment", "Экипировка"), Act::SubView, 1, Style::Toggle, Font::Small);
        list_.textFit(6, kTop + 26, (useOnSpell_ ? g.spellNames.name(useOnSpell_) : g.itemName(useOnFrom_.entry)) + " - " + tr("pick an item", "выберите вещь"),
                      kTouchW - 12, kGold, true, Font::Small);
        std::vector<w3n::InvItem> items = useOnSpell_ ? g.spellItemTargets(useOnSpell_) : g.itemOnItemTargets(useOnFrom_);
        const bool roomy = windowEnlarged();
        const int cols = roomy ? 6 : 7, per = cols * 2, cell = roomy ? 50 : 42;
        const int pages = std::max(1, ((int)items.size() + per - 1) / per);
        page_ = std::min(page_, pages - 1);
        if (items.empty())
            list_.text(10, kTop + 52, tr("No item to use this on.", "Не на что применить."), kGrey, true, Font::Normal);
        for (int k = 0; k < per; ++k) {
            const int idx = page_ * per + k;
            if (idx >= (int)items.size()) break;
            const w3n::InvItem& it = items[idx];
            const int x = 6 + (k % cols) * cell, y = kTop + 44 + (k / cols) * cell;
            const w3n::ItemInfo* info = g.itemInfo(it.entry);
            itemGlow(it, x + 1, y + 1, cell - 4);
            iconBox(x + 1, y + 1, cell - 4, itemIcon(g, it.entry), g.itemName(it.entry), qualityColor(info ? info->quality : 1));
            if (it.equipped()) {   // worn: a gold corner and the slot's name under the icon
                list_.rect(x + 1, y + 1, 9, 9, kGold);
                list_.textCentered(x + cell / 2 - 1, y + cell - 12, equipSlotShort(it.slot), kGold, true, Font::Small);
            }
            Button& b = region(x - 1, y - 1, cell, cell, Act::UseOnItem, idx);
            b.infoKind = 4;
            b.infoId = it.entry;
            b.guid = it.guid;
        }
        const int by = kTabY - 24;
        btn(2, by, 70, 22, tr("Back", "Назад"), Act::UseOnBack, 0, Style::Normal, Font::Small);
        if (pages > 1) pager(by, page_, pages);
        return;
    }
    btn(2, kTop + 2, 72, 18, tr("Bags", "Сумки"), Act::SubView, 0, Style::ToggleOn, Font::Small);
    btn(76, kTop + 2, 84, 18, tr("Equipment", "Экипировка"), Act::SubView, 1, Style::Toggle, Font::Small);
    std::vector<w3n::InvItem> items = listed(g);
    const bool roomy = windowEnlarged();
    const int cols = roomy ? 6 : 7, rowsN = 3, per = cols * rowsN, cell = roomy ? 50 : 42;
    const int pages = std::max(1, ((int)items.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    if (selected_ >= (int)items.size()) selected_ = std::max(0, (int)items.size() - 1);
    const w3n::InvItem* sel = selected_ < (int)items.size() ? &items[selected_] : nullptr;
    btn(164, kTop + 2, 74, 18, bagLabel(g, bagFilter_), Act::SubView, 10, bagFilter_ >= 0 ? Style::ToggleOn : Style::Toggle, Font::Small);   // 6.95
    if (sel) {
        const w3n::ItemInfo* info = g.itemInfoIfKnown(sel->entry);
        list_.textFit(242, kTop + 5, g.itemName(*sel), kTouchW - 244, qualityColor(info ? info->quality : 1));
    }
    if (items.empty()) list_.text(10, kTop + 30, tr("Your bags are empty.", "Ваши сумки пусты."), kGrey, true, Font::Normal);
    for (int k = 0; k < per; ++k) {
        int idx = page_ * per + k;
        if (idx >= (int)items.size()) break;
        const w3n::InvItem& it = items[idx];
        const int x = 6 + (k % cols) * cell, y = kTop + 24 + (k / cols) * cell;
        const w3n::ItemInfo* info = g.itemInfo(it.entry);
        itemGlow(it, x + 1, y + 1, cell - 4);
        iconBox(x + 1, y + 1, cell - 4, itemIcon(g, it.entry), g.itemName(it.entry), qualityColor(info ? info->quality : 1));
        if (const uint32_t cd = g.itemCooldownLeftMs(it.entry, in.nowMs)) {   // UI stage 12: potions, stones, trinkets
            const uint32_t total = std::max(cd, g.itemCooldownTotalMs(it.entry));
            const int h = (int)((cell - 4) * (float)cd / (float)total + 0.5f);
            list_.rect(x + 1, y + 1 + (cell - 4 - h), cell - 4, h, hudRgba(0, 0, 0, 160));
            list_.textCentered(x + cell / 2 - 1, y + cell / 2 - 7, secs(cd), cd <= 5000 ? kRed : kYellow, true);
        }
        if (it.count > 1) list_.textRight(x + cell - 4, y + cell - 14, std::to_string(it.count), kWhite, true);
        if (it.maxDurability && it.durability * 4 < it.maxDurability) list_.text(x + 3, y + 2, "!", kRed, true, Font::Normal);
        if (idx == selected_) { list_.outline(x - 1, y - 1, cell, cell, kGold); list_.outline(x - 2, y - 2, cell + 2, cell + 2, kGold); }
        Button& b = region(x - 1, y - 1, cell, cell, Act::SelectItem, idx);
        b.infoKind = 4;
        b.infoId = it.entry;
        b.guid = it.guid;
        if (info && info->usable()) { b.dragKind = 2; b.dragId = it.entry; }
    }
    // what the selection can do
    const int by = kTabY - 24;
    const w3n::ItemInfo* info = sel ? g.itemInfoIfKnown(sel->entry) : nullptr;
    int x = 2;
    const std::vector<w3n::GameSession::BagSpace> spaces = g.bagSpaces();
    const bool canMove = sel && spaces.size() > 1 && !sel->equipped() && !sel->isBagSlot();   // (only with a bag besides the backpack)
    if (moveOpen_ && canMove) {   // which bag? the backpack and the bags with their free slots
        list_.text(x, by + 6, tr("Move to:", "В:"), kGrey, false, Font::Small);
        x += 44;
        const int w = std::max(34, std::min(52, (kTouchW - 6 - x - 44) / (int)spaces.size()));
        for (const w3n::GameSession::BagSpace& s : spaces) {
            char b[24];
            snprintf(b, sizeof b, "%s %u", s.bag == w3n::kBagSelf ? tr("Pack", "Рюкз") : (std::string("B") + std::to_string(s.bag - w3n::kSlotBagFirst + 1)).c_str(), (unsigned)s.freeSlots);
            btn(x, by, w - 2, 22, b, Act::MoveTo, (int)s.bag, s.bag == sel->bag || s.freeSlots == 0 ? Style::Disabled : Style::Normal, Font::Small).guid =
                sel->guid;   // queued identity: the item it moves (the bag is the arg)
            x += w;
        }
        btn(kTouchW - 42, by, 40, 22, tr("Back", "Назад"), Act::MoveItem, 0, Style::Normal, Font::Small);
        return;
    }
    if (splitOpen_ && sel && sel->count > 1) {   // how many to split off
        splitCount_ = std::max(1, std::min(splitCount_, (int)sel->count - 1));
        list_.text(x, by + 6, tr("Split:", "Разд.:"), kGrey, false, Font::Small);
        x += 40;
        btn(x, by, 26, 22, "-10", Act::SplitStep, -10, Style::Normal, Font::Small); x += 28;
        btn(x, by, 22, 22, "-", Act::SplitStep, -1, Style::Normal, Font::Small); x += 24;
        char nb[16];
        snprintf(nb, sizeof nb, "%d", splitCount_);
        list_.textCentered(x + 16, by + 6, nb, kWhite, true);
        x += 34;
        btn(x, by, 22, 22, "+", Act::SplitStep, 1, Style::Normal, Font::Small); x += 24;
        btn(x, by, 26, 22, "+10", Act::SplitStep, 10, Style::Normal, Font::Small); x += 28;
        btn(x, by, 36, 22, "OK", Act::SplitDo, 0, Style::Primary, Font::Small).guid = sel->guid; x += 38;   // the stack it splits
        btn(x, by, 40, 22, tr("Back", "Назад"), Act::SplitItem, 0, Style::Normal, Font::Small);
        return;
    }
    if (sel && info && info->usable()) {
        btn(x, by, 44, 22, tr("Use", "Исп."), Act::Use, 0, Style::Primary, Font::Small).guid = sel->guid; x += 46;   // queued identity: the item it acts on
        btn(x, by, 44, 22, tr("Bind", "Кнопка"), Act::BindItem, 0, Style::Normal, Font::Small).guid = sel->guid; x += 46;   // queued identity: the item it binds
    } else if (sel && info && info->openable() && !info->lockId) {
        btn(x, by, 44, 22, tr("Open", "Откр."), Act::OpenItem, 0, Style::Primary, Font::Small); x += 46;
    }
    if (sel && info && info->readable() && !info->usable()) {   // WoWVita: books and letters
        btn(x, by, 44, 22, tr("Read", "Читать"), Act::ReadItem, 0, Style::Primary, Font::Small); x += 46;
    }
    if (sel && info && info->equippable()) { btn(x, by, 46, 22, tr("Equip", "Надеть"), Act::Equip, 0, Style::Normal, Font::Small).guid = sel->guid; x += 48; }
    if (canMove) { btn(x, by, 40, 22, tr("Move", "Пер."), Act::MoveItem, 0, Style::Normal, Font::Small); x += 42; }
    if (sel && sel->count > 1 && !sel->equipped() && !sel->isBagSlot()) { btn(x, by, 40, 22, tr("Split", "Разд."), Act::SplitItem, 0, Style::Normal, Font::Small); x += 42; }
    if (sel) btn(x, by, 36, 22, tr("Del", "Удал."), Act::Destroy, 0, Style::Danger, Font::Small).guid = sel->guid;
    if (pages > 1) pager(by, page_, pages);
    else {
        char b[32];
        snprintf(b, sizeof b, "%s %u", tr("free", "свободно"), (unsigned)g.freeBagSlots());
        list_.textRight(kTouchW - 6, by + 6, b, kGrey);
    }
}

// ------------------------------------------------------------------ Equipment: the paper doll
void GameUi::drawPaperDoll(w3n::GameSession& g, const Input& in) {
    (void)in;
    btn(2, kTop + 2, 72, 18, tr("Bags", "Сумки"), Act::SubView, 0, Style::Toggle, Font::Small);
    btn(78, kTop + 2, 84, 18, tr("Equipment", "Экипировка"), Act::SubView, 1, Style::ToggleOn, Font::Small);
    std::vector<w3n::InvItem> items = listed(g);   // equipped + the bag slots
    if (selected_ >= (int)items.size()) selected_ = std::max(0, (int)items.size() - 1);
    auto cellAt = [&](int slot, int x, int y, int size) {
        int idx = -1;
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].slot == slot) idx = (int)i;
        if (idx >= 0) {
            const w3n::InvItem& it = items[idx];
            const w3n::ItemInfo* info = g.itemInfo(it.entry);
            itemGlow(it, x, y, size);
            iconBox(x, y, size, itemIcon(g, it.entry), g.itemName(it.entry), qualityColor(info ? info->quality : 1));
            if (it.maxDurability && it.durability * 4 < it.maxDurability) list_.text(x + 2, y + 1, "!", kRed, true, Font::Normal);
            if (idx == selected_ && selTapped_) { list_.outline(x - 2, y - 2, size + 4, size + 4, kGold); }
            Button& b = region(x - 1, y - 1, size + 2, size + 2, Act::SelectItem, idx);
            b.infoKind = 4;
            b.infoId = it.entry;
            b.guid = it.guid;
        } else {
            // slot 17 is the relic slot for paladin / shaman / druid, not a ranged weapon slot
            const uint32_t cls = g.classId();
            const char* relic = slot == 17 && cls == 2 ? tr("Libram", "Манускрипт")
                              : slot == 17 && cls == 11 ? tr("Idol", "Идол")
                              : slot == 17 && cls == 7 ? tr("Totem", "Тотем") : nullptr;
            ui::Image bg = relic ? ui::Image() : assets().namedIcon(("slot_" + std::to_string(std::min(slot, 19))).c_str());
            if (bg.ok()) list_.image(x, y, size, size, bg, hudRgba(150, 150, 150));
            else {
                list_.rect(x, y, size, size, kRowAlt);
                list_.textCentered(x + size / 2, y + size / 2 - 5,
                                   HudList::fit(relic ? relic : slotShortName(slot), size - 2), hudRgba(110, 104, 92), false);
            }
            list_.outline(x - 1, y - 1, size + 2, size + 2, kFrameDim);
        }
    };
    static const int left[8] = {0, 1, 2, 14, 4, 3, 18, 8}, right[8] = {9, 5, 6, 7, 10, 11, 12, 13};
    const bool roomy = windowEnlarged();
    const int cs = roomy ? 36 : 32, step = roomy ? 42 : 38, y0 = kTop + 26;
    for (int i = 0; i < 8; ++i) {
        cellAt(left[i], 4 + (i % 2) * step, y0 + (i / 2) * step, cs);
        cellAt(right[i], kTouchW - 4 - cs - (1 - i % 2) * step, y0 + (i / 2) * step, cs);
    }
    // the middle: who we are, the bags, the weapons
    const int cx0 = 4 + 2 * step + 4, cx1 = kTouchW - 4 - 2 * step - 4, cw = cx1 - cx0;
    const w3n::WorldObject* me = g.selfObject();
    list_.textCentered(cx0 + cw / 2, y0, in.selfName, kGold, true, Font::Normal);
    if (me) {
        char b[64];
        snprintf(b, sizeof b, "%s %u %s", tr("Level", "Уровень"), (unsigned)me->level(), className(g.classId()));
        list_.textCentered(cx0 + cw / 2, y0 + 16, b, classColor(g.classId()));
        uint32_t dur = 0, durMax = 0;
        for (const w3n::InvItem& it : items) { dur += it.durability; durMax += it.maxDurability; }
        if (durMax) {
            snprintf(b, sizeof b, "%s %u%%", tr("Durability", "Прочность"), (unsigned)(dur * 100ull / durMax));
            list_.textCentered(cx0 + cw / 2, y0 + 28, b, dur * 4 < durMax ? kRed : kGrey);
        }
    }
    for (int k = 0; k < 4; ++k) cellAt(19 + k, cx0 + 2 + k * 34, y0 + 44, 28);
    // Weapon row: main hand, off hand, ranged/relic, and ammunition only for the classes that fire it
    // (warrior, hunter, rogue; a wand or a relic takes no ammo slot).
    const uint32_t cls = g.classId();
    const bool hasAmmo = cls == 1 || cls == 3 || cls == 4;
    const int weaponSize = 30, weaponStep = 36;
    const int weaponCells = hasAmmo ? 4 : 3;
    const int weaponX = cx0 + (cw - ((weaponCells - 1) * weaponStep + weaponSize)) / 2;
    const int weaponY = y0 + 3 * step;
    for (int k = 0; k < 3; ++k) cellAt(15 + k, weaponX + k * weaponStep, weaponY, weaponSize);
    if (hasAmmo) {
        const int ammoX = weaponX + 3 * weaponStep;
        const uint32_t ammo = g.selectedAmmo();
        if (ammo) {
            const w3n::ItemInfo* info = g.itemInfo(ammo);
            iconBox(ammoX, weaponY, weaponSize, itemIcon(g, ammo), g.itemName(ammo), qualityColor(info ? info->quality : 1));
            const uint32_t count = g.itemCount(ammo);
            list_.textRight(ammoX + weaponSize - 2, weaponY + weaponSize - 10, std::to_string(count), count ? kWhite : kRed, true, Font::Small);
        } else {
            list_.rect(ammoX, weaponY, weaponSize, weaponSize, kRowAlt);
            list_.outline(ammoX - 1, weaponY - 1, weaponSize + 2, weaponSize + 2, kFrameDim);
            list_.textCentered(ammoX + weaponSize / 2, weaponY + weaponSize / 2 - 5, tr("Ammo", "Боепр."), kGrey, true, Font::Small);
        }
        // Tap ammunition to browse carried stacks; hold to inspect.
        Button& ammoHit = region(ammoX - 1, weaponY - 1, weaponSize + 2, weaponSize + 2, Act::AmmoPick, 0);
        ammoHit.infoKind = ammo ? 1 : 0; ammoHit.infoId = ammo;
        // Clear selection without moving or destroying any stack.
        if (ammo) btn(164, kTop + 2, 72, 18, tr("Clear ammo", "Снять боепр."), Act::AmmoClear, 0, Style::Normal, Font::Small);
    }
    // the selected item
    const int by = y0 + 77;
    const w3n::InvItem* sel = selected_ < (int)items.size() ? &items[selected_] : nullptr;
    if (sel) {
        const w3n::ItemInfo* info = g.itemInfoIfKnown(sel->entry);
        list_.textFit(cx0, by - 2, g.itemName(*sel), cw, qualityColor(info ? info->quality : 1));
        btn(cx0, by + 12, cw / 2 - 2, 20, tr("Remove", "Снять"), Act::Unequip, 0, Style::Normal, Font::Small);
        btn(cx0 + cw / 2 + 2, by + 12, cw / 2 - 2, 20, tr("Info", "Инфо"), Act::ItemInfo, 0, Style::Normal, Font::Small);
    }
}

// ------------------------------------------------------------------ Spells: the book (tap = bind, drag = bind, hold = info)
void GameUi::spellTabs(int active) {
    btn(2, kTop + 2, 72, 18, tr("Book", "Книга"), Act::SubView, 0, active == 0 ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(76, kTop + 2, 72, 18, tr("Talents", "Таланты"), Act::SubView, 1, active == 1 ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(150, kTop + 2, 72, 18, tr("Skills", "Навыки"), Act::SubView, 2, active == 2 ? Style::ToggleOn : Style::Toggle, Font::Small);
    btn(224, kTop + 2, 78, 18, tr("Crafting", "Ремёсла"), Act::SubView, 3, active == 3 ? Style::ToggleOn : Style::Toggle, Font::Small);
}

void GameUi::drawSpells(w3n::GameSession& g, const Input& in) {
    spellTabs(0);   // (7.03: the bar page is written on the bottom row - up here the Crafting tab covered it)
    const bool allRanks = !in.cfg || in.cfg->spellAllRanks;   // #175: default on, like the original game
    std::vector<uint32_t> sp = bookSpells(g, allRanks);
    const bool roomy = windowEnlarged();
    // enlarged rows are taller: 8 a page, or the fifth row slides under the bottom buttons (#175)
    const int per = roomy ? 8 : 10, rowH = roomy ? 29 : 25, top = kTop + 22;
    const int pages = std::max(1, ((int)sp.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    const Font f = listFont();
    for (int k = 0; k < per; ++k) {
        int idx = page_ * per + k;
        if (idx >= (int)sp.size()) break;
        uint32_t s = sp[idx];
        const int x = 2 + (k % 2) * 158, y = top + (k / 2) * rowH;
        const bool armed = bindArmed_ && bindWhat_.type == ActionSlot::Spell && bindWhat_.id == s;
        list_.rect(x, y, 156, rowH - 2, armed ? kRowSel : (k / 2) % 2 ? kRowAlt : kRow);
        uint32_t cd = g.cooldownLeftMs(s, in.nowMs);
        iconBox(x + 2, y + 1, 21, spellIcon(s), g.spellNames.name(s), kFrameDim, cd > 1500);
        list_.textFit(x + 27, y + (f == Font::Small ? 1 : 2), g.spellNames.name(s), 126, kText, false, f);
        std::string rk = g.spellNames.rank(s);
        const bool pass = g.spellNames.passive(s);
        if (pass && rk.empty()) rk = tr("Passive", "Пассивное");
        else if (pass) rk += std::string(" · ") + tr("Passive", "Пассивное");
        // #192: rank/passive subtext always draws; enlarged/big-text rows use the Normal name
        // font, which used to suppress this line entirely. Subtext stays Small under the name.
        list_.text(x + 27, y + (f == Font::Small ? 11 : 15), cd > 1500 ? secs(cd) : rk, cd > 1500 ? kYellow : kGrey, false);
        Button& b = region(x, y, 156, rowH - 2, Act::BindSpell, (int)s);
        b.infoKind = 2;
        b.infoId = s;
        if (!pass) { b.dragKind = 1; b.dragId = s; }   // 6.95: no dragging a passive onto a bar
    }
    const int by = kTabY - 24;
    btn(2, by, 84, 22, tr("Clear button", "Очистить"), Act::ClearSlot, 0, Style::Normal, Font::Small);
    // #175: every rank of a spell, or only the highest known one. Bottom row, clear of the spell
    // rows above (they end at by - 7) and of the pager at the right (x 228..316 when pages > 1).
    btn(90, by, 108, 22, allRanks ? tr("All ranks: on", "Все ранги: вкл") : tr("All ranks: off", "Все ранги: выкл"),
        Act::Setting, 281, allRanks ? Style::ToggleOn : Style::Toggle, Font::Small);
    if (barsView_) {
        char b[48];
        snprintf(b, sizeof b, "%s %d/%d", tr("bar", "панель"), barsView_->page + 1, ActionLayout::kPages);
        list_.textCentered(pages > 1 ? 213 : 257, by + 6, b, kGrey);
    }
    pager(by, page_, pages);
}

// ------------------------------------------------------------------ Talents: the class's trees (talents.txt)
void GameUi::drawTalents(w3n::GameSession& g, const Input& in) {
    (void)in;
    spellTabs(1);
    char b[64];
    snprintf(b, sizeof b, "%s %u", tr("points:", "очки:"), (unsigned)g.talentPoints());
    list_.textRight(kTouchW - 6, kTop + 25, b, g.talentPoints() ? kGreen : kGrey);   // (7.03: beside the trees, not under the tabs)
    std::vector<const w3n::TalentTree*> trees = g.talents.treesFor(g.classId());
    if (trees.empty()) {
        window(10, kTop + 30, kTouchW - 20, 70);
        list_.textCentered(kTouchW / 2, kTop + 44, g.talents.loaded() ? tr("No talents for this class.", "Нет талантов для этого класса.")
                                                                       : tr("No talents.txt on the SD card", "Нет talents.txt на SD-карте"),
                           kText, true, Font::Normal);
        list_.textCentered(kTouchW / 2, kTop + 64, tr("(w3dconv --ui or --texts-only writes it)", "(его пишет w3dconv --ui или --texts-only)"), kGrey);
        return;
    }
    talentTree_ = std::min<int>(talentTree_, (int)trees.size() - 1);
    for (size_t i = 0; i < trees.size() && i < 3; ++i) {
        uint32_t spent = 0;
        for (const w3n::Talent* t : g.talents.talentsOf(trees[i]->id)) spent += (uint32_t)g.talentRank(*t);
        std::string label = trees[i]->name + " " + std::to_string(spent);
        btn(2 + (int)i * 64, kTop + 22, 62, 18, label, Act::TalentTree, (int)i, talentTree_ == (int)i ? Style::ToggleOn : Style::Toggle, Font::Small);
    }
    std::vector<const w3n::Talent*> ts = g.talents.talentsOf(trees[talentTree_]->id);
    uint32_t spent = 0;
    for (const w3n::Talent* t : ts) spent += (uint32_t)g.talentRank(*t);
    // tiers 0-3 or 4-6 (page_), 4 columns of 30 px
    const bool roomy = windowEnlarged();
    const int tiersPer = 4, cell = roomy ? 32 : 28, step = roomy ? 36 : 31, gx = 4, gy = kTop + 44;
    int maxRow = 0;
    for (const w3n::Talent* t : ts) maxRow = std::max<int>(maxRow, (int)t->row);
    const int pages = maxRow / tiersPer + 1;
    page_ = std::min(page_, pages - 1);
    const w3n::Talent* sel = nullptr;
    for (const w3n::Talent* t : ts) {
        if ((int)t->row / tiersPer != page_ || t->col > 3) continue;
        const int x = gx + (int)t->col * step, y = gy + ((int)t->row % tiersPer) * step;
        const int rank = g.talentRank(*t), maxr = t->maxRank();
        bool open = spent >= t->row * 5;
        if (t->reqTalent)
            if (const w3n::Talent* req = g.talents.find(t->reqTalent)) open = open && g.talentRank(*req) >= (int)t->reqRank + 1;
        iconBox(x, y, cell, spellIcon(t->rankSpell[0]), g.spellNames.name(t->rankSpell[0]),
                rank >= maxr ? kGold : rank ? kGreen : open ? kFrame : kFrameDim, !open && !rank);
        snprintf(b, sizeof b, "%d/%d", rank, maxr);
        list_.textRight(x + cell + 1, y + cell - 9, b, rank >= maxr ? kGold : rank ? kGreen : kGrey, true);
        if ((int)t->id == talentSel_) { list_.outline(x - 2, y - 2, cell + 4, cell + 4, kGold); sel = t; }
        Button& r = region(x - 1, y - 1, cell + 2, cell + 2, Act::TalentPick, (int)t->id);
        r.infoKind = 2;
        r.infoId = t->rankSpell[std::max(0, rank - 1)];
    }
    if (pages > 1) {
        btn(gx, kTabY - 24, 60, 22, tr("Tiers ▲", "Ряды ▲"), Act::PagePrev, 0, page_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
        btn(gx + 64, kTabY - 24, 60, 22, tr("Tiers ▼", "Ряды ▼"), Act::PageNext, 0, page_ + 1 < pages ? Style::Normal : Style::Disabled, Font::Small);
    }
    // the selected talent
    const int ix = 136, iw = kTouchW - ix - 4;
    window(ix, gy - 2, iw, kTabY - gy - 2);
    if (!sel) {
        list_.text(ix + 6, gy + 6, tr("Tap a talent.", "Выберите талант."), kGrey, true, Font::Normal);
        return;
    }
    const int rank = g.talentRank(*sel), maxr = sel->maxRank();
    uint32_t shown = sel->rankSpell[std::max(0, rank - 1)];
    list_.textFit(ix + 6, gy + 4, g.spellNames.name(shown), iw - 12, kGold, true, Font::Normal);
    snprintf(b, sizeof b, "%s %d/%d", tr("Rank", "Ранг"), rank, maxr);
    list_.text(ix + 6, gy + 22, b, rank ? kGreen : kText);
    int ty = gy + 36;
    if (sel->row * 5 > spent) {
        snprintf(b, sizeof b, "%s", trFormat("Needs %u points in %s", "Нужно %u очков в «%s»", {(unsigned)(sel->row * 5), trees[talentTree_]->name.c_str()}).c_str());
        for (const std::string& l : HudList::wrap(b, iw - 12)) { list_.text(ix + 6, ty, l, kRed); ty += 11; }
    }
    if (sel->reqTalent)
        if (const w3n::Talent* req = g.talents.find(sel->reqTalent))
            if (g.talentRank(*req) < (int)sel->reqRank + 1) {
                std::string l = std::string(tr("Needs: ", "Нужно: ")) + g.spellNames.name(req->rankSpell[0]);
                for (const std::string& w : HudList::wrap(l, iw - 12)) { list_.text(ix + 6, ty, w, kRed); ty += 11; }
            }
    {   // 6.20: what the current rank does (rank 1 when none is learned yet), then the next rank's text
        const std::string d = g.spellDesc.text(shown);
        for (const std::string& l : HudList::wrap(d, iw - 12, Font::Small)) {
            if (ty + 10 > kTabY - 50) break;
            list_.text(ix + 6, ty, l, kText, false, Font::Small);
            ty += HudList::lineHeight(Font::Small);
        }
        ty += 2;
    }
    if (rank < maxr && sel->rankSpell[rank]) {
        list_.textFit(ix + 6, ty + 2, std::string(tr("Next: ", "Далее: ")) + spellLabel(g, sel->rankSpell[rank]), iw - 12, kGrey);
        ty += 12;
        const std::string d = rank > 0 ? g.spellDesc.text(sel->rankSpell[rank]) : std::string();
        for (const std::string& l : HudList::wrap(d, iw - 12, Font::Small)) {
            if (ty + 10 > kTabY - 34) break;
            list_.text(ix + 6, ty, l, kGrey, false, Font::Small);
            ty += HudList::lineHeight(Font::Small);
        }
    }
    const bool can = rank < maxr && g.talentPoints() > 0;
    btn(ix + 6, kTabY - 30, iw - 12, 24, tr("Learn", "Изучить"), Act::TalentLearn, 0, can ? Style::Primary : Style::Disabled).guid =
        stampId(sel->id, (uint64_t)rank, rank < maxr ? sel->rankSpell[rank] : 0);   // this talent's next rank, not the selection
}

// ------------------------------------------------------------------ Skills (6.19): weapon skills, professions, languages ... like the original's page
// Groups in the original's order; a header folds its group away. A bar per skill: value / maximum (+ bonus), the rank title of a
// profession ("Journeyman"); a tap selects a skill and shows its description; a primary profession can be unlearned.
void GameUi::drawSkills(w3n::GameSession& g, const Input& in) {
    (void)in;
    spellTabs(2);
    struct Group { int cat; const char* en; const char* ru; };
    static const Group kGroups[] = {
        {7, "Class Skills", "Классовые навыки"}, {11, "Professions", "Профессии"}, {9, "Secondary Skills", "Вторичные навыки"},
        {6, "Weapon Skills", "Оружейные навыки"}, {8, "Armor Proficiencies", "Владение доспехами"}, {10, "Languages", "Языки"},
    };
    const std::vector<w3n::GameSession::SkillState> mine = g.playerSkills();
    if (!g.skills.loaded()) {
        window(10, kTop + 30, kTouchW - 20, 70);
        list_.textCentered(kTouchW / 2, kTop + 44, tr("No skills.txt on the SD card", "Нет skills.txt на SD-карте"), kText, true, Font::Normal);
        list_.textCentered(kTouchW / 2, kTop + 64, tr("(w3dconv --ui or --texts-only writes it)", "(его пишет w3dconv --ui или --texts-only)"), kGrey);
        return;
    }
    struct Row { bool header; int cat; int count; const w3n::GameSession::SkillState* s; const w3n::SkillLine* line; };
    std::vector<Row> rows;
    for (const Group& gr : kGroups) {
        std::vector<Row> items;
        for (const w3n::GameSession::SkillState& s : mine) {
            const w3n::SkillLine* l = g.skills.find(s.id);
            if (l && l->category == gr.cat) items.push_back({false, gr.cat, 0, &s, l});
        }
        if (items.empty()) continue;
        rows.push_back({true, gr.cat, (int)items.size(), nullptr, nullptr});
        if (!(skillFolded_ & (1u << gr.cat))) rows.insert(rows.end(), items.begin(), items.end());
    }
    if (rows.empty()) {
        list_.text(8, kTop + 30, tr("No skills yet.", "Навыков пока нет."), kGrey);
        return;
    }
    const bool roomy = windowEnlarged();
    const int per = 6, rowH = roomy ? 18 : 14, top = kTop + 22;
    const int pages = std::max(1, ((int)rows.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    const w3n::GameSession::SkillState* sel = nullptr;
    const w3n::SkillLine* selLine = nullptr;
    char b[64];
    for (int k = 0; k < per; ++k) {
        const int idx = page_ * per + k;
        if (idx >= (int)rows.size()) break;
        const Row& r = rows[idx];
        const int y = top + k * rowH;
        if (r.header) {
            const Group* gr = nullptr;
            for (const Group& c : kGroups) if (c.cat == r.cat) gr = &c;
            const bool folded = (skillFolded_ & (1u << r.cat)) != 0;
            list_.rect(2, y, kTouchW - 4, rowH - 1, kRowSel);
            snprintf(b, sizeof b, "%s %s (%d)", folded ? "+" : "-", tr(gr->en, gr->ru), r.count);
            list_.text(6, y + 2, b, kGold, true, Font::Small);
            region(2, y, kTouchW - 4, rowH - 1, Act::SkillHeader, r.cat);
            continue;
        }
        const bool isSel = skillSel_ == r.s->id;
        if (isSel) { sel = r.s; selLine = r.line; }
        list_.rect(2, y, kTouchW - 4, rowH - 1, isSel ? kRowSel : (k % 2 ? kRowAlt : kRow));
        list_.textFit(8, y + 2, r.line->name, 112, kText, false, Font::Small);
        const int bx = 124, bw = kTouchW - 4 - bx - 2;
        if (r.s->max > 1) {
            const int bonus = r.s->tempBonus + r.s->permBonus;
            const bool maxed = r.s->value >= r.s->max;
            const float fill = std::min(1.0f, (float)r.s->value / (float)std::max<int>(1, r.s->max));
            list_.bar(bx, y + 1, bw, rowH - 3, fill, maxed ? hudRgba(40, 120, 50) : hudRgba(36, 84, 150));
            const int tier = w3n::skillRankTier(r.s->max);
            static const char* kTierEn[] = {"", "Apprentice", "Journeyman", "Expert", "Artisan", "Master"};
            static const char* kTierRu[] = {"", "Ученик", "Подмастерье", "Умелец", "Искусник", "Мастер"};
            const bool titled = (r.cat == 11 || r.cat == 9) && tier;
            std::string num = std::to_string(r.s->value);
            if (bonus) num += (bonus > 0 ? " (+" : " (") + std::to_string(bonus) + ")";
            num += " / " + std::to_string(r.s->max);
            if (titled) list_.text(bx + 4, y + 2, tr(kTierEn[tier], kTierRu[tier]), kText, true, Font::Small);
            list_.textRight(bx + bw - 4, y + 2, num, bonus > 0 ? kGreen : kText, true, Font::Small);
        }
        region(2, y, kTouchW - 4, rowH - 1, Act::SkillPick, (int)r.s->id);
    }
    // the selected skill: its description
    const int dy = top + per * rowH + 2, by = kTabY - 24;
    window(2, dy, kTouchW - 4, by - dy - 2);
    if (sel && selLine) {
        std::string head = selLine->name;
        if (sel->max > 1) head += "  " + std::to_string(sel->value) + " / " + std::to_string(sel->max);
        list_.textFit(7, dy + 3, head, kTouchW - 16, kGold, true, Font::Small);
        int ty = dy + 15;
        const std::string d = selLine->description.empty() ? std::string(tr("No description.", "Нет описания.")) : selLine->description;
        for (const std::string& l : HudList::wrap(d, kTouchW - 16, Font::Small)) {
            if (ty + 10 > by - 2) break;
            list_.text(7, ty, l, kText, false, Font::Small);
            ty += 11;
        }
    } else {
        list_.text(7, dy + 5, tr("Tap a skill for its description. Tap a title to fold the group.", "Нажмите навык — описание. Заголовок сворачивает группу."),
                   kGrey, false, Font::Small);
    }
    if (selLine && selLine->category == 11) btn(2, by, 110, 22, tr("Unlearn", "Забыть навык"), Act::SkillAbandon, 0, Style::Danger, Font::Small);
    pager(by, page_, pages);
}

// ------------------------------------------------------------------ Crafting (6.38): the profession window
// The professions we have recipes for (recipes.txt) as chips, the known recipes of the chosen one coloured by difficulty, and
// for the chosen recipe: what it makes, the tools and the reagents with what the bags hold. Create casts the recipe once, Create
// All as often as the reagents allow (one cast after another); an enchant asks which item to put it on.
namespace {
uint32_t craftColour(int difficulty) {
    static const uint32_t c[4] = {hudRgba(255, 128, 64), hudRgba(255, 210, 0), hudRgba(64, 192, 64), hudRgba(150, 150, 150)};
    return c[difficulty & 3];
}
}  // namespace

// short names of the equipment slots for the enchant picker (under a 42 px icon)
const char* equipSlotShort(uint8_t slot) {
    static const char* en[19] = {"Head", "Neck", "Shoul", "Shirt", "Chest", "Waist", "Legs", "Feet", "Wrist", "Hands",
                                 "Ring", "Ring", "Trink", "Trink", "Back", "Main", "Off", "Range", "Tabard"};
    static const char* ru[19] = {"Голова", "Шея", "Плечи", "Рубаха", "Грудь", "Пояс", "Ноги", "Ступни", "Запяст", "Кисти",
                                 "Кольцо", "Кольцо", "Аксес", "Аксес", "Спина", "Пр.рук", "Лев.рук", "Дальн", "Герб"};
    return slot < 19 ? tr(en[slot], ru[slot]) : "";
}

// 6.90: what an enchant can go on: the worn items first (the original lets you click them on the character), then the bags;
// only those its spell fits (a weapon enchant: weapons; "Enchant Boots": feet ...). Bags (18) and ammunition are never offered.
std::vector<w3n::InvItem> enchantTargets(w3n::GameSession& g, const w3n::Recipe* r) {
    std::vector<w3n::InvItem> worn, bags;
    for (const w3n::InvItem& it : g.inventory()) {
        if (it.isBagSlot()) continue;
        const w3n::ItemInfo* info = g.itemInfo(it.entry);
        if (!info || !info->equippable() || info->inventoryType == 18 || info->inventoryType == 24) continue;
        if (r && !r->fits(info->cls, info->subclass, info->inventoryType)) continue;
        (it.equipped() ? worn : bags).push_back(it);
    }
    std::stable_sort(worn.begin(), worn.end(), [](const w3n::InvItem& a, const w3n::InvItem& b) { return a.slot < b.slot; });
    worn.insert(worn.end(), bags.begin(), bags.end());
    return worn;
}

bool craftHasMaterials(w3n::GameSession& g, const w3n::Recipe& r) {
    for (const w3n::Recipe::Part& p : r.reagents)
        if (g.itemCount(p.entry) < p.count) return false;
    for (const w3n::Recipe::Part& t : r.tools)   // tools are carried, or worn (a fishing pole in hand, a skinning knife ...)
        if (!g.itemCount(t.entry)) {
            bool worn = false;
            for (const w3n::InvItem& it : g.inventory()) worn = worn || (it.equipped() && it.entry == t.entry);
            if (!worn) return false;
        }
    return true;
}

bool GameUi::craftCast(w3n::GameSession& g, const Input& in, uint32_t spell, uint64_t itemGuid) {
    craftCastMs_ = in.nowMs ? in.nowMs : 1;
    craftLastMs_ = craftCastMs_;
    return itemGuid ? g.castSpellOnItem(spell, itemGuid, in.nowMs) : g.castSpell(spell, in.nowMs);
}

void GameUi::craftTick(w3n::GameSession& g, const Input& in) {
    if (craftLeft_ <= 0) return;
    const w3n::Recipe* r = g.recipes.find(craftSel_);
    bool stop = !r || r->kind != 0 || g.life() != w3n::Life::Alive;
    if (!stop && g.lastCastFailMs && g.lastCastFailMs >= craftCastMs_) stop = true;   // the last piece failed (moved, no reagents ...)
    if (!stop && g.cast.active) return;                                               // still casting
    if (!stop && in.nowMs - craftLastMs_ < 250) return;
    if (!stop)
        for (const w3n::Recipe::Part& p : r->reagents)
            if (g.itemCount(p.entry) < p.count) stop = true;
    if (!stop && !craftCast(g, in, r->spell, 0)) stop = true;
    if (stop) { craftLeft_ = 0; dirty_ = true; return; }
    --craftLeft_;
    dirty_ = true;
}

void GameUi::drawCraft(w3n::GameSession& g, const Input& in) {
    spellTabs(3);
    if (!g.recipes.loaded()) {
        window(10, kTop + 30, kTouchW - 20, 70);
        list_.textCentered(kTouchW / 2, kTop + 44, tr("No recipes.txt on the SD card", "Нет recipes.txt на SD-карте"), kText, true, Font::Normal);
        list_.textCentered(kTouchW / 2, kTop + 64, tr("(w3dconv --ui or --texts-only writes it)", "(его пишет w3dconv --ui или --texts-only)"), kGrey);
        return;
    }
    std::vector<w3n::GameSession::SkillState> lines;
    for (const w3n::GameSession::SkillState& s : g.playerSkills())
        if (g.recipes.anyFor(s.id) && !g.knownRecipes(s.id).empty()) lines.push_back(s);
    if (lines.empty()) {
        list_.text(8, kTop + 30, tr("You know no crafting recipes.", "Вы не знаете ни одного рецепта."), kGrey, true, Font::Normal);
        list_.text(8, kTop + 46, tr("Learn a profession from a trainer.", "Выучите профессию у учителя."), kGrey, false, Font::Small);
        return;
    }
    bool have = false;
    for (const auto& s : lines) have = have || s.id == craftSkill_;
    if (!have) { craftSkill_ = lines[0].id; craftSel_ = 0; page_ = 0; }
    const w3n::GameSession::SkillState* sk = nullptr;
    // more than five professions: the chips scroll, one step with the arrows at the ends
    const int nLines = (int)lines.size(), shown = std::min(nLines, 5);
    const bool arrows = nLines > shown;
    craftChipOff_ = std::max(0, std::min(craftChipOff_, nLines - shown));
    const int x0 = arrows ? 20 : 2, areaW = arrows ? kTouchW - 40 : kTouchW - 4;
    const int chipW = areaW / shown;
    if (arrows) {
        btn(2, kTop + 22, 16, 18, "<", Act::CraftChips, craftChipOff_ - 1, craftChipOff_ > 0 ? Style::Toggle : Style::Disabled, Font::Small);
        btn(kTouchW - 18, kTop + 22, 16, 18, ">", Act::CraftChips, craftChipOff_ + 1,
            craftChipOff_ < nLines - shown ? Style::Toggle : Style::Disabled, Font::Small);
    }
    for (int i = 0; i < nLines; ++i) {
        const bool on = lines[(size_t)i].id == craftSkill_;
        if (on) sk = &lines[(size_t)i];
        if (i < craftChipOff_ || i >= craftChipOff_ + shown) continue;
        const w3n::SkillLine* l = g.skills.find(lines[(size_t)i].id);
        btn(x0 + (i - craftChipOff_) * chipW, kTop + 22, chipW - 2, 18, l ? l->name : std::to_string(lines[(size_t)i].id), Act::CraftSkill,
            (int)lines[(size_t)i].id, on ? Style::ToggleOn : Style::Toggle, Font::Small);
    }
    if (!sk) return;
    const uint32_t skillValue = sk->value + (uint32_t)std::max<int>(0, sk->tempBonus + sk->permBonus);
    std::vector<const w3n::Recipe*> rs = g.knownRecipes(craftSkill_);
    if (craftHaveMats_)   // 6.90
        rs.erase(std::remove_if(rs.begin(), rs.end(), [&](const w3n::Recipe* r) { return !craftHasMaterials(g, *r); }), rs.end());
    std::stable_sort(rs.begin(), rs.end(), [&](const w3n::Recipe* a, const w3n::Recipe* b) {
        const int da = a->difficulty(skillValue), db = b->difficulty(skillValue);
        if (da != db) return da < db;
        return g.spellNames.name(a->spell) < g.spellNames.name(b->spell);
    });
    const int by = kTabY - 24;
    // the item picker of an enchant
    if (craftPick_) {
        const w3n::Recipe* r = g.recipes.find(craftSel_);
        list_.textFit(6, kTop + 44, (r ? g.spellNames.name(r->spell) : std::string()) + " - " + tr("pick an item", "выберите вещь"), kTouchW - 12, kGold, true, Font::Small);
        std::vector<w3n::InvItem> items = enchantTargets(g, r);
        const int cols = 7, per = cols * 2, cell = 42;
        const int pages = std::max(1, ((int)items.size() + per - 1) / per);
        page_ = std::min(page_, pages - 1);
        if (items.empty()) list_.text(10, kTop + 70, tr("Nothing this enchant fits.", "Нет вещей, подходящих для этого чара."), kGrey, true, Font::Normal);
        for (int k = 0; k < per; ++k) {
            const int idx = page_ * per + k;
            if (idx >= (int)items.size()) break;
            const w3n::InvItem& it = items[idx];
            const int x = 6 + (k % cols) * cell, y = kTop + 58 + (k / cols) * cell;
            const w3n::ItemInfo* info = g.itemInfo(it.entry);
            itemGlow(it, x + 1, y + 1, cell - 4);
            iconBox(x + 1, y + 1, cell - 4, itemIcon(g, it.entry), g.itemName(it.entry), qualityColor(info ? info->quality : 1));
            if (it.equipped()) {   // worn: a gold corner and the slot's name under the icon
                list_.rect(x + 1, y + 1, 9, 9, kGold);
                list_.textCentered(x + cell / 2 - 1, y + cell - 12, equipSlotShort(it.slot), kGold, true, Font::Small);
            }
            Button& b = region(x - 1, y - 1, cell, cell, Act::CraftItem, idx);
            b.infoKind = 4;
            b.infoId = it.entry;
            b.guid = it.guid;
        }
        btn(2, by, 70, 22, tr("Back", "Назад"), Act::CraftPick, 0, Style::Normal, Font::Small);
        if (pages > 1) pager(by, page_, pages);
        return;
    }
    // left: the recipes, right: the chosen one
    const bool roomy = windowEnlarged();
    const int per = 5, rowH = roomy ? 25 : 21, top = kTop + 43, lw = 152;
    const int pages = std::max(1, ((int)rs.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    const w3n::Recipe* sel = nullptr;
    for (const w3n::Recipe* r : rs)
        if (r->spell == craftSel_) sel = r;
    if (!sel && !rs.empty()) { sel = rs[0]; craftSel_ = sel->spell; }
    for (int k = 0; k < per; ++k) {
        const int idx = page_ * per + k;
        if (idx >= (int)rs.size()) break;
        const w3n::Recipe* r = rs[idx];
        const int y = top + k * rowH;
        list_.rect(2, y, lw, rowH - 1, r == sel ? kRowSel : (k % 2 ? kRowAlt : kRow));
        const uint32_t icon = r->kind == 0 ? r->item : 0;
        if (icon) iconBox(4, y + 1, rowH - 3, itemIcon(g, icon), g.spellNames.name(r->spell), kFrameDim);
        else iconBox(4, y + 1, rowH - 3, spellIcon(r->spell), g.spellNames.name(r->spell), kFrameDim);
        bool can = true;
        for (const w3n::Recipe::Part& p : r->reagents) can = can && g.itemCount(p.entry) >= p.count;
        list_.textFit(4 + rowH, y + 5, g.spellNames.name(r->spell), lw - rowH - 8, can ? craftColour(r->difficulty(skillValue)) : hudAlpha(craftColour(r->difficulty(skillValue)), 150),
                      false, Font::Small);
        Button& b = region(2, y, lw, rowH - 1, Act::CraftPick, (int)r->spell);   // arg 0 (Back) closes the item picker
        b.infoKind = 2;
        b.infoId = r->spell;
    }
    // the chosen recipe
    const int rx = lw + 6, rw = kTouchW - rx - 2;
    window(rx, top - 1, rw, by - top - 2);
    char b[96];
    if (!sel) {
        list_.text(rx + 6, top + 6, tr("No recipes.", "Нет рецептов."), kGrey);
    } else {
        int y = top + 3;
        const int diff = sel->difficulty(skillValue);
        if (sel->kind == 0 && sel->item) {
            const w3n::ItemInfo* info = g.itemInfo(sel->item);
            iconBox(rx + 4, y, 22, itemIcon(g, sel->item), g.itemName(sel->item), qualityColor(info ? info->quality : 1));
            snprintf(b, sizeof b, sel->count > 1 ? "%s x%u" : "%s", g.itemName(sel->item).c_str(), (unsigned)sel->count);
            list_.textFit(rx + 30, y + 1, b, rw - 34, qualityColor(info ? info->quality : 1), true, Font::Small);
        } else {
            iconBox(rx + 4, y, 22, spellIcon(sel->spell), g.spellNames.name(sel->spell), kFrameDim);
            list_.textFit(rx + 30, y + 1, g.spellNames.name(sel->spell), rw - 34, kGold, true, Font::Small);
        }
        static const char* kDiffEn[] = {"Difficult", "Medium", "Easy", "Trivial"};
        static const char* kDiffRu[] = {"Сложно", "Средне", "Легко", "Тривиально"};
        list_.text(rx + 30, y + 12, tr(kDiffEn[diff], kDiffRu[diff]), craftColour(diff), false, Font::Small);
        y += 27;
        if (!sel->tools.empty()) {
            std::string t = tr("Tools: ", "Инструменты: ");
            for (size_t i = 0; i < sel->tools.size(); ++i) t += (i ? ", " : "") + g.itemName(sel->tools[i].entry);
            list_.textFit(rx + 6, y, t, rw - 10, kGrey, false, Font::Small);
            y += 11;
        }
        list_.text(rx + 6, y, tr("Reagents:", "Реагенты:"), kText, false, Font::Small);
        y += 11;
        for (const w3n::Recipe::Part& p : sel->reagents) {
            if (y + 10 > by - 4) break;
            const uint32_t have = g.itemCount(p.entry);
            snprintf(b, sizeof b, "%u/%u", (unsigned)std::min<uint32_t>(have, 999), (unsigned)p.count);
            list_.textRight(rx + rw - 5, y, b, have >= p.count ? kGreen : kRed, false, Font::Small);
            list_.textFit(rx + 6, y, g.itemName(p.entry), rw - 46, have >= p.count ? kText : kGrey, false, Font::Small);
            y += 11;
        }
    }
    // buttons: Create, Create All / Stop
    bool can = sel != nullptr && !g.cast.active;
    uint32_t most = 0;
    if (sel) {
        most = 9999;
        for (const w3n::Recipe::Part& p : sel->reagents) most = std::min<uint32_t>(most, g.itemCount(p.entry) / p.count);
        if (sel->reagents.empty()) most = 1;
    }
    if (craftLeft_ > 0) {
        snprintf(b, sizeof b, "%s (%d)", tr("Stop", "Стоп"), craftLeft_);
        btn(2, by, 90, 22, b, Act::CraftStop, 0, Style::Danger, Font::Small);
    } else {
        btn(2, by, 62, 22, sel && sel->kind == 1 ? tr("Enchant", "Зачаровать") : tr("Create", "Создать"), Act::CraftMake, 0,
            can && (most > 0 || (sel && sel->kind == 1)) ? Style::Primary : Style::Disabled, Font::Small).guid =
            sel ? stampId(sel->spell, sel->kind, sel->item) : 0;   // this recipe, not the selection
        if (sel && sel->kind == 0) {
            snprintf(b, sizeof b, "%s %u", tr("All", "Все"), (unsigned)(most < 999 ? most : 999));
            btn(66, by, 66, 22, b, Act::CraftAll, 0, can && most > 1 ? Style::Normal : Style::Disabled, Font::Small).guid =
                stampId(sel->spell, sel->item, most);   // this recipe, this many (the number shown)
        }
    }
    btn(136, by, 88, 22, tr("Have mats", "Есть реагенты"), Act::CraftHaveMats, 0, craftHaveMats_ ? Style::ToggleOn : Style::Toggle, Font::Small);   // 6.90
    if (rs.empty() && craftHaveMats_) list_.text(8, top + 4, tr("Nothing you can make now.", "Сейчас ничего не сделать."), kGrey, false, Font::Small);
    if (pages > 1) pager(by, page_, pages);
    (void)in;
}

// ------------------------------------------------------------------ Quests: log, one quest, reputation
void GameUi::drawQuestLog(w3n::GameSession& g, const Input& in) {
    std::vector<w3n::QuestLogEntry> log = g.questLog();
    if (logView_ == 1 && (logSel_ < 0 || logSel_ >= (int)log.size())) logView_ = 0;
    const int by = kTabY - 24;
    char b[96];
    if (logView_ == 2) {   // reputation
        btn(2, kTop + 2, 72, 18, tr("Quests", "Задания"), Act::LogBack, 0, Style::Toggle, Font::Small);
        btn(76, kTop + 2, 92, 18, tr("Reputation", "Репутация"), Act::LogReputation, 0, Style::ToggleOn, Font::Small);
        std::vector<w3n::GameSession::RepLine> reps = g.reputations();
        if (!g.factions.loaded()) list_.text(8, kTop + 28, tr("No factions.txt on the SD card.", "Нет factions.txt на SD-карте."), kGrey);
        else if (reps.empty()) list_.text(8, kTop + 28, tr("No reputations yet.", "Репутации пока нет."), kGrey);
        const int per = 6;
        int pages = std::max(1, ((int)reps.size() + per - 1) / per);
        page_ = std::min(page_, pages - 1);
        for (int r = 0; r < per; ++r) {
            int i = page_ * per + r;
            if (i >= (int)reps.size()) break;
            const w3n::GameSession::RepLine& l = reps[i];
            const int y = kTop + 24 + r * 24;
            int32_t into = l.value - w3n::rankFloor(l.rank);
            int32_t span = l.rank == w3n::Rank::Exalted ? 1000 : w3n::rankFloor((w3n::Rank)((int)l.rank + 1)) - w3n::rankFloor(l.rank);
            uint32_t c = (uint8_t)l.rank <= (uint8_t)w3n::Rank::Hostile ? kRed : l.rank == w3n::Rank::Unfriendly ? kOrange
                       : l.rank == w3n::Rank::Neutral ? kYellow : kGreen;
            list_.rect(2, y, kTouchW - 4, 22, r % 2 ? kRowAlt : kRow);
            list_.textFit(6, y + 1, l.name, 170, kText, false);
            snprintf(b, sizeof b, "%s %ld/%ld%s", w3n::rankName(l.rank), (long)into, (long)span, l.atWar ? " !" : "");
            list_.textRight(kTouchW - 6, y + 1, b, c, false);
            list_.bar(6, y + 14, kTouchW - 12, 4, span ? (float)into / span : 0, c);
        }
        pager(by, page_, pages);
        return;
    }
    if (logView_ == 1) {   // one quest
        const w3n::QuestLogEntry& e = log[logSel_];
        const w3n::QuestInfo* q = g.questInfo(e.id);
        struct L { uint32_t color; std::string text; Font f; uint32_t item = 0; };
        std::vector<L> body;
        std::string title = trText(g.questTitle(e.id));
        if (q && q->level) title += " [" + std::to_string(q->level) + "]";
        for (const std::string& l : HudList::wrap(title, kTouchW - 12, Font::Normal)) body.push_back({kGold, l, Font::Normal});
        for (const std::string& p : g.questProgress(e))
            body.push_back({p == "(complete)" ? kGreen : p == "(failed)" ? kRed : kText,
                            "  " + (p == "(complete)" ? std::string(tr("(complete)", "(выполнено)")) : p == "(failed)" ? std::string(tr("(failed)", "(провалено)")) : trText(p)),
                            Font::Small});
        if (q) {
            for (const std::string& l : HudList::wrap(trText(q->objectives), kTouchW - 12)) body.push_back({kGrey, l, Font::Small});
            if (!q->details.empty()) {
                body.push_back({kGold, tr("Description", "Описание"), Font::Small});
                for (const std::string& l : HudList::wrap(trText(q->details), kTouchW - 12)) body.push_back({kGrey, l, Font::Small});
            }
            // 6.94: the rewards, as in the quest window: the ones to choose from, the fixed ones, the money (a tap shows the item)
            bool anyChoice = false, anyFixed = false;
            for (int i = 0; i < 6; ++i) anyChoice |= q->choiceItem[i] != 0;
            for (int i = 0; i < 4; ++i) anyFixed |= q->rewardItem[i] != 0;
            auto itemLine = [&](uint32_t id, uint32_t count) {
                const w3n::ItemInfo* info = g.itemInfo(id);
                L l{qualityColor(info ? info->quality : 1), g.itemName(id) + (count > 1 ? " x" + std::to_string(count) : std::string()), Font::Normal};
                l.item = id;
                body.push_back(l);
            };
            if (anyChoice) {
                body.push_back({kGold, tr("Choose one reward:", "Награда на выбор:"), Font::Normal});
                for (int i = 0; i < 6; ++i) if (q->choiceItem[i]) itemLine(q->choiceItem[i], q->choiceCount[i]);
            }
            if (anyFixed) {
                body.push_back({kGold, anyChoice ? tr("You will also receive:", "А также:") : tr("You will receive:", "Вы получите:"), Font::Normal});
                for (int i = 0; i < 4; ++i) if (q->rewardItem[i]) itemLine(q->rewardItem[i], q->rewardCount[i]);
            }
            if (q->money) body.push_back({kText, std::string(tr("Money: ", "Деньги: ")) + w3n::moneyText(q->money), Font::Small});
        } else {
            body.push_back({kGrey, tr("(asking the server...)", "(запрос к серверу...)"), Font::Small});
        }
        const int top = kTop + 4, bottom = by - 4;
        auto lineH = [&](const L& l) { return l.item ? 24 : HudList::lineHeight(l.f); };
        int maxScroll = 0, hTotal = 0;
        for (const L& l : body) hTotal += lineH(l);
        int skip = 0, acc = 0;
        while (skip < (int)body.size() && hTotal - acc > bottom - top) acc += lineH(body[skip++]);
        maxScroll = skip;
        questScroll_ = std::min(questScroll_, maxScroll);
        qsOn_ = true; qsX_ = 0; qsY_ = top; qsW_ = kTouchW; qsH_ = bottom - top;   // 6.94: a finger drag scrolls the text
        int y = top;
        for (int i = questScroll_; i < (int)body.size(); ++i) {
            const L& l = body[i];
            const int lh = lineH(l);
            if (y + lh > bottom) break;
            if (l.item) {
                list_.rect(4, y, kTouchW - 8, 22, kRow);
                iconBox(6, y + 1, 20, itemIcon(g, l.item), l.text, l.color);
                list_.textFit(32, y + 3, l.text, kTouchW - 40, l.color, true, l.f);
                Button& bt = region(4, y, kTouchW - 8, 22, Act::ItemInfo, 999);
                bt.infoKind = 1;
                bt.infoId = l.item;
            } else {
                list_.text(6, y, l.text, l.color, true, l.f);
            }
            y += lh;
        }
        btn(2, by, 58, 22, tr("Back", "Назад"), Act::LogBack, 0, Style::Normal, Font::Small);
        btn(62, by, 82, 22, watch_.tracked(e.id) ? tr("Untrack", "Не следить") : tr("Track", "Следить"), Act::TrackQuest, 0,
            watch_.tracked(e.id) ? Style::ToggleOn : Style::Normal, Font::Small);
        // Compass button: sets this quest as the one the compass points at.
        const int compassX = kTouchW - 28, compassY = kTop + 2;
        btn(compassX, compassY, 24, 18, "", Act::CompassQuest, 0,
            compassQuest_ == e.id ? Style::ToggleOn : Style::Normal, Font::Small);
        const uint32_t compassCol = compassQuest_ == e.id ? kGold : kGrey;
        list_.outline(compassX + 7, compassY + 3, 10, 12, compassCol);
        list_.rect(compassX + 11, compassY + 4, 2, 10, compassCol);
        list_.rect(compassX + 8, compassY + 8, 8, 2, compassCol);
        btn(146, by, 66, 22, tr("Abandon", "Отказ"), Act::LogAbandon, 0, Style::Danger, Font::Small);
        if (maxScroll) {
            btn(220, by, 46, 22, "▲", Act::QuestScroll, -3, questScroll_ ? Style::Normal : Style::Disabled);
            btn(270, by, 46, 22, "▼", Act::QuestScroll, 3, questScroll_ < maxScroll ? Style::Normal : Style::Disabled);
        }
        return;
    }
    btn(2, kTop + 2, 72, 18, tr("Quests", "Задания"), Act::LogBack, 0, Style::ToggleOn, Font::Small);
    btn(76, kTop + 2, 92, 18, tr("Reputation", "Репутация"), Act::LogReputation, 0, Style::Toggle, Font::Small);
    snprintf(b, sizeof b, "%d/%d", (int)log.size(), w3n::kQuestLogSize);
    list_.textRight(kTouchW - 6, kTop + 5, b, kGrey);
    if (log.empty()) list_.text(8, kTop + 30, tr("Your quest log is empty.", "Журнал заданий пуст."), kGrey, true, Font::Normal);
    const int per = 6;
    int pages = std::max(1, ((int)log.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    for (int k = 0; k < per; ++k) {
        int r = page_ * per + k;
        if (r >= (int)log.size()) break;
        const w3n::QuestLogEntry& e = log[r];
        const w3n::QuestInfo* q = g.questInfo(e.id);
        const int y = kTop + 22 + k * 25;
        list_.rect(2, y, kTouchW - 4, 23, k % 2 ? kRowAlt : kRow);
        if (watch_.tracked(e.id)) list_.rect(4, y + 7, 9, 9, questSlotColor(watch_.slot(e.id)));   // 6.63: the colour its area has on the map
        uint32_t c = e.failed ? kRed : e.complete ? kGreen : kGold;
        list_.textFit(17, y + 3, trText(g.questTitle(e.id)), 230, c, false, Font::Normal);
        std::string st = e.failed ? tr("failed", "провал") : e.complete ? tr("done", "готово") : q && q->level ? "[" + std::to_string(q->level) + "]" : "";
        list_.textRight(kTouchW - 6, y + 6, st, e.failed ? kRed : e.complete ? kGreen : kGrey, false);
        region(2, y, kTouchW - 4, 23, Act::LogSelect, r).guid = e.id;   // queued identity: the quest, not the row
    }
    pager(by, page_, pages);
    (void)in;
}

// ------------------------------------------------------------------ Social: group, guild, friends, ignore
void GameUi::drawSocial(w3n::GameSession& g, const Input& in) {
    if (in.offline) {
        const char* names[] = {tr("Party", "Группа"), tr("Gear", "Снаряж."), tr("Orders", "Приказы")};
        const int ids[] = {0, 5, 6};
        if (subSocial_ != 0 && subSocial_ != 5 && subSocial_ != 6) subSocial_ = 0;
        for (int i = 0; i < 3; ++i)
            btn(2 + i * 105, kTop + 2, 103, 18, names[i], Act::SubView, ids[i], subSocial_ == ids[i] ? Style::ToggleOn : Style::Toggle, Font::Small);
        if (subSocial_ == 5) { drawCompanionGear(g, in); return; }
        if (subSocial_ == 6) { compPage_ = 0; drawCompanions(g, in); return; }
    } else {
        const char* names[] = {tr("Group", "Группа"), tr("Guild", "Гильдия"), tr("Friends", "Друзья"), tr("Ignore", "Игнор"), tr("Allies", "Союзники")};
        if (subSocial_ > 4) subSocial_ = 0;
        for (int i = 0; i < 5; ++i)
            btn(2 + i * 63, kTop + 2, 61, 18, names[i], Act::SubView, i, subSocial_ == i ? Style::ToggleOn : Style::Toggle, Font::Small);
        if (subSocial_ == 4) { drawCompanions(g, in); return; }
    }
    const bool raidPages = subSocial_ == 0 && g.party.members.size() > 5;   // (batch H: a raid - shorter rows, page buttons under)
    const bool roomy = windowEnlarged();
    const int top = kTop + 24, rowH = raidPages ? (roomy ? 24 : 20) : (roomy ? 28 : 24), per = roomy ? 4 : 5, by = kTabY - 24;
    auto row = [&](int k, bool sel) {
        const int y = top + k * rowH;
        list_.rect(2, y, kTouchW - 4, rowH - 2, sel ? kRowSel : k % 2 ? kRowAlt : kRow);
        if (sel) list_.outline(2, y, kTouchW - 4, rowH - 2, kGold);
        return y;
    };
    char b[96];
    if (subSocial_ == 0) {   // the group
        if (!g.party.inGroup) list_.text(8, top + 4, tr("You are not in a group.", "Вы не в группе."), kGrey, true, Font::Normal);
        // WoWVita batch H: a raid pages five at a time (a page a subgroup)
        const int gpages = std::max(1, ((int)g.party.members.size() + per - 1) / per);
        if (page_ >= gpages) page_ = gpages - 1;
        for (int k = 0; k < per; ++k) {
            const size_t i = (size_t)(page_ * per + k);
            if (i >= g.party.members.size()) break;
            const w3n::PartyMember& pm = g.party.members[i];
            w3n::PartyMember v = g.memberView(pm);
            int y = row(k, socialSel_ == (int)i);
            list_.textFit(6, y + 1, (g.party.leader == pm.guid ? "◆ " : "") + pm.name, 150, pm.online() ? kText : kGrey, false, Font::Normal);
            snprintf(b, sizeof b, "L%u", (unsigned)v.level);
            list_.text(170, y + 3, b, kGold, false);
            if (v.maxHp) list_.bar(200, y + 8, 110, 5, (float)v.hp / v.maxHp, hudRgba(30, 200, 30));
            region(2, y, kTouchW - 4, rowH - 2, Act::SocialPick, (int)i).guid = pm.guid;   // queued identity
        }
        int x = 2;
        if (!in.offline) { btn(x, by, 84, 22, tr("Invite", "Пригласить"), Act::GroupInvite, 0, Style::Normal, Font::Small); x += 86; }
        if (g.party.inGroup) { btn(x, by, 70, 22, tr("Leave", "Выйти"), Act::GroupLeave, 0, Style::Danger, Font::Small); x += 72; }
        if (!in.offline && !(socialSel_ >= 0 && socialSel_ < (int)g.party.members.size()) && (!g.party.inGroup || g.isLeader())) {   // CMSG_RESET_INSTANCES
            btn(x, by, 96, 22, tr("Reset dungeons", "Сброс подзем."), Act::ResetInstances, 0, Style::Normal, Font::Small); x += 98;
        }
        if (socialSel_ >= 0 && socialSel_ < (int)g.party.members.size()) {
            if (in.offline) {
                for (int role = 0; role < 4; ++role) {
                    const char* roles[] = {"Tank", "Heal", "Melee", "Ranged"};
                    const char* rolesRu[] = {"Танк", "Лекарь", "Ближн.", "Дальн."};
                    btn(x, by, 58, 22, tr(roles[role], rolesRu[role]), Act::CompSetRole, role, Style::Normal, Font::Small).guid =
                        g.party.members[socialSel_].guid;   // queued identity: whose role
                    x += 60;
                }
            } else {
            btn(x, by, 54, 22, tr("Whisper", "Шёпот"), Act::Whisper, socialSel_, Style::Normal, Font::Small).guid =
                g.party.members[socialSel_].guid;   // queued identity: who it acts on, not the row
            x += 56;
            if (g.isLeader()) {
                btn(x, by, 46, 22, tr("Kick", "Искл."), Act::GroupKick, socialSel_, Style::Danger, Font::Small).guid =
                    g.party.members[socialSel_].guid;
                x += 48;
                btn(x, by, 50, 22, tr("Leader", "Лидер"), Act::GroupPromote, socialSel_, Style::Normal, Font::Small).guid =
                    g.party.members[socialSel_].guid;
            }
            }
        }
        if (gpages > 1) {   // (batch H: a raid's pages, a subgroup each)
            const int py = top + per * rowH + 2;
            btn(kTouchW - 120, py, 56, 20, tr("< Prev", "< Назад"), Act::PagePrev, 0, page_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
            btn(kTouchW - 60, py, 56, 20, tr("Next >", "Далее >"), Act::PageNext, 0, page_ + 1 < gpages ? Style::Normal : Style::Disabled, Font::Small);
            snprintf(b, sizeof b, "%s %d/%d", tr("Group", "Группа"), page_ + 1, gpages);
            list_.text(6, py + 5, b, kGrey, false, Font::Small);
        }
        return;
    }
    if (subSocial_ == 1) {   // the guild
        if (!g.guildId()) {
            list_.text(8, top + 4, tr("You are not in a guild.", "Вы не в гильдии."), kGrey, true, Font::Normal);
            return;
        }
        if (!g.guild.rosterSeen && in.nowMs - g.guild.rosterMs > 3000) g.requestGuildRoster(in.nowMs);
        int online = 0;
        for (const w3n::GuildMember& m : g.guild.members) online += m.online != 0;
        snprintf(b, sizeof b, "%s  %d/%d", g.guild.name.empty() ? "..." : g.guild.name.c_str(), online, (int)g.guild.members.size());
        list_.textFit(6, top, b, kTouchW - 12, kGreen, true, Font::Normal);
        const int lt = top + 16, perG = 4;
        int pages = std::max(1, ((int)g.guild.members.size() + perG - 1) / perG);
        page_ = std::min(page_, pages - 1);
        for (int k = 0; k < perG; ++k) {
            int i = page_ * perG + k;
            if (i >= (int)g.guild.members.size()) break;
            const w3n::GuildMember& m = g.guild.members[i];
            const int y = lt + k * 24;
            list_.rect(2, y, kTouchW - 4, 22, socialSel_ == i ? kRowSel : k % 2 ? kRowAlt : kRow);
            list_.textFit(6, y + 3, m.name, 120, m.online ? classColor(m.cls) : kGrey, false, Font::Normal);
            snprintf(b, sizeof b, "%u %s", (unsigned)m.level, className(m.cls));
            list_.text(140, y + 5, b, m.online ? kText : kGrey, false);
            std::string rank = m.rank < g.guild.ranks.size() ? g.guild.ranks[m.rank] : std::string();
            list_.textRight(kTouchW - 6, y + 5, m.online ? rank : tr("offline", "не в сети"), kGrey, false);
            region(2, y, kTouchW - 4, 22, Act::SocialPick, i).guid = m.guid;   // queued identity
        }
        int x = 2;
        if (socialSel_ >= 0 && socialSel_ < (int)g.guild.members.size() && g.guild.members[socialSel_].online) {
            btn(x, by, 56, 22, tr("Whisper", "Шёпот"), Act::Whisper, socialSel_, Style::Normal, Font::Small).guid =
                g.guild.members[socialSel_].guid;   // queued identity
            x += 58;
        }
        btn(x, by, 70, 22, tr("Invite", "Пригл."), Act::GroupInvite, 0, Style::Normal, Font::Small); x += 72;
        btn(x, by, 60, 22, tr("Leave", "Выйти"), Act::GroupLeave, 0, Style::Danger, Font::Small);
        pager(by, page_, pages);
        return;
    }
    if (subSocial_ == 2) {   // friends
        if (g.friends.empty()) list_.text(8, top + 4, tr("No friends yet.", "Друзей пока нет."), kGrey, true, Font::Normal);
        int pages = std::max(1, ((int)g.friends.size() + per - 1) / per);
        page_ = std::min(page_, pages - 1);
        for (int k = 0; k < per; ++k) {
            int i = page_ * per + k;
            if (i >= (int)g.friends.size()) break;
            const w3n::FriendEntry& f = g.friends[i];
            int y = row(k, socialSel_ == i);
            std::string nm = g.playerName(f.guid, in.nowMs);
            list_.textFit(6, y + 3, nm.empty() ? "..." : nm, 130, f.online() ? classColor(f.cls) : kGrey, false, Font::Normal);
            if (f.online()) {
                snprintf(b, sizeof b, "%u %s%s", (unsigned)f.level, className(f.cls), f.status == 2 ? " AFK" : f.status == 4 ? " DND" : "");
                list_.text(150, y + 5, b, kText, false);
            } else {
                list_.text(150, y + 5, tr("offline", "не в сети"), kGrey, false);
            }
            region(2, y, kTouchW - 4, rowH - 2, Act::SocialPick, i).guid = f.guid;   // queued identity
        }
        int x = 2;
        btn(x, by, 70, 22, tr("Add", "Добавить"), Act::FriendAdd, 0, Style::Normal, Font::Small); x += 72;
        if (socialSel_ >= 0 && socialSel_ < (int)g.friends.size()) {
            if (g.friends[socialSel_].online()) {
                btn(x, by, 56, 22, tr("Whisper", "Шёпот"), Act::Whisper, socialSel_, Style::Normal, Font::Small).guid =
                    g.friends[socialSel_].guid;   // queued identity
                x += 58;
            }
            btn(x, by, 62, 22, tr("Remove", "Удалить"), Act::FriendRemove, socialSel_, Style::Danger, Font::Small).guid =
                g.friends[socialSel_].guid;
        }
        pager(by, page_, pages);
        return;
    }
    // ignore
    if (g.ignored.empty()) list_.text(8, top + 4, tr("Nobody is ignored.", "Никто не игнорируется."), kGrey, true, Font::Normal);
    int pages = std::max(1, ((int)g.ignored.size() + per - 1) / per);
    page_ = std::min(page_, pages - 1);
    for (int k = 0; k < per; ++k) {
        int i = page_ * per + k;
        if (i >= (int)g.ignored.size()) break;
        int y = row(k, socialSel_ == i);
        std::string nm = g.playerName(g.ignored[i], in.nowMs);
        list_.textFit(6, y + 3, nm.empty() ? "..." : nm, 200, kText, false, Font::Normal);
        region(2, y, kTouchW - 4, rowH - 2, Act::SocialPick, i).guid = g.ignored[i];   // queued identity
    }
    btn(2, by, 70, 22, tr("Add", "Добавить"), Act::IgnoreAdd, 0, Style::Normal, Font::Small);
    if (socialSel_ >= 0 && socialSel_ < (int)g.ignored.size())
        btn(74, by, 70, 22, tr("Remove", "Убрать"), Act::IgnoreRemove, socialSel_, Style::Danger, Font::Small).guid =
            g.ignored[socialSel_];   // queued identity
    pager(by, page_, pages);
}

// ------------------------------------------------------------------ Settings: controls, graphics, interface
void GameUi::drawSettings(const Input& in) {
    // WoWVita: five tabs - Controls, Audio, Graphics (two pages), Interface, Realm - plus the
    // read-only Controls overview page. Page ids: 0 Controls, 1 Audio, 2 Graphics, 3 Interface,
    // 4 Realm, 5 Graphics page 2, 6 Controls overview. The tab is not saved (it resets to
    // Controls), so no saved index needs remapping. The 3DS build keeps its old pages:
    // 0 Controls, 1 Graphics (with the volumes), 2 Interface, 3 FSR, 4 Realm.
#if defined(W3D_COMPAT)
    const char* names[5] = {tr("Controls", "Управление"), tr("Audio", "Звук"), tr("Graphics", "Графика"),
                            tr("Interface", "Интерфейс"), tr("Realm", "Мир")};
    if (subSettings_ < 0 || subSettings_ > 6) subSettings_ = 0;
#else
    const char* names[5] = {tr("Controls", "Управление"), tr("Graphics", "Графика"), tr("Interface", "Интерфейс"),
                            tr("FSR", "FSR"), tr("Realm", "Мир")};
    if (subSettings_ < 0 || subSettings_ > 4) subSettings_ = 0;
#endif
    const int nTabs = 5;
    // WoWVita: a row of buttons shares its width by label length, so a long translated
    // label gets room from a short neighbour instead of being cut (btn() shrinks what
    // still does not fit). The sub-tabs use it too: equal fifths cut the Russian names.
    struct RowBtn { const char* t; bool on; int arg; };
    auto rowBtns = [&](int x, int yy, int total, int hh, Act act, std::initializer_list<RowBtn> bs) {
        int need = 0;
        for (const RowBtn& b : bs) need += HudList::width(b.t, Font::Small) + 10;
        const int usable = total - 2 * ((int)bs.size() - 1);
        int cx = x, i = 0;
        for (const RowBtn& b : bs) {
            const int w = ++i == (int)bs.size() ? x + total - cx
                          : std::max(18, usable * (HudList::width(b.t, Font::Small) + 10) / std::max(need, 1));
            btn(cx, yy, w, hh, b.t, act, b.arg, b.on ? Style::ToggleOn : Style::Toggle, Font::Small);
            cx += w + 2;
        }
    };
    {
        RowBtn tabs[5];
        for (int i = 0; i < nTabs; ++i) {
            const bool on = subSettings_ == i
#if defined(W3D_COMPAT)
                            || (i == 2 && subSettings_ == 5) || (i == 0 && subSettings_ == 6)
#endif
                ;
            tabs[i] = {names[i], on, i};
        }
        rowBtns(2, kTop + 2, 316, 18, Act::SubView, {tabs[0], tabs[1], tabs[2], tabs[3], tabs[4]});
    }
    if (focusOn_ && focusY_ == kTop + 11)   // pad focus on a sub-tab: centre it on the tab as drawn
        if (const Button* b = hit(focusX_, focusY_); b && b->act == Act::SubView && b->arg < 5) focusX_ = b->cx();
    if (subSettings_ == 4) { drawRealm(); return; }   // WoWVita: the single-player realm's rules
    if (!in.cfg) return;
    const PadConfig& c = *in.cfg;
    int y = kTop + 24;
    auto label = [&](const char* t) {   // a long translated row name shrinks into its column, never cut
        const int tw = HudList::width(t, Font::Small);
        if (tw <= 110) list_.text(6, y + 4, t, kText, false, Font::Small);
        else list_.textScaled(6, y + 4, t, kText, 110.0f / (float)tw, false, Font::Small);
    };
    const int bh = 19;
    // Lit means one thing: this is the state in force. A choice row lights the chosen
    // value; a single button whose label states its current state ("Noon", "No weather",
    // "Dim: off") is always lit, like a one-button choice row - unlit read as greyed out,
    // and a negative label unlit was a double negative. A button that only names the
    // feature ("Compass", "Minimap") lights when the feature is on/shown.
    auto opt = [&](int x, int w, const char* t, bool on, int arg) { btn(x, y, w, bh, t, Act::Setting, arg, on ? Style::ToggleOn : Style::Toggle, Font::Small); };
    auto optRow = [&](int x, int total, std::initializer_list<RowBtn> bs) { rowBtns(x, y, total, bh, Act::Setting, bs); };
    // a note/value that does not fit its space shrinks whole instead of ending in ".." or
    // running under the neighbouring button (the language note, the fourth-core note, Bar %)
    auto textShrink = [&](int x, int yy, const std::string& t, int maxW, uint32_t col, bool centred, bool shadow = false,
                          float maxK = 1.0f) {
        const int tw = HudList::width(t, Font::Small);
        if (tw <= maxW && maxK >= 1.0f) {
            if (centred) list_.textCentered(x, yy, t, col, shadow, Font::Small);
            else list_.text(x, yy, t, col, shadow, Font::Small);
        } else {
            const float k = std::min(maxK, (float)maxW / (float)std::max(tw, 1));
            list_.textScaled(centred ? x - (int)(tw * k) / 2 : x,
                             yy + (int)((1.0f - k) * (float)HudList::lineHeight(Font::Small) / 2.0f),
                             t, col, k, shadow, Font::Small);
        }
    };
    char b[32];
    // 19px rows on both builds: at 21 the non-Vita pages ran under the tab bar
    // (Interface's ninth row, Graphics' ambience volume, both past kTabY).
    const int rs = 19;
    if (subSettings_ == 0) {
#if !defined(W3D_COMPAT)
        y -= 3;   // Scheme plus the rows below (and the Old scheme's notes) clear Debug / Quit
        label(tr("Scheme", "Схема"));
        opt(120, 96, "Forever", c.scheme == PadScheme::New3DS, 0);   // WoWVita: the 3DS schemes keep their old names
        opt(220, 96, "Classic", c.scheme == PadScheme::Old3DS, 1);
        y += rs;
        if (c.scheme == PadScheme::Old3DS) {   // 7.23: the Old 3DS D-pad is always the hotbar (X changes the set)
            // Two short note lines in 16px, shrunk whole to the column (never cut): the
            // run / face / hold rows below stay live under this scheme, so they stay shown.
            label(tr("D-pad", "Крестовина"));
            textShrink(120, y, btnText(tr("{X}: tap set, hold target menu", "{X}: тап — сет, меню цели")), 196, kGrey, false, false, 0.85f);
            textShrink(120, y + 8, btnText(tr("{Y}: hold look (zoom), tap clear; {L} + {Y}: aim ring",
                                              "{Y}: обзор (зум), сброс цели; {L} + {Y}: прицел")),
                       196, kGrey, false, false, 0.85f);
            y += 16;
        }
#endif
        {
#if defined(W3D_COMPAT)
            y -= 3;   // seven rows clear the Controls overview button pinned below
#endif
            label(tr("Start running at", "Бег от"));
            opt(120, 62, "0.3", fabsf(c.runThreshold - 0.3f) < 0.05f, 10);
            opt(186, 62, "0.5", fabsf(c.runThreshold - 0.5f) < 0.05f, 11);
            opt(252, 62, "0.7", fabsf(c.runThreshold - 0.7f) < 0.05f, 12);
            y += rs;
            label(tr("Face movement", "Лицом к ходу"));
            opt(120, 96, tr("On", "Вкл"), c.faceMovement, 20);
            opt(220, 96, tr("Off", "Выкл"), !c.faceMovement, 21);
            y += rs;
            label(btnText(tr("{ZL} / {ZR} + rear", "{ZL} / {ZR} + задн. панель")).c_str());   // hold-vs-toggle governs every key section, rear included
            opt(120, 96, tr("Hold", "Удерживать"), !c.toggleModifiers, 30);
            opt(220, 96, tr("Toggle", "Переключать"), c.toggleModifiers, 31);
            y += rs;
        }
        label(tr("Camera", "Камера"));
        // (#339: Follow shares the Camera row; lit = camera follow on)
        optRow(120, 128, {{tr("Follow", "Следом"), c.cameraFollow, 284},   // 284: 283 is dark mode (Interface page)
                          {tr("Invert Y", "Инверсия Y"), c.invertY, 40}});
        btn(252, y, 20, 19, "-", Act::Setting, 50, Style::Normal);
        snprintf(b, sizeof b, "%.1f", c.camSpeed);
        list_.textCentered(284, y + 4, b, kText);
        btn(296, y, 20, 19, "+", Act::Setting, 51, Style::Normal);
        y += rs;
        label(tr("Ground spells", "Спеллы на землю"));   // UI stage 10
        opt(120, 96, tr("Aim", "Целиться"), c.groundCast == 0, 190);
        opt(220, 96, tr("At target", "В цель"), c.groundCast == 1, 191);
#if defined(W3D_COMPAT)
        y += rs;
        label(tr("Touch taps", "Тапы"));   // WoWVita: a tap on your own portrait targets you; a tap on nothing clears the target
        optRow(120, 196, {{tr("Portrait: self", "Портрет: себя"), c.tapPortrait, 255},
                          {tr("Empty: clear", "Пусто: сброс"), c.tapClear, 256}});
        y += rs;
        // WoWVita (#267): the rear touchpad's quadrants are two key sections, each with its own toggle:
        // top L2/R2 (purple), bottom L3/R3 (cyan). Controls, not Interface.
        label(tr("Back touch", "Задняя панель"));
        optRow(120, 196, {{c.companionKeys ? tr("L2/R2 keys: on", "L2/R2 клавиши: вкл") : tr("L2/R2 keys: off", "L2/R2 клавиши: выкл"),
                           true, 277},   // label states the state: always lit (see opt)
                          {c.l3r3Keys ? tr("L3/R3 keys: on", "L3/R3 клавиши: вкл") : tr("L3/R3 keys: off", "L3/R3 клавиши: выкл"),
                           true, 282}});
        btn(2, kTabY - 20, 314, 19, tr("Controls overview", "Обзор управления"), Act::SubView, 6, Style::Normal, Font::Small);
#endif
#if defined(W3D_COMPAT)
    } else if (subSettings_ == 6) {
        // Read-only: what every input does (the README's Controls table, in game).
        const char* rows[][2] = {
            {tr("Left stick", "Левый стик"), tr("Move (light push: walk)", "Движение (слабо: шаг)")},
            {tr("Right stick", "Правый стик"), tr("Camera", "Камера")},
            {tr("D-pad", "Крестовина"), tr("Action bar slots", "Слоты панели действий")},
            {tr("Cross", "Крест"), tr("Jump (hold: swim up)", "Прыжок (держать: плыть вверх)")},   // always Cross/Circle: the enter-button swap is absorbed by the pad mapping
            {tr("Circle", "Круг"), tr("Cancel; in a window: back / close", "Отмена; в окне: назад / закрыть")},
            {tr("Square", "Квадрат"), tr("Interact / talk / loot / attack", "Действие / говорить / добыча / атака")},
            {tr("Hold Square", "Держать Квадрат"), tr("Auto-run on/off (1 s, alone, no window)", "Автобег вкл/выкл (1 с, один, без окна)")},
            {tr("Triangle", "Треугольник"), tr("Tap: cycle enemies, hold: clear target", "Тап: враги по кругу, держать: сброс цели")},
            {"L1 / R1 / L1+R1", tr("Extra action-bar sets", "Дополнительные наборы панели")},
            {tr("Rear pad top", "Задняя панель сверху"), tr("L2 / R2 keys (if enabled)", "Клавиши L2 / R2 (если включены)")},
            {tr("Rear pad bottom", "Задняя панель снизу"), tr("L3 / R3 keys (if enabled)", "Клавиши L3 / R3 (если включены)")},
            {"SELECT", tr("Target menu or last window; + D-pad: tabs", "Меню цели / последнее окно; + крестовина: вкладки")},
            {"START", tr("Main menu", "Главное меню")},
            {tr("Tap creature", "Тап по существу"), tr("Target it; tap again to interact", "Цель; ещё тап — действие")},
            {tr("Tap portrait", "Тап по портрету"), tr("Target yourself; empty: clear (each if enabled, no window)", "Вы сами; пусто: сброс (каждый, если вкл, без окна)")},
            {tr("Window open", "Окно открыто"), tr("Triangle: D-pad + enter, back, Square info", "Треугольник: крестовина + ввод, назад, Квадрат инфо")},   // enter is Circle and back is Cross on Japanese systems
        };
        y -= 2;
        for (const auto& r : rows) {   // scaled down: 16 rows fit above the Back button without touching;
                                       // each cell shrinks to its column whole (a long translation is
                                       // smaller, never cut with "..")
            const float k0 = std::min(0.75f, 106.0f / std::max(1, HudList::width(r[0], Font::Small)));
            const float k1 = std::min(0.75f, 204.0f / std::max(1, HudList::width(r[1], Font::Small)));
            list_.textScaled(6, y, r[0], kGold, k0, false, Font::Small);
            list_.textScaled(114, y, r[1], kText, k1, false, Font::Small);
            y += 8;
        }
        btn(2, kTabY - 20, 314, 19, tr("< Controls", "< Управление"), Act::SubView, 0, Style::Normal, Font::Small);
    } else if (subSettings_ == 1) {
        y += 6;   // three volume rows, room to breathe
        const char* vn[3] = {tr("Music", "Музыка"), tr("Sound effects", "Звуковые эффекты"), tr("Ambience", "Окружение")};
        const int vv[3] = {c.musicVol, c.sfxVol, c.ambVol};
        for (int i = 0; i < 3; ++i) {
            label(vn[i]);
            btn(120, y, 30, bh, "-", Act::Setting, 140 + i * 10, vv[i] > 0 ? Style::Normal : Style::Disabled);
            list_.bar(154, y + 6, 74, 7, vv[i] / 10.0f, kGold, hudRgba(0, 0, 0, 140));
            snprintf(b, sizeof b, "%d", vv[i]);
            textShrink(257, y + 3, vv[i] ? b : tr("muted", "без звука"), 54, kText, true, true);   // a zero volume is muted, not "off" (the off-hand slot's word in some tables)
            btn(286, y, 30, bh, "+", Act::Setting, 141 + i * 10, vv[i] < 10 ? Style::Normal : Style::Disabled);
            y += 26;
        }
#endif
    } else if (subSettings_ ==
#if defined(W3D_COMPAT)
               2   // Graphics page 1 (Audio is 1)
#else
               1   // Graphics (Interface is 2: claiming it here too made Horizon unreachable)
#endif
              ) {
        y -= 3;   // seven rows clear the More button pinned below
        label(tr("Draw distance", "Дальность"));
        const char* d[4] = {tr("Near", "Близко"), tr("Normal", "Норм."), tr("Far", "Далеко"), tr("Max", "Макс.")};
        optRow(120, 196, {{d[0], c.drawDist == 0, 70}, {d[1], c.drawDist == 1, 71}, {d[2], c.drawDist == 2, 72},
                          {d[3], c.drawDist == 3, 73},
                          {c.autoDetail ? tr("Auto: on", "Авто: вкл") : tr("Auto: off", "Авто: выкл"), true, 75}});   // 6.72: a separate toggle beside the distance choice, labelled as one (Normal + Auto both lit read as two choices)
        y += rs;
#if defined(W3D_COMPAT)
        label(tr("Horizon", "Горизонт"));   // 6.34b: the ground and far buildings past the draw distance (costs GPU time)
        const char* hz[3] = {tr("Off", "Выкл"), "800", "1200"};
        for (int i = 0; i < 3; ++i) opt(120 + i * 65, 62, hz[i], c.horizon == i, 210 + i);
        y += rs;
#endif
        label(tr("Crowds", "Толпы"));
        // shared width by label: fixed 47px quarters cut "All creatures" in five of six languages,
        // while the numbers need almost none of theirs
        optRow(120, 196, {{"10", c.crowd == 0, 80}, {"20", c.crowd == 1, 81}, {"40", c.crowd == 2, 82},
                          {tr("All creatures", "Все существа"), c.crowd == 3, 83}});   // its own key: "All" alone agrees with other nouns in translation
        y += rs;
        label(tr("Scenery", "Объекты мира"));   // every doodad, large ones too; buildings and ground stay
        opt(120, 96, c.doodads ? tr("Shown", "Показано") : tr("Hidden", "Скрыто"), true, 90);   // label states the state: always lit
        opt(220, 96, c.fadeIn ? tr("Fade in: on", "Появление: вкл") : tr("Fade in: off", "Появление: выкл"), true, 205);   // stage 6.11
        y += rs;
        label(tr("Effects", "Эффекты"));   // flames, smoke, lamp glows and spell effects: Off is all of them
        const char* fxn[3] = {tr("Off", "Выкл"), tr("Few", "Мало"), tr("Many", "Много")};   // a count, not a quality: Low/High agree with other nouns
        for (int i = 0; i < 3; ++i) opt(120 + i * 65, 62, fxn[i], c.effects == i, 170 + i);
        y += rs;
#if defined(W3D_COMPAT)
        label(tr("Shadows", "Тени"));
        const char* sq[4] = {tr("Off", "Выкл"), tr("Low", "Низк."), tr("Medium", "Средн."), tr("High", "Выс.")};
        optRow(120, 196, {{sq[0], c.shadows == 0, 286}, {sq[1], c.shadows == 1, 287},
                          {sq[2], c.shadows == 2, 288}, {sq[3], c.shadows == 3, 289}});
        y += rs;
        label(tr("Grass", "Трава"));   // density and distance, each cycles
        {
            char gl[32], gd2[32];
            if (c.grass == 0) std::snprintf(gl, sizeof gl, "%s", tr("Density: none", "Плотность: нет"));   // not "Density No": Off is a yes/no answer elsewhere
            else std::snprintf(gl, sizeof gl, "%s %s", tr("Density", "Плотность"), sq[std::clamp(c.grass, 0, 3)]);
            const char* gd[4] = {tr("Near", "Близко"), tr("Medium", "Средне"), tr("Far", "Далеко"), tr("Max", "Макс.")};
            std::snprintf(gd2, sizeof gd2, "%s %s", tr("Distance", "Дальность"), gd[std::clamp(c.grassDist, 0, 3)]);
            optRow(120, 196, {{gl, true, 273}, {gd2, c.grass > 0, 269}});   // distance is moot with no grass: unlit then
        }
        btn(2, kTabY - 20, 314, 19, tr("More >", "Ещё >"), Act::SubView, 5, Style::Normal, Font::Small);
#else
        label(tr("Top screen", "Верх. экран"));
        opt(120, 62, tr("Normal", "Обычный"), c.topMode == 0, 95);
        opt(184, 62, "800x240", c.topMode == 1, 96);
        opt(248, 62, "3D", c.topMode == 2, 97);
        y += rs;
        const char* vn[3] = {tr("Music", "Музыка"), tr("Sound effects", "Звуковые эффекты"), tr("Ambience", "Окружение")};   // volumes, not the visual Effects row above
        const int vv[3] = {c.musicVol, c.sfxVol, c.ambVol};
        for (int i = 0; i < 3; ++i) {
            label(vn[i]);
            btn(120, y, 30, bh, "-", Act::Setting, 140 + i * 10, vv[i] > 0 ? Style::Normal : Style::Disabled);
            list_.bar(154, y + 6, 74, 7, vv[i] / 10.0f, kGold, hudRgba(0, 0, 0, 140));
            snprintf(b, sizeof b, "%d", vv[i]);
            textShrink(243, y + 3, vv[i] ? b : tr("muted", "без звука"), 28, kText, true, true);
            btn(258, y, 30, bh, "+", Act::Setting, 141 + i * 10, vv[i] < 10 ? Style::Normal : Style::Disabled);
            y += 19;
        }
#endif
#if defined(W3D_COMPAT)
    } else if (subSettings_ == 5) {
        y -= 3;   // seven rows clear the Back button pinned below
        label(tr("My day length", "Длина моего дня"));   // my own day, in real hours (the Realm page has the realm's)
        {
            char dl[32];
            if (c.dayOwn <= 0.0f) std::snprintf(dl, sizeof dl, "%s", tr("Realm's day", "День мира"));
            else if (c.dayOwn >= 23.99f) std::snprintf(dl, sizeof dl, "%s", tr("Real clock", "Реальное время"));
            else std::snprintf(dl, sizeof dl, "%s", trFormat("%g h day", "%g ч/сутки", {(double)c.dayOwn}).c_str());
            opt(120, 196, dl, c.dayLight, 268);   // moot at Noon: unlit, like grass distance with no grass
        }
        y += rs;
        label(tr("Lighting / fog", "Свет / туман"));   // day and night on the world; the zone's own fog for the hour
        opt(120, 96, c.dayLight ? tr("Day/night", "День/ночь") : tr("Noon", "Полдень"), true, 262);
        opt(220, 96, c.zoneFog ? tr("Zone fog", "Туман зоны") : tr("Plain fog", "Обычный туман"), true, 263);
        y += rs;
        label(tr("Sky", "Небо"));   // weather, sun glare, god rays
        optRow(120, 196, {{c.weather ? tr("Weather", "Погода") : tr("No weather", "Без погоды"), true, 265},
                          {c.glare ? tr("Glare", "Блики") : tr("No glare", "Без бликов"), true, 266},
                          {c.godRays ? tr("God rays", "Лучи") : tr("No rays", "Без лучей"), true, 267}});
        y += rs;
        label(tr("Far buildings", "Дальние здания"));   // city buildings hidden behind others are not drawn; far buildings as one light mesh
        opt(120, 96, c.pvs ? tr("Hide hidden: on", "Скрывать: вкл") : tr("Hide hidden: off", "Скрывать: выкл"), true, 260);
        opt(220, 96, c.hlod ? tr("One mesh: on", "Один меш: вкл") : tr("One mesh: off", "Один меш: выкл"), true, 261);
        y += rs;
        label(tr("Performance", "Производительность"));
        opt(120, 96, c.pace == 2 ? tr("Auto 60/30", "Авто 60/30") : c.pace == 1 ? tr("Steady 30", "Ровно 30") : tr("Free pace", "Свободный темп"),
            true, 204);   // frame pacing: off -> 30 -> auto ("Free pace" is a state)
        opt(220, 96, c.perfLog ? tr("Perf log: on", "Лог: вкл") : tr("Perf log: off", "Лог: выкл"), true, 202);
        y += rs;
        // WoWVita: optional fourth CPU core (CapUnlocker). The button shows the setting; the note under
        // it shows availability/activation, and warns when enabled without CapUnlocker (three-core fallback).
        label(tr("Fourth core", "4-е ядро"));
        const compat::cpu::Status cs = compat::cpu::status();
        opt(120, 196, c.fourthCore ? tr("Fourth CPU core: on", "4-е ядро CPU: вкл") : tr("Fourth CPU core: off", "4-е ядро CPU: выкл"),
            !c.fourthCore || cs.available || !cs.probed, 278);   // on but CapUnlocker absent: not in force, unlit (the note says why)
        y += rs;
        {
            const char* note = cs.utilized ? tr("Active: background work also runs on core 3.", "Активно: фоновая работа также на ядре 3.")
                               : c.fourthCore && cs.probed && !cs.available
                                   ? tr("CapUnlocker not detected: using three cores.", "CapUnlocker не найден: работают три ядра.")
                               : cs.available && c.fourthCore ? tr("CapUnlocker detected. On: starting on core 3.", "CapUnlocker найден. Вкл: запуск на ядре 3.")
                               : cs.available ? tr("CapUnlocker detected. Off: three cores.", "CapUnlocker найден. Выкл: три ядра.")
                                              : tr("Needs the CapUnlocker plugin; optional.", "Нужен плагин CapUnlocker; необязательно.");
            textShrink(6, y + 4, note, 308, kGrey, false);
        }
        btn(2, kTabY - 20, 314, 19, tr("< Graphics", "< Графика"), Act::SubView, 2, Style::Normal, Font::Small);
#endif
    } else if (subSettings_ ==
#if defined(W3D_COMPAT)
               3
#else
               2
#endif
              ) {
        // Vita: eight rows at 19px fill the page exactly (no pinned button on this page).
        // Non-Vita's eight rows end with Horizon: start 3px up so it clears the tab bar.
#if !defined(W3D_COMPAT)
        y -= 3;
#endif
        label(tr("Language", "Язык"));
        {   // One switch for interface + converted data: tap to cycle. A language whose
            // converted data is not installed is UI-only — the button is unlit and the
            // note says so, instead of silently switching only the interface. When the
            // converted language is picked but not running yet, the note says restart:
            // the interface switches at once, the game data at the next start.
            const std::string locale = ui::languageCode(c.lang);
            const std::vector<std::string> installed = datapaths::installedLanguages();
            bool converted = false;
            for (const std::string& l : installed) converted |= l == locale;
            opt(120, 92, ui::languageName(c.lang), true, 100);   // the chosen language, always lit: unlit read as greyed out; the note beside it carries UI-only/restart
            // An old conversion names no language (empty list): its data may already be
            // this language, so "UI only" would mislabel it - say what is known instead.
            const char* note = installed.empty() ? tr("Old conversion", "Старая конвертация")
                               : !converted ? tr("UI only", "Только UI")
                               : datapaths::pendingLanguage() == locale &&
                                         datapaths::currentLanguage() != locale
                                   ? tr("Restart needed", "Нужен перезапуск")
                                   : datapaths::currentLanguage() != locale
                                         ? tr("Other data", "Другие данные")
                                         : "";
            if (*note) textShrink(216, y + 4, note, 100, kGrey, false);
        }
        y += rs;
        label(tr("Dark mode", "Тёмная тема"));
        opt(120, 96, tr("On", "Вкл"), c.darkMode, 292);   // WoWVita: dark steel UI chrome instead of gold
        opt(220, 96, tr("Off", "Выкл"), !c.darkMode, 293);
        y += rs;
        label(tr("List text size", "Размер текста списков"));   // the list rows, not every text
        opt(120, 96, tr("Normal", "Обычный"), !c.bigText, 290);
        opt(220, 96, tr("Large", "Крупный"), c.bigText, 291);
        y += rs;
#if defined(W3D_COMPAT)
        label(tr("HUD / buttons", "HUD / кнопки"));   // the HUD's size, and the touch buttons' apart from it
        btn(120, y, 24, bh, "-", Act::Setting, 250, Style::Normal);
        snprintf(b, sizeof b, "HUD %d%%", (int)lroundf(c.uiScale * 100));   // each stepper says which size it is
        textShrink(168, y + 4, b, 44, kText, true, true);   // clear of the + button at 194
        btn(194, y, 24, bh, "+", Act::Setting, 251, Style::Normal);
        btn(222, y, 24, bh, "-", Act::Setting, 252, Style::Normal);
        snprintf(b, sizeof b, "%s %d%%", tr("Btn", "Кнопки"), (int)lroundf(c.touchScale * 100));
        textShrink(270, y + 4, b, 42, kText, true, true);   // clear of the + button at 294
        btn(294, y, 24, bh, "+", Act::Setting, 253, Style::Normal);
        y += rs;
        label(tr("Dim HUD / bubbles", "Тусклый HUD / облачка"));
        optRow(120, 196, {{c.dimHud ? tr("Dim: on", "Туск.: вкл") : tr("Dim: off", "Туск.: выкл"), true, 120},
                          {c.chatBubbles ? tr("Bubbles: on", "Облачка: вкл") : tr("Bubbles: off", "Облачка: выкл"), true, 121}});   // 6.67
        y += rs;
        label(tr("Auto tabs", "Автовкладки"));
        opt(120, 90, c.autoTabs ? tr("On", "Вкл") : tr("Off", "Выкл"), true, 130);   // the state in force, lit either way
        btn(214, y, 24, bh, "-", Act::Setting, 270, Style::Normal);   // the folded window's bar: how solid it stays
        snprintf(b, sizeof b, "%s %d%%", tr("Folded", "Свёрнуто"), c.barOpacity);   // the folded window's bar: how solid it stays
        textShrink(262, y + 4, b, 46, kText, true, true);   // the gap between its steppers, clear of + at 290
        btn(290, y, 24, bh, "+", Act::Setting, 271, Style::Normal);
        y += rs;
        // WoWVita: the quest tracker, minimap, on-screen chat and FPS share a row (each button toggles)
        label(tr("Show on screen", "На экране"));   // each button toggles; lit = shown
        optRow(120, 196, {{tr("Quests", "Квесты"), c.questTracker, 62}, {tr("Minimap", "Миникарта"), c.minimap, 254},
                          {tr("Chat", "Чат"), c.screenChat, 285},   // the latest five chat lines on the left
                          {tr("FPS / ping", "FPS / пинг"), c.showStats, 182}});   // it shows the ping too
        y += rs;
        label(tr("Marks", "Метки"));   // compass, quest marker, nameplates, companion icons/faces
        optRow(120, 196, {{tr("Compass", "Компас"), c.compass, 275},
                          {c.compassQuest ? tr("Quest dir.", "Цель квеста") : tr("No quest dir.", "Без указателя"),
                           c.compass, 276},   // moot without the compass itself: unlit until Compass is on
                          {c.npcNames ? tr("NPC names", "Имена NPC") : tr("No NPC names", "Без имён NPC"), true, 279},   // WoWVita: NPC/mob nameplates, not players
                          {c.companionClassIcons ? tr("Icons", "Классы") : tr("Faces", "Портреты"),
                           true, 274}});   // "Faces" is a state, not an off switch
#else
        label(tr("Dim HUD / bubbles", "Тусклый HUD / облачка"));
        opt(120, 96, c.dimHud ? tr("Dim: on", "Туск.: вкл") : tr("Dim: off", "Туск.: выкл"), true, 120);
        opt(220, 96, c.chatBubbles ? tr("Bubbles: on", "Облачка: вкл") : tr("Bubbles: off", "Облачка: выкл"), true, 121);   // 6.67
        y += rs;
        label(tr("Auto tabs", "Автовкладки"));
        opt(120, 96, c.autoTabs ? tr("On", "Вкл") : tr("Off", "Выкл"), true, 130);
        y += rs;
        // Quest tracker and FPS / ping share a row (each button toggles, lit = shown, as
        // on the Vita page): nine rows do not fit above the tab bar even at 19px.
        label(tr("Show on screen", "На экране"));
        optRow(120, 196, {{tr("Quests", "Квесты"), c.questTracker, 62},
                          {tr("FPS / ping", "FPS / пинг"), c.showStats, 182}});   // 5.35e: small, at the bottom of the top screen
        y += rs;
        label(tr("Log / GPU / Frame", "Лог / GPU / Кадр"));
        opt(120, 64, c.perfLog ? tr("Log", "Лог") : tr("no log", "без лога"), true, 202);
        opt(186, 64, c.gpuKick ? tr("GPU early", "GPU рано") : tr("GPU end", "GPU конец"), true, 203);
        opt(252, 64, c.pace == 2 ? tr("Auto 60/30", "Авто 60/30") : c.pace == 1 ? tr("Steady 30", "Ровно 30") : tr("Free", "Свободно"), true, 204);   // 6.71
        y += rs;
        label(tr("Horizon", "Горизонт"));   // 6.34b: the ground and far buildings past the draw distance (costs GPU time)
        const char* hz[3] = {tr("Off", "Выкл"), "800", "1200"};
        for (int i = 0; i < 3; ++i) opt(120 + i * 65, 62, hz[i], c.horizon == i, 210 + i);
#endif
    } else {
        y -= 4;
        label(tr("Internal width", "Внутр. ширина"));   // 7.27: 0 off, 1 sharp at 1:1, 2..4 lower and upscaled
        const char* fm[5] = {tr("Off", "Выкл"), tr("Sharp", "Резк."), "320", "240", "200"};
        for (int i = 0; i < 5; ++i) opt(120 + i * 39, 39, fm[i], c.fsr == i, 220 + i);
        y += 20;
        // Notes shrink whole to their column instead of ending in ".." (textFit cut them).
        label(tr("Output", "Выход"));
        textShrink(120, y + 2, c.topMode == 1 ? "800x240 (wide)" : c.topMode == 2 ? "400x240 (3D)" : "400x240", 190, kText, false);
        y += 20;
        label(tr("Wide mode", "Широкий"));
        textShrink(120, y + 2, tr("uses 2x the internal width", "удваивает внутр. ширину"), 190, kGrey, false);
        y += 20;
        label(tr("What it is", "Что это"));
        textShrink(120, y + 2, tr("PICA TEV 3-tap upscale, not AMD FSR", "PICA TEV 3-tap апскейл, не AMD FSR"), 190, kGrey, false);
        y += 20;
        textShrink(120, y + 2, tr("HUD and UI stay at the output size", "HUD и UI — в разрешении экрана"), 190, kGrey, false);
        y += 20;
        textShrink(120, y + 2, tr("Changes on the fly, no restart", "Меняется на лету, без перезапуска"), 190, kGrey, false);
    }
#if !defined(W3D_COMPAT)
    // Debug / Quit stay on the Controls page and in START (the Vita page has the overview there)
    if (subSettings_ != 0) return;
    const int by = kTabY - 24, bh2 = 22;
    btn(2, by, 156, bh2, tr("Debug page", "Отладка"), Act::MenuItem, 8, Style::Normal, Font::Small);
    btn(162, by, 154, bh2, tr("Quit", "Выход"), Act::MenuItem, 9, Style::Danger, Font::Small);
#endif
}

// WoWVita: Settings > Realm - the single-player rules, like a server owner's mangosd.conf (offline_realm.conf).
// Two columns of switches / rates; a tap steps the value (and saves), the line below explains the last one touched.
void GameUi::drawRealm() {
    w3n::offline::realmEnsureLoaded();   // before offline ever started this page showed defaults, and one tap saved them over the conf
    int y = kTop + 22;   // two px up: the three help lines below clear the buttons
    const int n = w3n::offline::realmOptionCount();
    constexpr int kPerPage = 10;   // (two columns of five: the rest on the next page - the tabs are below)
    const int pages = (n + kPerPage - 1) / kPerPage;
    if (realmPage_ < 0 || realmPage_ >= pages) realmPage_ = 0;
    const int colW = 157, bh = 19;
    for (int k = 0; k < kPerPage; ++k) {
        const int i = realmPage_ * kPerPage + k;
        if (i >= n) break;
        const int col = k % 2, row = k / 2;
        const int x = 2 + col * (colW + 2), yy = y + row * (bh + 1);
        std::string val = trText(w3n::offline::realmOptionValue(i));
        if (val.size() > 2 && val.compare(val.size() - 2, 2, " h") == 0)
            val = val.substr(0, val.size() - 1) + tr("h", "ч");   // the hour suffix in this language, not a Latin h
        char b[128];
        snprintf(b, sizeof b, "%s%s%s", trText(w3n::offline::realmOptionName(i)).c_str(), tr(": ", ": "), val.c_str());   // French puts a space before the colon (lang file)
        const bool def = w3n::offline::realmOptionIsDefault(i);
        btn(x, yy, colW, bh, b, Act::Realm, i, def ? Style::Toggle : Style::ToggleOn, Font::Small);
    }
    y += (kPerPage / 2) * (bh + 1) + 2;
    const int sel = realmSel_ >= 0 && realmSel_ < n ? realmSel_ : -1;
    // the lit legend stays on the page whichever rule was touched last
    const std::string help = sel >= 0 ? trText(w3n::offline::realmOptionName(sel)) + tr(": ", ": ") +
                                            trText(w3n::offline::realmOptionHelp(sel)) +
                                            tr(" (lit = not the default)", " (подсвечено: не по умолчанию)")
                                      : std::string(tr("Single player only. Lit = changed from the default. Saved in offline_realm.conf.",
                                                       "Только одиночная игра. Подсвечено: не по умолчанию. Файл offline_realm.conf."));
    // Scaled down a little so three lines fit above the buttons: at full size the
    // longest help (Party Management, in every language) lost its last line.
    for (const std::string& l : HudList::wrap(help, (kTouchW - 8) * 5 / 4, Font::Small)) {
        if (y > kTabY - 36) break;   // the last help line ends above the buttons at kTabY - 24
        list_.textScaled(4, y, l, kGrey, 0.8f, false, Font::Small);
        y += 8;
    }
    btn(2, kTabY - 24, 156, 22, tr("Reset to defaults", "Правила по умолчанию"), Act::Realm, -1, Style::Normal, Font::Small);
    if (pages > 1) {
        char b[32];
        snprintf(b, sizeof b, "%s %d/%d", tr("More", "Ещё"), realmPage_ + 1, pages);
        btn(162, kTabY - 24, 156, 22, b, Act::Realm, -2, Style::Normal, Font::Small);
    }
}

// ------------------------------------------------------------------ START menu, the target's menu, buffs
void GameUi::drawMenu(w3n::GameSession& g) {
    window(4, kTop + 2, kTouchW - 8, kContentH - 4, true);
    const char* items[12] = {tr("Chat", "Чат"), tr("Bags", "Сумки"), tr("Equipment", "Экипировка"), tr("Spells", "Книга"),
                             tr("Quests", "Задания"), tr("Buffs", "Эффекты"), tr("Settings", "Настройки"), tr("Free camera", "Своб. камера"),
                             tr("Debug page", "Отладка"), tr("Quit", "Выход"), tr("Pet", "Питомец"), tr("Characters", "Персонажи")};
    // the action of each button: 10 is the pet (menu action 12), 11 the character list (menu action 13)
    static const int kAction[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13};
    static const int kOrder[11] = {0, 1, 2, 3, 4, 5, 6, 8, 10, 11, 9};   // the free camera is gone (stage 5.31); Quit last
    int k = 0;
    for (int i : kOrder) {
        if (i == 10 && !g.petGuid()) continue;   // UI stage 13: only with a pet
        btn(14 + (k % 2) * 148, kTop + 8 + (k / 2) * 27, 142, 24, items[i], Act::MenuItem, kAction[i], i == 9 ? Style::Danger : Style::Normal);
        ++k;
    }
    btn(kTouchW - 80, kTabY - 28, 70, 22, tr("Close", "Закрыть"), Act::ClosePanel, 0, Style::Normal, Font::Small);
}

void GameUi::drawContext(w3n::GameSession& g, const Input& in) {
    // the original's unit menu (UnitPopup): for a player Whisper, Inspect, Invite, Trade, Follow, Duel, Add friend, Ignore ...
    window(4, kTop + 2, kTouchW - 8, kContentH - 4, true);
    const w3n::WorldObject* t = g.objects.find(g.target());
    std::vector<int> items;
    if (t) {
        const bool player = t->type == w3n::ObjType::Player && !t->self;
        const bool member = g.inParty(t->guid);
        items.push_back(0);
        if (!player) items.push_back(1);
        items.push_back(2);
        if (player) {
            items.push_back(3);                                                        // whisper
            items.push_back(12);                                                       // inspect
            if (!member && (!g.party.inGroup || g.isLeader())) items.push_back(5);    // invite
            if (!in.offline) items.push_back(9);                                       // multiplayer trade
            items.push_back(g.following == t->guid ? 16 : 13);                         // follow / stop following
            if (!g.duel.active()) items.push_back(14);                                 // duel
            items.push_back(10);                                                       // add friend
            if (g.guildId()) items.push_back(11);                                      // guild invite
            items.push_back(15);                                                       // ignore
        } else if (t->self) {
            items.push_back(12);                                                       // our own gear and honour
        } else if (t->isUnitLike()) {
            items.push_back(g.following == t->guid ? 16 : 13);
        }
        if (member && g.isLeader()) { items.push_back(6); items.push_back(7); }        // uninvite, promote
        items.push_back(4);
    } else {
        list_.textCentered(kTouchW / 2, kTop + 20, tr("No target", "Нет цели"), kGrey, true, Font::Normal);
        if (g.following) items.push_back(16);
    }
    if (g.party.inGroup) items.push_back(8);
    const char* names[17] = {tr("Attack", "Атаковать"), tr("Interact", "Действие"), tr("Assist", "Помочь"), tr("Whisper", "Шёпот"),
                             tr("Clear target", "Сбросить цель"), tr("Invite", "В группу"), tr("Uninvite", "Исключить"),
                             tr("Make leader", "Сделать лидером"), tr("Leave party", "Покинуть группу"), tr("Trade", "Обмен"),
                             tr("Add friend", "В друзья"), tr("Guild invite", "В гильдию"), tr("Inspect", "Осмотреть"),
                             tr("Follow", "Следовать"), tr("Duel", "Дуэль"), tr("Ignore", "Игнорировать"),
                             tr("Stop following", "Не следовать")};
    // three columns of buttons (up to 18)
    const int cols = 3, bw = (kTouchW - 20 - (cols - 1) * 4) / cols, bh = 24, y0 = kTop + (t ? 8 : 40);
    for (size_t k = 0; k < items.size() && k < 18; ++k) {
        const int i = items[k];
        btn(10 + (int)(k % cols) * (bw + 4), y0 + (int)(k / cols) * (bh + 4), bw, bh, names[i], Act::ContextItem, i,
            i == 8 || i == 6 || i == 15 ? Style::Danger : i == 0 || i == 14 ? Style::Primary : Style::Normal, Font::Small);
    }
    btn(kTouchW - 80, kTabY - 28, 70, 22, tr("Close", "Закрыть"), Act::ClosePanel, 0, Style::Normal, Font::Small);
}

// UI stage 9: another player's gear (their visible items: what everybody sees of them) and honour, like the original's
// InspectFrame; a tap on an item shows its tooltip.
void GameUi::drawInspect(w3n::GameSession& g) {
    window(2, kTop + 2, kTouchW - 4, kContentH - 4, true);
    const w3n::WorldObject* o = g.objects.find(inspect_);
    if (!o || o->type != w3n::ObjType::Player) {
        list_.textCentered(kTouchW / 2, kTop + 60, tr("Out of range", "Слишком далеко"), kGrey, true, Font::Normal);
        btn(kTouchW - 80, kTabY - 28, 70, 22, tr("Close", "Закрыть"), Act::ClosePanel, 0, Style::Normal, Font::Small);
        return;
    }
    auto cellAt = [&](int slot, int x, int y, int size) {
        const uint32_t entry = g.visibleItem(*o, slot);
        if (entry) {
            const w3n::ItemInfo* info = g.itemInfo(entry);
            iconBox(x, y, size, itemIcon(g, entry), g.itemName(entry), qualityColor(info ? info->quality : 1));
            Button& b = region(x - 1, y - 1, size + 2, size + 2, Act::InspectSlot, (int)entry);
            b.infoKind = 1;
            b.infoId = entry;
        } else {
            ui::Image bg = assets().namedIcon(("slot_" + std::to_string(slot)).c_str());
            if (bg.ok()) list_.image(x, y, size, size, bg, hudRgba(150, 150, 150));
            else {
                list_.rect(x, y, size, size, kRowAlt);
                list_.textCentered(x + size / 2, y + size / 2 - 5, HudList::fit(slotShortName(slot), size - 2), hudRgba(110, 104, 92), false);
            }
            list_.outline(x - 1, y - 1, size + 2, size + 2, kFrameDim);
        }
    };
    static const int left[8] = {0, 1, 2, 14, 4, 3, 18, 8}, right[8] = {9, 5, 6, 7, 10, 11, 12, 13};
    const int cs = 32, step = 36, y0 = kTop + 8;
    for (int i = 0; i < 8; ++i) {
        cellAt(left[i], 8 + (i % 2) * step, y0 + (i / 2) * step, cs);
        cellAt(right[i], kTouchW - 8 - cs - (1 - i % 2) * step, y0 + (i / 2) * step, cs);
    }
    const int cx0 = 8 + 2 * step + 4, cx1 = kTouchW - 8 - 2 * step - 4, cw = cx1 - cx0, mid = cx0 + cw / 2;
    const std::string nm = o->self ? std::string() : (o->name.empty() ? g.objects.nameOf(o->guid) : o->name);
    list_.textCentered(mid, y0, HudList::fit(nm.empty() ? std::string(tr("You", "Вы")) : nm, cw, Font::Normal), kGold, true, Font::Normal);
    const uint32_t b0 = o->field(w3n::UF::UNIT_BYTES_0), race = b0 & 0xFF, cls = (b0 >> 8) & 0xFF;
    static const char* kRaceEn[11] = {"", "Human", "Orc", "Dwarf", "Night Elf", "Undead", "Tauren", "Gnome", "Troll", "Goblin", "High Elf"};
    static const char* kRaceRu[11] = {"", "Человек", "Орк", "Дворф", "Ночной эльф", "Нежить", "Таурен", "Гном", "Тролль", "Гоблин", "Высший эльф"};
    char b[80];
    snprintf(b, sizeof b, "%s %u", tr("Level", "Уровень"), (unsigned)o->level());
    list_.textCentered(mid, y0 + 16, b, kText);
    snprintf(b, sizeof b, "%s %s", race < 11 ? tr(kRaceEn[race], kRaceRu[race]) : "", className(cls));
    list_.textCentered(mid, y0 + 28, HudList::fit(b, cw), classColor(cls));
    // honour (MSG_INSPECT_HONOR_STATS)
    const w3n::GameSession::HonorView& h = g.honor;
    if (h.known && h.guid == o->guid) {
        const bool horde = race == 2 || race == 5 || race == 6 || race == 8;
        static const char* kRuA[14] = {"Рядовой", "Капрал", "Сержант", "Старший сержант", "Старшина", "Рыцарь", "Рыцарь-лейтенант",
            "Рыцарь-капитан", "Рыцарь-защитник", "Лейтенант-командор", "Командор", "Маршал", "Фельдмаршал", "Главнокомандующий"};
        static const char* kRuH[14] = {"Разведчик", "Рубака", "Сержант", "Старший сержант", "Старшина", "Каменный страж",
            "Кровавый страж", "Легионер", "Центурион", "Защитник", "Генерал-лейтенант", "Генерал", "Полководец", "Верховный полководец"};
        const char* rank = w3n::pvpRankName(h.highestRank, horde);
        if (rank[0] && h.highestRank >= 5 && h.highestRank <= 18)
            rank = tr(rank, (horde ? kRuH : kRuA)[h.highestRank - 5]);
        int y = y0 + 46;
        if (rank[0]) { list_.textCentered(mid, y, HudList::fit(rank, cw), kYellow); y += 12; }
        snprintf(b, sizeof b, "%s: %u", tr("Honorable kills", "Почётные победы"), (unsigned)h.lifetimeHK);
        list_.textCentered(mid, y, HudList::fit(b, cw), kGrey);
        y += 12;
        if (h.todayKills) { snprintf(b, sizeof b, "%s: %u", tr("Today", "Сегодня"), (unsigned)h.todayKills); list_.textCentered(mid, y, b, kGrey); }
    }
    for (int k = 0; k < 3; ++k) cellAt(15 + k, cx0 + (cw - 3 * step) / 2 + k * step + 2, y0 + 3 * step, cs);
    list_.text(10, kTabY - 22, tr("tap an item for its tooltip", "нажмите на предмет - описание"), kGrey);
    btn(kTouchW - 80, kTabY - 28, 70, 22, tr("Close", "Закрыть"), Act::ClosePanel, 0, Style::Normal, Font::Small);
}

void GameUi::drawBuffs(w3n::GameSession& g, const Input& in) {
    window(2, kTop + 2, kTouchW - 4, kContentH - 4, true);
    // WoWVita (#193): weapon enchantments first (purple), then auras - an imbue is not an aura, so an
    // aura-only list hid every rank the server sent no aura for.
    std::vector<w3n::GameSession::EffectView> av = g.selfEffects(in.nowMs);
    if (av.empty()) list_.text(12, kTop + 14, tr("No buffs or debuffs.", "Нет эффектов."), kGrey, true, Font::Normal);
    bool selFound = false;
    for (size_t r = 0; r < av.size() && r < 6; ++r) {
        const w3n::GameSession::EffectView& a = av[r];
        const int y = kTop + 8 + (int)r * 25;
        const bool sel = !a.weaponEnchant && a.spell && a.spell == buffSel_;   // enchantments are not cancelable here
        selFound = selFound || sel;
        list_.rect(8, y, kTouchW - 16, 23, sel ? kRowSel : r % 2 ? kRowAlt : kRow);
        iconBox(10, y + 1, 21, spellIcon(a.spell), a.name,
                a.weaponEnchant ? hudRgba(160, 90, 255) : a.debuff ? kRed : kFrame);
        std::string nm = a.name;
        if (a.stacks > 1) nm += " (" + std::to_string(a.stacks) + ")";
        else if (a.charges > 1) nm += " (" + std::to_string(a.charges) + ")";
        list_.textFit(36, y + 4, nm, 200,
                      a.weaponEnchant ? hudRgba(200, 160, 255) : a.debuff ? kRed : a.cancelable ? kGreen : kYellow,
                      false, Font::Normal);
        if (a.leftMs) list_.textRight(kTouchW - 12, y + 6, secs(a.leftMs), kText, false);
        Button& b = region(8, y, kTouchW - 16, 23, Act::BuffPick, a.weaponEnchant ? 0 : (int)a.spell);
        b.infoKind = 3;
        b.infoId = a.spell;
    }
    if (!selFound) buffSel_ = 0;
    const int by = kTabY - 28;
    if (buffSel_) btn(10, by, 120, 22, tr("Cancel buff", "Снять эффект"), Act::BuffCancel, 0, Style::Primary, Font::Small);
    else list_.text(12, by + 6, tr("tap a buff to cancel it", "выберите эффект, чтобы снять"), kGrey);
    btn(kTouchW - 80, by, 70, 22, tr("Close", "Закрыть"), Act::ClosePanel, 0, Style::Normal, Font::Small);
}

// ------------------------------------------------------------------ WoWVita: the companions page
// Microbot WoW's ".z" chat commands (what its PC addon, the Companions Control Panel, sends), on three pages: Orders (with a
// role filter), Hire (class + role, dismiss / set role of the target) and Marks. Single player's core understands the same words.
namespace {
struct CompCmd { const char* label; const char* labelRu; int cmd; };   // cmd: index into GameUi's kCompCmds (game_ui.cpp)
const CompCmd kCompFight[4] = {{"Attack", "Атака", 0}, {"Stop", "Стоп", 1}, {"Pull", "Пулл", 2}, {"Who", "Кто", 3}};
const CompCmd kCompMove[4] = {{"Come", "Ко мне", 4}, {"Come+stay", "Ко мне+стоп", 5}, {"Stay", "Стоять", 6}, {"Move", "Идти", 7}};
const CompCmd kCompHold[4] = {{"Pause", "Пауза", 8}, {"Unpause", "Снять паузу", 9}, {"Follow", "Следовать", 10},
                              {"Unfollow", "Не след.", 11}};
const char* const kCompClassShort[9] = {"War", "Pal", "Hunt", "Rogue", "Priest", "Sham", "Mage", "Lock", "Druid"};
const char* const kCompRoleLabel[4] = {"Tank", "Healer", "Melee", "Ranged"};
const char* const kCompFilterLabel[5] = {"All", "Tank", "Healer", "Melee", "Ranged"};
const char* const kCompFilterLabelRu[5] = {"Все", "Танк", "Лекарь", "Ближн.", "Дальн."};
const char* const kCompMarkShort[8] = {"Star", "Circ", "Diam", "Tri", "Moon", "Sq", "X", "Skull"};
const char* const kCompMarkShortRu[8] = {"Звезда", "Круг", "Ромб", "Треуг.", "Луна", "Квадр.", "Крест", "Череп"};
}  // namespace

// WoWVita: each class's specs as Microbot names them (its talents page; paladin might / magic from its .z page)
const char* const kCompSpecs[9][3] = {
    {"Prot", "Arms", "Fury"}, {"Might", "Magic", nullptr}, {"Marks", "Beast", nullptr}, {"Combat", nullptr, nullptr},
    {"Holy", "Shadow", nullptr}, {"Enh", "Ele", "Resto"}, {"Fire", "Frost", "Arcane"}, {"Destro", nullptr, nullptr},
    {"Feral", "Balance", "Resto"}};

void GameUi::drawCompanions(w3n::GameSession& g, const Input& in) {
    int y = kTop + 24;
    const int x0 = 50;
    if (compPage_ == 1) compPage_ = 0;
    // ---- the page chips (online only)
    if (!in.offline) {
        const char* pages[3] = {tr("Orders", "Приказы"), tr("Marks", "Метки"), tr("Gear", "Снаряж.")};
        const int ids[3] = {0, 2, 3};
        for (int i = 0; i < 3; ++i)
            btn(2 + i * 50, y, 48, 20, pages[i], Act::CompPage, ids[i], compPage_ == ids[i] ? Style::ToggleOn : Style::Toggle, Font::Small);
        char b[40];
        if (g.party.raid) snprintf(b, sizeof b, "%d", (int)g.party.members.size() + 1);
        else snprintf(b, sizeof b, "%d/4", (int)g.party.members.size());
        list_.textRight(kTouchW - 6, y + 4, g.party.inGroup ? std::string(g.party.raid ? tr("raid ", "рейд ") : tr("party ", "группа ")) + b
                                                           : tr("no party", "нет группы"),
                        kGrey, false, Font::Small);
        y += 24;
    }
    if (compPage_ == 3) { drawCompanionGear(g, in); return; }
    auto label = [&](const char* t) { list_.text(4, y + 5, t, kGold, false, Font::Small); };
    auto rowOf = [&](const char* title, const CompCmd* c, int n) {
        label(title);
        const int w = (kTouchW - x0 - 2) / n;
        for (int i = 0; i < n; ++i)
            btn(x0 + i * w, y, w - 2, 22, tr(c[i].label, c[i].labelRu), Act::Companion, c[i].cmd,
                c[i].cmd == 0 ? Style::Primary : Style::Normal, Font::Small);
        y += 25;
    };
    std::vector<std::string> help;
    bool showOfflineSettings = false;
    if (compPage_ == 0) {
        label(tr("Who", "Кто"));
        {
            const int w = (kTouchW - x0 - 2) / 5;
            for (int i = 0; i < 5; ++i)
                btn(x0 + i * w, y, w - 2, 22, tr(kCompFilterLabel[i], kCompFilterLabelRu[i]), Act::CompFilter, i,
                    compFilter_ == i ? Style::ToggleOn : Style::Toggle, Font::Small);
            y += 25;
        }
        rowOf(tr("Fight", "Бой"), kCompFight, 4);
        rowOf(tr("Move", "Движ."), kCompMove, 4);
        rowOf(tr("Hold", "Пауза"), kCompHold, 4);
        if (in.pad && (in.pad->compSet || (in.pad->keySection == 1 && in.pad->set)) && in.compKeys) {   // #267: a section is active - orders are picked for its keys
            const char* set = in.pad->compSet ? companionSetName(in.pad->compSet) : padSetName(in.pad->set);
            label(set);
            btn(x0, y, 100, 22, tr("Clear a key", "Очистить"), Act::CompKeyClear, 0, bindArmed_ && bindWhat_.type == ActionSlot::Empty ? Style::ToggleOn : Style::Danger, Font::Small);
            list_.textFit(x0 + 104, y + 6, binding() ? tr("now press a button", "теперь нажмите кнопку") : tr("tap an order", "выберите приказ"),
                          kTouchW - x0 - 108, in.pad->compSet ? (rearSetSection(in.pad->compSet) == 3 ? hudRgba(90, 230, 255) : hudRgba(190, 110, 255)) : hudRgba(255, 210, 60), false, Font::Small);   // purple L2/R2, cyan L3/R3, gold L1/R1 (#267)
            y += 25;
            help.push_back(std::string(tr("Assigning companion keys: keep holding ", "Назначение клавиш: удерживайте ")) + set +
                           tr(", tap an order, then tap a cell (the top tabs switch tiers) or press a button.",
                              ", выберите приказ, затем ячейку (вкладки сверху меняют уровень) или нажмите кнопку."));
        } else if (in.offline && !in.compStatus.empty()) help.push_back(in.compStatus);
        else help.push_back(tr("Who: come, stay, move and pause go to those only. Attack / pull: your target. Hire at an innkeeper.",
                               "Кто: приказы только для них. Атака / пулл: ваша цель. Наём у трактирщика."));
    }
    if (in.offline || compPage_ == 2) {
        if (in.offline) {
            label(tr("Target", "Цель"));
            btn(x0, y, 86, 22, tr("Focus it", "Фокус"), Act::Companion, 18, Style::Primary, Font::Small);
            btn(x0 + 88, y, 92, 22, tr("Leave it (CC)", "Не трогать"), Act::Companion, 19, Style::Normal, Font::Small);
            btn(x0 + 182, y, 86, 22, tr("Clear both", "Сбросить"), Act::Companion, 13, Style::Danger, Font::Small);
            y += 25;
            help.push_back(tr("Single player marks your current target: Focus = they kill it first, CC = they leave it alone.",
                              "Одиночная игра: метка на вашу цель. Фокус - её первой, CC - не трогать."));
            showOfflineSettings = false;
        } else {
            const int w = (kTouchW - x0 - 2) / 8;
            label(tr("Focus", "Фокус"));
            for (int i = 0; i < 8; ++i) btn(x0 + i * w, y, w - 1, 22, tr(kCompMarkShort[i], kCompMarkShortRu[i]), Act::CompMark, i, i == 7 ? Style::Primary : Style::Normal, Font::Small);
            y += 25;
            label(tr("CC", "Контр."));
            for (int i = 0; i < 8; ++i) btn(x0 + i * w, y, w - 1, 22, tr(kCompMarkShort[i], kCompMarkShortRu[i]), Act::CompMark, 8 + i, i == 4 ? Style::Primary : Style::Normal, Font::Small);
            y += 25;
            label(tr("Clear", "Сброс"));
            btn(x0, y, 86, 22, tr("Focus", "Фокус"), Act::Companion, 16, Style::Normal, Font::Small);
            btn(x0 + 88, y, 86, 22, tr("CC", "Контр."), Act::Companion, 17, Style::Normal, Font::Small);
            btn(x0 + 176, y, 92, 22, tr("Both", "Оба"), Act::Companion, 13, Style::Danger, Font::Small);
            y += 25;
        }
        label(tr("Party", "Группа"));
        btn(x0, y, 86, 22, tr("AoE on/off", "АоЕ вкл/выкл"), Act::Companion, 12, Style::Normal, Font::Small);
        btn(x0 + 88, y, 86, 22, tr("AoE now", "АоЕ сейчас"), Act::Companion, 20, Style::Normal, Font::Small);
        btn(x0 + 176, y, 92, 22, tr("Use target", "Исп. цель"), Act::Companion, 15, Style::Normal, Font::Small);
        y += 25;
        if (showOfflineSettings) {   // single-player settings
            // WoWVita: durability (gear wears on death and in combat, repairs cost money) - right away
            w3n::offline::realmEnsureLoaded();
            const bool du = w3n::offline::g_durability;
            btn(2, y, 150, 20, du ? tr("Durability: on", "Прочность: вкл") : tr("Durability: off", "Прочность: выкл"),
                Act::Durability, 0, du ? Style::ToggleOn : Style::Toggle, Font::Small);
            list_.textFit(156, y + 4, tr("(gear wears, repairs cost)", "(износ, ремонт)"), kTouchW - 160, kGrey, false, Font::Small);
            y += 23;
        }
    }
    if (!companionSent_.empty()) help.push_back(std::string(tr("Sent: ", "Отправлено: ")) + companionSent_);
    for (const std::string& h : help)
        for (const std::string& l : HudList::wrap(h, kTouchW - 8, Font::Small)) {
            if (y > kTabY - 12) break;
            list_.text(4, y, l, kGrey, false, Font::Small);
            y += HudList::lineHeight(Font::Small);
        }
}

void GameUi::drawCompanionGear(w3n::GameSession& g, const Input& in) {
    if (!in.offline) {
        list_.text(8, kTop + 32, tr("Gear management is available in single player.", "Управление снаряжением доступно в одиночной игре."),
                   kGrey, true, Font::Small);
        return;
    }
    const bool roomy = companionEnlarged(in.offline) && !compGiveOpen_;
    // Social sub-tabs occupy kTop+2 through kTop+20 in both sizes.
    const int rowY = kTop + 22;
    if (g.party.members.empty()) {
        list_.text(8, rowY + 8, tr("No active companions.", "Нет активных спутников."), kGrey, true, Font::Normal);
        return;
    }
    const int n = std::min(4, (int)g.party.members.size());
    int current = 0;
    for (int i = 0; i < n; ++i) if (g.party.members[(size_t)i].guid == compGearGuid_) current = i;
    if (compGearGuid_ != g.party.members[(size_t)current].guid) {
        compGearGuid_ = g.party.members[(size_t)current].guid;
        g.requestCompanionGear(compGearGuid_, in.nowMs);
    }
    // the switcher: < portrait  Name - Lv. N Class >
    btn(2, rowY, 24, 16, "<", Act::CompGearMember, (current + n - 1) % n, Style::Normal, Font::Small).guid =
        g.party.members[(size_t)((current + n - 1) % n)].guid;   // the companion it switches to, not the row
    btn(kTouchW - 26, rowY, 24, 16, ">", Act::CompGearMember, (current + 1) % n, Style::Normal, Font::Small).guid =
        g.party.members[(size_t)((current + 1) % n)].guid;
    if (g.companionGear.guid != compGearGuid_) {
        list_.textCentered(kTouchW / 2, rowY + 3, g.party.members[(size_t)current].name, kGold, true, Font::Small);
        list_.text(8, rowY + 40, tr("Loading companion gear...", "Загрузка снаряжения..."), kGrey, true, Font::Small);
        return;
    }
    const w3n::CompanionGearView& gear = g.companionGear;
    list_.rect(30, rowY, 16, 16, kRowAlt);
    list_.outline(30, rowY, 16, 16, kFrameDim);
    {
        char title[96];
        snprintf(title, sizeof title, "%s - %s %u %s", gear.name.c_str(), tr("Lv.", "Ур."), (unsigned)gear.level, className(gear.cls));
        list_.textFit(50, rowY + 3, title, kTouchW - 80, kGold, true, Font::Small);
    }
    if (compGiveOpen_) { drawGiveItems(g, in); return; }
    // Equipment | Inventory
    btn(60, rowY + 18, 98, 15, tr("EQUIPMENT", "СНАРЯЖЕНИЕ"), Act::CompGearTab, 0, compGearView_ == 0 ? Style::Primary : Style::Normal, Font::Small);
    btn(162, rowY + 18, 98, 15, tr("INVENTORY", "ИНВЕНТАРЬ"), Act::CompGearTab, 1, compGearView_ == 1 ? Style::Primary : Style::Normal, Font::Small);
    const int top = rowY + 36;
    const int paneH = kTabY - top - 24;   // 58..: the two panes
    list_.rect(2, top, 150, paneH, kRow);
    list_.rect(154, top, 164, paneH, kRow);
    if (gear.status) {
        list_.text(158, top + 2, gear.status == 2 ? tr("Your bags are full.", "Сумки заполнены.") :
                   gear.status == 3 ? tr("That isn't yours.", "Это не ваше.") :
                   gear.status == 4 ? tr("Its bag is full.", "Сумка полна.") :
                   tr("That equipment action is unavailable.", "Действие со снаряжением недоступно."), kRed, true, Font::Small);
    }

    // the item the right pane is about: -1 none; a pack item (bag << 8 | slot) or a companion bag index
    struct Cand { uint32_t entry; uint32_t count; int arg; bool inBag; bool heirloom = false; };
    std::vector<Cand> cands;
    const int sel = compGearSlot_;
    const std::vector<w3n::InvItem> pack = g.inventory();
    if (compGearView_ == 0) {
        if (sel >= 0) {
            for (const w3n::InvItem& it : pack) {
                const w3n::ItemInfo* ii = it.equipped() || it.isBagSlot() ? nullptr : g.itemInfo(it.entry);
                if (ii && (gearcalc::slotMask(ii->inventoryType) & (1u << sel))) cands.push_back({it.entry, it.count, (it.bag << 8) | it.slot, false});
            }
            for (size_t i = 0; i < gear.bag.size(); ++i) {
                const w3n::ItemInfo* ii = g.itemInfo(gear.bag[i].first);
                if (ii && (gearcalc::slotMask(ii->inventoryType) & (1u << sel))) cands.push_back({gear.bag[i].first, gear.bag[i].second, (int)i, true});
            }
        }
        if (sel >= 0) for (size_t i = 0; i < gear.heirloomReserve.size(); ++i) {
            const uint32_t e = gear.heirloomReserve[i];
            const auto* ii = g.itemInfo(e);
            if (ii && (gearcalc::slotMask(ii->inventoryType) & (1u << sel))) cands.push_back({e, 1, (int)i, false, true});
        }
    } else {
        for (size_t i = 0; i < gear.bag.size(); ++i) cands.push_back({gear.bag[i].first, gear.bag[i].second, (int)i, true});
    }
    auto statLine = [&](const w3n::ItemInfo* ii) {
        std::string s;
        if (!ii) return s;
        if (ii->armor) s += std::to_string(ii->armor) + " " + tr("Armor", "Брон.");
        static const char* kStat[] = {"", "", "", "Agi", "Str", "Int", "Spi", "Sta"};
        for (int k = 0; k < 10; ++k)
            if (ii->statValue[k] > 0 && ii->statType[k] >= 3 && ii->statType[k] <= 7) {
                if (!s.empty()) s += " | ";
                s += "+" + std::to_string(ii->statValue[k]) + " " + kStat[ii->statType[k]];
            }
        if (ii->delayMs && ii->dmgMax > 0) {
            char b[32]; snprintf(b, sizeof b, "%.1f dps", (ii->dmgMin + ii->dmgMax) * 0.5f / ((float)ii->delayMs / 1000.0f));
            if (!s.empty()) s += " | ";
            s += b;
        }
        return s;
    };
    // selection: a row of the list
    const int selRow = std::max(-1, std::min(compGearSel_, (int)cands.size() - 1));
    const Cand* pick = selRow >= 0 ? &cands[(size_t)selRow] : nullptr;
    compPickArg_ = pick ? pick->arg : -1; compPickInBag_ = pick && pick->inBag; compPickHeirloom_ = pick && pick->heirloom;
    const std::string myName = gear.name;

    if (compGearView_ == 0) {
        // EQUIPPED: three rows of seven
        static const int grid[3][7] = {{0, 1, 2, 14, 4, 3, 18}, {8, 9, 5, 6, 7, 10, 11}, {12, 13, 15, 16, 17, -1, -1}};
        list_.text(5, top + 2, tr("EQUIPPED", "НАДЕТО"), kGrey, true, Font::Small);
        const int cs = 19, step = 21;
        const int rowStep = roomy ? 22 : 21;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 7; ++col) {
                const int sl = grid[row][col];
                if (sl < 0) continue;
                const int x = 4 + col * step, y = top + 14 + row * rowStep;
                const uint32_t entry = gear.equipment[(size_t)sl];
                if (entry) {
                    const w3n::ItemInfo* info = g.itemInfo(entry);
                    iconBox(x, y, cs, itemIcon(g, entry), g.itemName(entry),
                            (gear.heirloomMask & (1u << sl)) ? hudRgba(0, 220, 200) : qualityColor(info ? info->quality : 1));
                } else {
                    ui::Image bg = assets().namedIcon(("slot_" + std::to_string(sl)).c_str());
                    if (bg.ok()) list_.image(x, y, cs, cs, bg, hudRgba(150, 150, 150));
                    else list_.rect(x, y, cs, cs, kRowAlt);
                    list_.outline(x, y, cs, cs, kFrameDim);
                }
                if (sl == compGearSlot_) list_.outline(x - 1, y - 1, cs + 2, cs + 2, kGold);
                if (gear.lockedSlots & (1u << sl)) list_.text(x + 1, y + 1, "*", kGold, false, Font::Small);
                Button& hit = region(x, y, cs, cs, Act::CompGearSlot, sl);
                hit.infoKind = (gear.heirloomMask & (1u << sl)) ? 6 : 1; hit.infoId = entry;
                hit.guid = stampId(gear.guid, (uint64_t)(sl + 1), entry);   // this companion's slot, wearing this
            }
        // totals
        uint32_t armor = 0; int st[8] = {0};
        for (uint32_t e : gear.equipment) if (const w3n::ItemInfo* ii = e ? g.itemInfo(e) : nullptr) {
            armor += ii->armor;
            for (int k = 0; k < 10; ++k) if (ii->statType[k] >= 3 && ii->statType[k] <= 7) st[ii->statType[k]] += ii->statValue[k];
        }
        char tot[96];
        snprintf(tot, sizeof tot, "%s %u  %s %d  %s %d", tr("Armor", "Брон."), (unsigned)armor, tr("Str", "Сил"), st[4], tr("Sta", "Вын"), st[7]);
        list_.textFit(5, top + 79, tot, 146, kText, true, Font::Small);

        // AVAILABLE - <slot>
        std::string head = tr("AVAILABLE", "ДОСТУПНО");
        if (sel >= 0) head += std::string(" - ") + trText(w3n::equipSlotName((uint8_t)sel));
        list_.textFit(158, top + 2, head, 156, kGrey, true, Font::Small);
        if (sel < 0) list_.text(158, top + 16, tr("Tap a slot.", "Выберите слот."), kGrey, true, Font::Small);
        else if (cands.empty()) list_.text(158, top + 16, tr("Nothing to wear here.", "Нечего надеть."), kGrey, true, Font::Small);
    } else {
        // the bag
        list_.text(5, top + 2, tr("Pouch", "Сумка"), kText, true, Font::Small);
        list_.textRight(150, top + 2, std::to_string(gear.bag.size()) + " / " + std::to_string((int)gear.bagCap), kGrey, true, Font::Small);
        btn(84, top + 14, 64, 14, tr("Change Bag", "Сменить"), Act::CompGearGive, 1, Style::Normal, Font::Small).guid = gear.guid;
        const int cols = 6, cell = 22, stepX = 24, perPage = 12;
        const int bagRowStep = roomy ? 26 : 25;
        const int pageY = top + paneH - 12;
        const int pages = std::max(1, ((int)gear.bagCap + perPage - 1) / perPage);
        compGearScroll_ = std::max(0, std::min(compGearScroll_, pages - 1));
        for (int k = 0; k < perPage; ++k) {
            const int idx = compGearScroll_ * perPage + k;
            if (idx >= (int)gear.bagCap) break;
            const int x = 4 + (k % cols) * stepX, y = top + 30 + (k / cols) * bagRowStep;
            if (idx < (int)gear.bag.size()) {
                const uint32_t e = gear.bag[(size_t)idx].first;
                const w3n::ItemInfo* info = g.itemInfo(e);
                iconBox(x, y, cell, itemIcon(g, e), g.itemName(e), qualityColor(info ? info->quality : 1));
                if (gear.bag[(size_t)idx].second > 1) list_.textRight(x + cell - 1, y + cell - 10, std::to_string(gear.bag[(size_t)idx].second), kWhite, true, Font::Small);
                if (idx == compGearSel_) list_.outline(x - 1, y - 1, cell + 2, cell + 2, kGold);
                Button& hit = region(x, y, cell, cell, Act::CompGearItem, idx);
                hit.infoKind = 5; hit.infoId = e; hit.guid = gear.guid;
                if ((size_t)idx < gear.bagDetails.size()) {
                    const auto& it = gear.bagDetails[(size_t)idx];
                    if (it.maxDurability && it.durability * 4 < it.maxDurability)
                        list_.text(x + 2, y + 1, "!", kRed, true, Font::Small);
                }
            } else {
                list_.rect(x, y, cell, cell, kRowAlt);
                list_.outline(x, y, cell, cell, kFrameDim);
            }
        }
        if (pages > 1) {
            btn(4, pageY, 22, 11, "<", Act::CompGearScroll, -1, compGearScroll_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
            btn(126, pageY, 22, 11, ">", Act::CompGearScroll, 1, compGearScroll_ + 1 < pages ? Style::Normal : Style::Disabled, Font::Small);
            list_.textCentered(76, pageY + 1, std::to_string(compGearScroll_ + 1) + " / " + std::to_string(pages), kGrey, true, Font::Small);
        }
        list_.text(158, top + 2, tr("SELECTED ITEM", "ВЫБРАНО"), kGrey, true, Font::Small);
        if (!pick) list_.text(158, top + 16, tr("Tap an item.", "Выберите предмет."), kGrey, true, Font::Small);
    }

    // the right pane: the list of candidates (Equipment) or the tooltip (Inventory), and the comparison
    auto compare = [&](const Cand& c, int y) {
        const w3n::ItemInfo* ii = g.itemInfo(c.entry);
        if (!ii) return;
        int slotOut = -1;
        const int pct = gearcalc::improvement(g, gear, c.entry, &slotOut);
        const int bad = gearcalc::suitable(*ii, gear.cls, gear.level);
        if (bad == 1) { list_.textFit(158, y, std::string(tr("Cannot be used by ", "Не подходит: ")) + myName, 156, kRed, true, Font::Small); return; }
        if (bad == 2) { list_.textFit(158, y, std::string(tr("Requires level ", "Требуется уровень ")) + std::to_string(ii->requiredLevel), 156, kRed, true, Font::Small); return; }
        const w3n::ItemInfo* cur = slotOut >= 0 && gear.equipment[(size_t)slotOut] ? g.itemInfo(gear.equipment[(size_t)slotOut]) : nullptr;
        const int dArmor = (int)ii->armor - (int)(cur ? cur->armor : 0);
        if (dArmor && y + 10 <= top + paneH - 12) { char b[48]; snprintf(b, sizeof b, "%+d %s", dArmor, tr("Armor", "Брон.")); list_.text(158, y, b, dArmor > 0 ? kGreen : kRed, true, Font::Small); y += 10; }
        static const char* kStat[] = {"", "", "", "Agi", "Str", "Int", "Spi", "Sta"};
        for (int t = 3; t <= 7 && y + 10 <= top + paneH - 12; ++t) {
            int a = 0, b2 = 0;
            for (int k = 0; k < 10; ++k) { if (ii->statType[k] == t) a += ii->statValue[k]; if (cur && cur->statType[k] == t) b2 += cur->statValue[k]; }
            if (a == b2) continue;
            char b[48]; snprintf(b, sizeof b, "%+d %s", a - b2, kStat[t]);
            list_.text(158, y, b, a > b2 ? kGreen : kRed, true, Font::Small); y += 10;
        }
        char line[64];
        snprintf(line, sizeof line, "%s %+d%%", tr("Estimated improvement:", "Улучшение:"), pct);
        list_.textFit(158, top + paneH - 12, line, 158, pct > 0 ? kGreen : kGrey, true, Font::Small);
    };

    if (compGearView_ == 0 && sel >= 0 && !cands.empty()) {
        const int rows = 2, perPage = rows;
        const int pages = std::max(1, ((int)cands.size() + perPage - 1) / perPage);
        compGearScroll_ = std::max(0, std::min(compGearScroll_, pages - 1));
        for (int k = 0; k < perPage; ++k) {
            const int idx = compGearScroll_ * perPage + k;
            if (idx >= (int)cands.size()) break;
            const Cand& c = cands[(size_t)idx];
            const int y = top + 14 + k * 21;
            const w3n::ItemInfo* info = g.itemInfo(c.entry);
            list_.rect(156, y, 160, 19, idx == selRow ? kRowAlt : kRow);
            iconBox(157, y, 19, itemIcon(g, c.entry), g.itemName(c.entry), qualityColor(info ? info->quality : 1));
            list_.textFit(180, y + 1, g.itemName(c.entry) + (c.heirloom ? "  (heirloom)" : c.inBag ? "  (bag)" : ""), 134, qualityColor(info ? info->quality : 1), true, Font::Small);
            list_.textFit(180, y + 10, statLine(info), 134, kGrey, true, Font::Small);
            if (idx == selRow) list_.outline(156, y, 160, 19, kGold);
            Button& hit = region(156, y, 160, 19, Act::CompGearItem, idx);
            hit.infoKind = c.heirloom ? 6 : 1; hit.infoId = c.entry;
            hit.guid = stampId(gear.guid, c.entry, (uint64_t)(c.arg + 1), (c.inBag ? 1 : 0) | (c.heirloom ? 2 : 0));
        }
        if (pages > 1) {
            btn(158, top + 57, 22, 11, "<", Act::CompGearScroll, -1, compGearScroll_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
            btn(292, top + 57, 22, 11, ">", Act::CompGearScroll, 1, compGearScroll_ + 1 < pages ? Style::Normal : Style::Disabled, Font::Small);
            list_.textCentered(236, top + 58, std::to_string(compGearScroll_ + 1) + " / " + std::to_string(pages), kGrey, true, Font::Small);
        }
        if (pick) {
            list_.rect(156, top + 69, 160, 1, kFrameDim);
            if (!roomy) list_.textFit(158, top + 71, g.itemName(pick->entry), 156, kGold, true, Font::Small);
            if (roomy) {
                // Keep the comparison within its own two-line area, above the action bar.
                list_.textFit(158, top + 70, statLine(g.itemInfo(pick->entry)), 156, kText, true, Font::Small);
                const int pct = gearcalc::improvement(g, gear, pick->entry);
                const auto* ii = g.itemInfo(pick->entry);
                const int bad = ii ? gearcalc::suitable(*ii, gear.cls, gear.level) : 0;
                std::string summary = bad == 1 ? tr("Cannot equip", "Не подходит") : bad == 2 ? tr("Level too low", "Низкий уровень") : std::string(tr("Estimated improvement: ", "Улучшение: ")) + (pct > 0 ? "+" : "") + std::to_string(pct) + "%";
                list_.textFit(158, top + paneH - 12, summary, 156, bad ? kRed : pct > 0 ? kGreen : kGrey, true, Font::Small);
            } else {
                const auto* ii = g.itemInfo(pick->entry);
                const int bad = ii ? gearcalc::suitable(*ii, gear.cls, gear.level) : 0;
                const int pct = gearcalc::improvement(g, gear, pick->entry);
                const std::string summary = bad == 1 ? tr("Cannot equip", "Не подходит") : bad == 2 ? tr("Level too low", "Низкий уровень") : std::string(tr("Estimated improvement: ", "Улучшение: ")) + (pct > 0 ? "+" : "") + std::to_string(pct) + "%";
                list_.textFit(158, top + paneH - 12, summary, 156, bad ? kRed : pct > 0 ? kGreen : kGrey, true, Font::Small);
            }
        }
    } else if (compGearView_ == 1 && pick) {
        const w3n::ItemInfo* ii = g.itemInfo(pick->entry);
        list_.textFit(158, top + 14, g.itemName(pick->entry), 156, qualityColor(ii ? ii->quality : 1), true, Font::Small);
        if (ii) {
            list_.textFit(158, top + 24, trText(w3n::inventoryTypeName(ii->inventoryType)) + (ii->cls == 4 ? std::string("  ") + trText(w3n::itemSubclassName(ii->cls, ii->subclass)) : std::string()), 156, kGrey, true, Font::Small);
            list_.textFit(158, top + 34, statLine(ii), 156, kText, true, Font::Small);
            if (ii->requiredLevel) list_.text(158, top + 44, std::string(tr("Requires level ", "Требуется уровень ")) + std::to_string(ii->requiredLevel), kGrey, true, Font::Small);
            if (ii->equippable()) {
                list_.text(158, top + 56, tr("Compared to equipped item:", "По сравнению с надетым:"), kGrey, true, Font::Small);
                compare(*pick, top + 66);
            }
        }
    }

    // the action row: every button stamped with the companion and the exact
    // slot / pick it acts on, so a queued press drops instead of equipping,
    // taking or locking whatever a redraw put in its place
    const int by = top + paneH + 4;
    const uint64_t pickStamp = pick ? stampId(gear.guid, pick->entry, (uint64_t)(pick->arg + 1),
                                              (pick->inBag ? 1 : 0) | (pick->heirloom ? 2 : 0) |
                                                  ((uint64_t)(compGearSlot_ + 1) << 8))
                                    : stampId(gear.guid, 0);
    if (compGearView_ == 0) {
        btn(2, by, 76, 20, gear.autoGear ? tr("AutoGear [ON]", "Автоэкип [ВКЛ]") : tr("AutoGear [OFF]", "Автоэкип [ВЫКЛ]"), Act::CompGearAuto, 0,
            gear.autoGear ? Style::Primary : Style::Normal, Font::Small).guid = stampId(gear.guid, gear.autoGear ? 1 : 0);
        const bool canLock = compGearSlot_ >= 0 && compGearSlot_ < 19;
        const bool canUnequip = canLock && gear.equipment[(size_t)compGearSlot_];
        btn(80, by, 76, 20, canLock && (gear.lockedSlots & (1u << compGearSlot_)) ? tr("Unlock Slot", "Открыть слот") : tr("Lock Slot", "Закрыть слот"),
            Act::CompGearLock, 0, canLock ? Style::Normal : Style::Disabled, Font::Small).guid =
            stampId(gear.guid, (uint64_t)(compGearSlot_ + 1), canLock && (gear.lockedSlots & (1u << compGearSlot_)) ? 1 : 0);
        btn(158, by, 76, 20, tr("Unequip", "Снять"), Act::CompGearTake, 0, canUnequip ? Style::Normal : Style::Disabled, Font::Small).guid =
            stampId(gear.guid, (uint64_t)(compGearSlot_ + 1), canUnequip ? gear.equipment[(size_t)compGearSlot_] : 0);
        btn(236, by, 82, 20, tr("Equip Item", "Надеть"), Act::CompGearEquip, 0, pick ? Style::Primary : Style::Disabled, Font::Small).guid = pickStamp;
    } else {
        btn(2, by, 90, 20, tr("Give Items", "Отдать"), Act::CompGearGive, 0, Style::Normal, Font::Small).guid = gear.guid;
        btn(96, by, 106, 20, tr("Take Item", "Забрать"), Act::CompGearTake, 0, pick ? Style::Normal : Style::Disabled, Font::Small).guid = pickStamp;
        btn(206, by, 112, 20, tr("Equip Item", "Надеть"), Act::CompGearEquip, 0, pick ? Style::Primary : Style::Disabled, Font::Small).guid = pickStamp;
    }
}

// The Give Items window: your backpack in a grid, what the selected item is worth to this companion, a quantity, Transfer.
void GameUi::drawGiveItems(w3n::GameSession& g, const Input& in) {
    const w3n::CompanionGearView& gear = g.companionGear;
    const bool roomy = companionEnlarged(in.offline);
    const int top = kTop + 22 + 18;
    const int paneH = kTabY - top - 24;
    const int pageY = top + paneH - 12;
    const int qtyY = top + paneH - 22;
    list_.rect(2, top, 316, paneH, kRow);
    list_.textFit(6, top + 3, std::string(compChangeBag_ ? tr("CHANGE BAG: ", "СМЕНИТЬ: ") : tr("GIVE ITEMS TO ", "ОТДАТЬ: ")) + gear.name, 148, kGold, true, Font::Small);
    btn(kTouchW - 28, top + 1, 24, 14, "X", Act::CompGiveClose, 0, Style::Normal, Font::Small);
    std::vector<w3n::InvItem> items;
    for (const w3n::InvItem& it : g.inventory()) if (!it.equipped() && !it.isBagSlot()) {
        const auto* ii = g.itemInfo(it.entry);
        if (!compChangeBag_ || (ii && ii->containerSlots && ii->cls == 1 && ii->subclass == 0)) items.push_back(it);
    }
    const int cols = 6, cell = 22, stepX = 25, stepY = roomy ? 26 : 24, rows = 3, perPage = cols * rows;
    const int pages = std::max(1, ((int)items.size() + perPage - 1) / perPage);
    compGivePage_ = std::max(0, std::min(compGivePage_, pages - 1));
    for (int k = 0; k < perPage; ++k) {
        const int x = 6 + (k % cols) * stepX, y = top + 17 + (k / cols) * stepY;
        const int idx = compGivePage_ * perPage + k;
        if (idx < (int)items.size()) {
            const w3n::InvItem& it = items[(size_t)idx];
            const w3n::ItemInfo* info = g.itemInfo(it.entry);
            iconBox(x, y, cell, itemIcon(g, it.entry), g.itemName(it.entry), qualityColor(info ? info->quality : 1));
            if (it.count > 1) list_.textRight(x + cell - 1, y + cell - 10, std::to_string(it.count), kWhite, true, Font::Small);
            const int arg = (it.bag << 8) | it.slot;
            if (arg == compGiveSel_) list_.outline(x - 1, y - 1, cell + 2, cell + 2, kGold);
            Button& hit = region(x, y, cell, cell, Act::CompGiveItem, arg);
            hit.infoKind = 1; hit.infoId = it.entry;
        } else {
            list_.rect(x, y, cell, cell, kRowAlt);
            list_.outline(x, y, cell, cell, kFrameDim);
        }
    }
    btn(4, pageY, 22, 11, "<", Act::CompGivePage, -1, compGivePage_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
    btn(126, pageY, 22, 11, ">", Act::CompGivePage, 1, compGivePage_ + 1 < pages ? Style::Normal : Style::Disabled, Font::Small);
    list_.textCentered(76, pageY + 1, std::to_string(compGivePage_ + 1) + " / " + std::to_string(pages), kGrey, true, Font::Small);

    const w3n::InvItem* sel = nullptr;
    for (const w3n::InvItem& it : items) if (((it.bag << 8) | it.slot) == compGiveSel_) sel = &it;
    list_.textFit(160, top + 3, tr("SELECTED ITEM", "ВЫБРАНО"), 128, kGrey, true, Font::Small);
    if (sel) {
        const w3n::ItemInfo* ii = g.itemInfo(sel->entry);
        list_.textFit(160, top + 16, g.itemName(sel->entry), 156, qualityColor(ii ? ii->quality : 1), true, Font::Small);
        if (compChangeBag_ && ii) {
            const unsigned capacity = std::min<unsigned>(20, ii->containerSlots);
            list_.textFit(160, top + 28, "Capacity: " + std::to_string(gear.bagCap) + " -> " + std::to_string(capacity), 156, kText, true, Font::Small);
            list_.textFit(160, top + 40, gear.bag.size() > capacity ? "Remove items first" : "Old bag returned to you", 156, gear.bag.size() > capacity ? kRed : kGreen, true, Font::Small);
        } else if (ii && ii->equippable()) {
            const int bad = gearcalc::suitable(*ii, gear.cls, gear.level);
            if (!bad) {
                list_.textFit(160, top + 28, std::string(tr("Suitable for ", "Подходит: ")) + gear.name, 156, kGreen, true, Font::Small);
                const int pct = gearcalc::improvement(g, gear, sel->entry);
                char b[48]; snprintf(b, sizeof b, "%s %+d%%", tr("Estimated improvement:", "Улучшение:"), pct);
                list_.textFit(160, top + 38, b, 156, pct > 0 ? kGreen : kGrey, true, Font::Small);
            } else list_.textFit(160, top + 28, bad == 2 ? tr("Level too low", "Уровень мал") : tr("Cannot be used", "Не подходит"), 156, kRed, true, Font::Small);
        }
        const int have = (int)sel->count;
        compGiveQty_ = std::max(1, std::min(compGiveQty_, have));
        char cap[48]; snprintf(cap, sizeof cap, "%s %u / %u", tr("Companion inventory", "Сумка"), (unsigned)gear.bag.size(), (unsigned)gear.bagCap);
        list_.textFit(160, top + 70, cap, 156, kGrey, true, Font::Small);
        if (!compChangeBag_) {
        list_.text(160, qtyY + 4, tr("Quantity:", "Кол-во:"), kText, true, Font::Small);
        btn(226, qtyY, 20, 16, "-", Act::CompGiveQty, -1, compGiveQty_ > 1 ? Style::Normal : Style::Disabled, Font::Small);
        list_.textCentered(262, qtyY + 4, std::to_string(compGiveQty_), kText, true, Font::Small);
        btn(278, qtyY, 20, 16, "+", Act::CompGiveQty, 1, compGiveQty_ < have ? Style::Normal : Style::Disabled, Font::Small);
        }
    } else list_.text(160, top + 16, tr("Tap an item.", "Выберите предмет."), kGrey, true, Font::Small);
    btn(2, top + paneH + 4, 150, 20, tr("Cancel", "Отмена"), Act::CompGiveClose, 0, Style::Normal, Font::Small);
    const auto* selectedInfo = sel ? g.itemInfo(sel->entry) : nullptr;
    const bool canTransfer = sel && (!compChangeBag_ || (selectedInfo && gear.bag.size() <= std::min<unsigned>(20, selectedInfo->containerSlots)));
    btn(166, top + paneH + 4, 152, 20, compChangeBag_ ? tr("Change Bag", "Сменить") : tr("Transfer Item", "Передать"), Act::CompGiveGo, 0, canTransfer ? Style::Primary : Style::Disabled, Font::Small).guid =
        sel ? stampId(gear.guid, sel->guid, (uint64_t)compGiveQty_, compChangeBag_ ? 1 : 0) : stampId(gear.guid, 0);
        // this companion, this stack, this many: a queued Transfer drops if any moved
}


// ------------------------------------------------------------------ Transmog: standalone wardrobe
// Pick who to dress (you or a companion), a slot, and one of the appearances unlocked on this character. Online
// transmog is local-only and free; single-player uses the server-side outfit prices. No gear or stats change.
void GameUi::drawWardrobe(w3n::GameSession& g, const Input& in) {
    const w3n::WardrobeView& wv = g.wardrobe;
    if (!wv.loaded) {
        list_.text(8, kTop + 56, tr("Loading wardrobe...", "Загрузка гардероба..."), kGrey, true, Font::Small);
        return;
    }
    int y = kTop + 2;
    // Cycle all eligible characters; the existing LookTarget action takes an absolute index.
    {
        const int n = (int)wv.targets.size();
        int selected = 0;
        for (int i = 0; i < n; ++i)
            if (wv.targets[(size_t)i].guid == lookTarget_) selected = i;
        if (n) {
            const auto& target = wv.targets[(size_t)selected];
            if (lookTarget_ != target.guid) { lookTarget_ = target.guid; lookDraft_ = target.look; lookPage_ = 0; }
        } else { lookTarget_ = 0; lookDraft_.fill(0); }
        const int arrow = 30;
        btn(2, y, arrow, 18, "<", Act::LookTarget, n ? (selected + n - 1) % n : 0,
            n > 1 ? Style::Normal : Style::Disabled, Font::Small);
        btn(kTouchW - arrow - 2, y, arrow, 18, ">", Act::LookTarget, n ? (selected + 1) % n : 0,
            n > 1 ? Style::Normal : Style::Disabled, Font::Small);
        list_.rect(36, y, kTouchW - 72, 18, kRowAlt);
        list_.outline(36, y, kTouchW - 72, 18, kFrameDim);
        const std::string name = n ? wv.targets[(size_t)selected].name : tr("No character", "Нет персонажа");
        list_.textCentered(kTouchW / 2, y + 3, HudList::fit(name, kTouchW - 80), kGold, false, Font::Small);
        y += 20;
    }
    // presets
    {
        const int bw = (kTouchW - 4) / 10;
        for (int i = 0; i < 10; ++i) {
            char b[4]; snprintf(b, sizeof b, "%d", i + 1);
            btn(2 + i * bw, y, bw - 2, 18, b, Act::LookPreset, i,
                lookPreset_ == i ? Style::ToggleOn : (wv.used & (1u << i)) ? Style::Normal : Style::Toggle, Font::Small);
        }
        y += 20;
    }
    // the slots of the outfit being built
    static const char* slotName[19] = {"Head","Neck","Shldr","Shirt","Chest","Waist","Legs","Feet","Wrist","Hands",
                                       "Ring","Ring","Trink","Trink","Back","Main","Off","Ranged","Tabard"};
    static const int slots[] = {0,2,14,4,3,18,8,9,5,6,7,15,16,17};
    const int gridY = y + 13, cs = 23, step = 25;
    list_.text(4, y, "Equipment slots", kGold, false, Font::Small);
    for (int k = 0; k < 14; ++k) {
        const int sl = slots[k], x = 4 + (k % 5)*step, yy = gridY + (k / 5)*step;
        const uint32_t e = lookDraft_[sl];
        if (e) iconBox(x, yy, cs, itemIcon(g,e), g.itemName(e), kFrameDim);
        else {
            auto bg = assets().namedIcon(("slot_" + std::to_string(sl)).c_str());
            if (bg.ok()) list_.image(x, yy, cs, cs, bg, hudRgba(150,150,150));
            else list_.rect(x, yy, cs, cs, kRowAlt);
        }
        list_.outline(x-1, yy-1, cs+2, cs+2, sl == lookSlot_ ? kGold : kFrameDim);
        region(x, yy, cs, cs, Act::LookSlot, sl);
    }
    // what the chosen slot can show
    std::vector<uint32_t> fit;
    for (uint32_t e : wv.items) {
        const w3n::ItemInfo* it = g.itemInfo(e);
        if (!it) continue;
        const uint32_t inv = it->inventoryType;
        bool ok = false;
        switch (lookSlot_) {
            case 0: ok = inv == 1; break;       case 2: ok = inv == 3; break;      case 3: ok = inv == 4; break;
            case 4: ok = inv == 5 || inv == 20; break;                           case 5: ok = inv == 6; break;
            case 6: ok = inv == 7; break;       case 7: ok = inv == 8; break;      case 8: ok = inv == 9; break;
            case 9: ok = inv == 10; break;      case 14: ok = inv == 16; break;    case 18: ok = inv == 19; break;
            case 15: ok = inv == 13 || inv == 17 || inv == 21; break;
            case 16: ok = inv == 13 || inv == 14 || inv == 22 || inv == 23; break;
            case 17: ok = inv == 15 || inv == 25 || inv == 26; break;
            default: break;
        }
        if (ok) fit.push_back(e);
    }
    const int rx = 136, rw = kTouchW - rx - 4, cell = 23, pitch = 25;
    const int cols = std::max(1, rw / pitch), perPage = cols * 2;
    const int pages = std::max(1, ((int)fit.size() + perPage - 1) / perPage);
    lookPage_ = std::max(0, std::min(lookPage_, pages - 1));
    list_.textFit(rx, y, std::string(slotName[lookSlot_]) + " appearances", rw, kGold, false, Font::Small);
    for (int k = 0; k < perPage; ++k) {
        const int i = lookPage_ * perPage + k, x = rx + (k % cols) * pitch, yy = gridY + (k / cols) * pitch;
        if (i >= (int)fit.size()) { list_.rect(x, yy, cell, cell, kRowAlt); continue; }
        const uint32_t e = fit[i];
        iconBox(x, yy, cell, itemIcon(g,e), g.itemName(e), kFrameDim);
        if (lookDraft_[lookSlot_] == e) list_.outline(x-1, yy-1, cell+2, cell+2, kGold);
        Button& b = region(x, yy, cell, cell, Act::LookPick, (int)e);
        b.infoKind = 1; b.infoId = e;
    }
    const int py = gridY + 51;
    btn(rx, py, 26, 18, "<", Act::LookPage, -1, lookPage_ > 0 ? Style::Normal : Style::Disabled, Font::Small);
    btn(rx + rw - 26, py, 26, 18, ">", Act::LookPage, 1, lookPage_+1 < pages ? Style::Normal : Style::Disabled, Font::Small);
    list_.textCentered(rx + rw / 2, py + 3, std::to_string(lookPage_+1) + "/" + std::to_string(pages), kGrey, false, Font::Small);
    btn(4, gridY + 76, 122, 16, "Use real item", Act::LookPick, 0, Style::Normal, Font::Small);
    // the actions
    const int by = kTabY - 26;
    const bool near = !in.offline || wv.nearNpc;
    const uint32_t savePrice = g.wardrobeCost(lookDraft_, true);
    const uint32_t applyPrice = g.wardrobeCost(lookDraft_, false);
    const std::string saveCost = w3n::moneyText(savePrice);
    const std::string applyCost = w3n::moneyText(applyPrice);
    // the outfit these buttons act on, folded whole: a queued Save / Apply / Clear
    // drops if the target, preset, draft or price moved under it
    uint64_t draftStamp = stampId(lookTarget_, (uint64_t)(lookPreset_ + 1), wv.used, wv.revision);
    for (uint32_t e : lookDraft_) draftStamp = stampId(draftStamp, e);
    char b[64];
    snprintf(b, sizeof b, "%s %d (%s)", tr("Save", "Сохр."), lookPreset_ + 1, saveCost.c_str());
    btn(2, by, 76, 18, b, Act::LookSave, 0, near && savePrice <= g.money() ? Style::Primary : Style::Disabled, Font::Small).guid =
        stampId(draftStamp, savePrice);
    snprintf(b, sizeof b, "%s %d (%s)", tr("Apply", "Надеть"), lookPreset_ + 1, applyCost.c_str());
    btn(80, by, 76, 18, b, Act::LookApply, 0,
        near && applyPrice <= g.money() && lookTarget_ && (wv.used & (1u << lookPreset_)) && lookDraft_ == wv.outfits[(size_t)lookPreset_]
            ? Style::Primary : Style::Disabled, Font::Small).guid = stampId(draftStamp, applyPrice, 1);
    btn(158, by, 80, 18, tr("Real gear", "Свои вещи"), Act::LookClear, 0, near ? Style::Normal : Style::Disabled, Font::Small).guid =
        stampId(lookTarget_, wv.revision, 2);
    const char* msg = !near ? tr("Speak to a Transmogrifier to save or apply.", "Нужен Трансмогрификатор.") :
                      wv.status == 1 || savePrice > g.money() || applyPrice > g.money() ? tr("Not enough gold.", "Не хватает золота.") :
                      wv.status == 3 ? tr("That outfit has a piece you have not unlocked.", "Не открытая вещь в наборе.") :
                      wv.status == 4 ? tr("That target cannot wear an outfit.", "Эта цель недоступна.") :
                      (wv.used & (1u << lookPreset_)) && lookDraft_ != wv.outfits[(size_t)lookPreset_] ? tr("Save changes before applying.", "Сохраните изменения.") : "";
    btn(240, by, kTouchW - 242, 18, "Close", Act::ClosePanel, 0, Style::Normal, Font::Small);
    list_.textFit(rx, gridY + 76, msg, rw, wv.status ? kRed : kGrey, false, Font::Small);
}
