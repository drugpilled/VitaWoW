// offline_bots.cpp — Party Director + deterministic Utility AI (teacher) + neural policy arbitration.
#include "offline_bots.hpp"
#include "offline_options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "offline_nn.hpp"

namespace w3n {
namespace offline {

namespace {

constexpr uint32_t kDecisionMs = 200;      // 5 tactical decisions per second per bot
constexpr float kPi = 3.14159265f;

const Entity* botAt(const World& w, int i) { return w.bot(i); }
// WoWVita: by role (hired companions take any slot, like on Microbot); the first of the role leads
const Entity* roleOf(const World& w, Role r) {
    for (int i = 0; i < kMaxGroup; ++i)
        if (const Entity* b = w.bot(i))
            if (b->botRole == (uint8_t)r) return b;
    return nullptr;
}
const Entity* tankOf(const World& w) { return roleOf(w, Role::Tank); }
const Entity* healerOf(const World& w) { return roleOf(w, Role::Healer); }

float dist2d(float ax, float ay, float bx, float by) {
    const float dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

int classOf(const World& w, const Entity& bot) {
    const WorldData* d = w.data();
    if (!d || bot.botIndex < 0 || bot.botIndex >= kMaxGroup) return 1;
    return w.botProfile(bot.botIndex).cls;   // WoWVita: the companion's own class (a hired one is not the pack's)
}

const SpellDef* defOf(const World& w, uint32_t id) {
    return w.data() ? w.data()->spell(id) : nullptr;
}

bool knows(const Entity& e, uint32_t id) {
    for (uint8_t i = 0; i < e.spellCount; ++i)
        if (e.spells[i] == id) return true;
    return false;
}

bool canUse(const World& w, const Entity& bot, const SpellDef& s, const Entity* target, uint32_t nowMs) {
    if (!knows(bot, s.id)) return false;
    if (w.cooldownLeft(bot, s.id, nowMs) > 0) return false;
    if (s.powerCost > (uint32_t)std::max<int32_t>(0, bot.power)) return false;
    if (target) {
        const float maxR = s.maxRange > 0 ? s.maxRange : 5.0f;
        if (dist2d(bot.x, bot.y, target->x, target->y) > maxR + target->boundingRadius) return false;
    }
    return true;
}

// The first spell of a kind this bot can use right now (skipping the Attack filler 6603).
const SpellDef* readySpell(const World& w, const Entity& bot, SpellKind kind, const Entity* target, uint32_t nowMs,
                           uint32_t skip = 6603) {
    for (uint8_t i = 0; i < bot.spellCount; ++i) {
        const uint32_t id = bot.spells[i];
        if (id == skip) continue;
        const SpellDef* s = defOf(w, id);
        if (!s || s->kind != kind || s->radius > 0.0f) continue;   // (area spells: areaSpell)
        if (canUse(w, bot, *s, target, nowMs)) return s;
    }
    return nullptr;
}

// WoWVita: Microbot's companions use their area spells on packs (".z toggle aoe" turns that off, ".z aoe" asks for it now)
int engagedAround(const World& w, const Entity& bot, float cx, float cy, float r) {
    int n = 0;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = w.byIndex(i);
        if (!e || !e->used || e->objType != 3 || !e->alive() || e->guid == w.ccGuid) continue;
        if (!e->victim && !w.hostileTowards(bot, *e)) continue;
        if (!w.canAttack(bot, *e)) continue;
        if (dist2d(cx, cy, e->x, e->y) <= r) ++n;
    }
    return n;
}

const SpellDef* areaSpell(const World& w, const Entity& bot, const Entity* target, uint32_t nowMs) {
    if (!w.companionAoe || !target) return nullptr;
    const bool asked = nowMs < w.aoeNowUntilMs;
    for (uint8_t i = 0; i < bot.spellCount; ++i) {
        const SpellDef* s = defOf(w, bot.spells[i]);
        if (!s || s->radius <= 0.0f || s->kind != SpellKind::Damage) continue;
        const bool selfCentred = s->maxRange <= 6.0f;
        const Entity& c = selfCentred ? bot : *target;
        if (!asked && engagedAround(w, bot, c.x, c.y, s->radius) < 3) continue;
        if (canUse(w, bot, *s, target, nowMs)) return s;   // (a melee-range one: the target is next to it)
    }
    return nullptr;
}

const SpellDef* mainAbility(const World& w, const Entity& bot, const Entity* target, uint32_t nowMs) {
    if (bot.botRole != (uint8_t)Role::Healer || bot.power * 100 >= (int)bot.maxPower * 55)
        if (const SpellDef* a = areaSpell(w, bot, target, nowMs)) return a;
    const SpellDef* s = readySpell(w, bot, SpellKind::Melee, target, nowMs);
    if (s) return s;
    s = readySpell(w, bot, SpellKind::Damage, target, nowMs);
    if (s && bot.botRole == (uint8_t)Role::Healer && bot.power * 100 < (int)bot.maxPower * 55) return nullptr;   // keep mana for heals
    return s;
}

const SpellDef* healSpell(const World& w, const Entity& bot, uint32_t nowMs) {
    const SpellDef* big = readySpell(w, bot, SpellKind::Heal, nullptr, nowMs);
    if (big) return big;
    return nullptr;
}

const Entity* lowestAliveAlly(const World& w, const Entity& except) {
    const Entity* best = nullptr;
    float bestF = 1.01f;
    auto consider = [&](const Entity* e) {
        if (!e || !e->alive() || e->guid == except.guid || !e->maxHp) return;
        const float f = (float)e->hp / (float)e->maxHp;
        if (f < bestF) { bestF = f; best = e; }
    };
    consider(w.player());
    for (int i = 0; i < kMaxGroup; ++i) consider(botAt(w, i));
    return best;
}

bool healerUnderAttack(const World& w) {
    const Entity* h = healerOf(w);
    if (!h || !h->alive()) return false;
    if (h->victim) return true;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = w.byIndex(i);
        if (!e || !e->used || e->objType != 3 || !e->alive()) continue;
        if (w.threatOf(*e, h->guid) > 0) return true;
    }
    return false;
}

// Pick what this bot should be fighting. Never starts a voluntary fight while the player is out of
// combat unless the creature has already engaged the party (the "avoid unintended pulls" rule).
uint64_t chooseTarget(const World& w, const Entity& bot, uint32_t nowMs) {
    (void)nowMs;
    // WoWVita: ".z ccmark": that one is left alone; ".z focusmark": that one first
    if (bot.victim && bot.victim != w.ccGuid) {
        const Entity* t = w.entity(bot.victim);
        if (t && t->alive()) {
            const Entity* f = w.focusGuid && bot.tacticalMode == 1 ? w.entity(w.focusGuid) : nullptr;
            if (!f || !f->alive() || !w.canAttack(bot, *f)) return t->guid;
        }
    }
    const bool assist = bot.tacticalMode == 1;
    if (!assist) return 0;
    if (const Entity* f = w.focusGuid ? w.entity(w.focusGuid) : nullptr)
        if (f->alive() && w.canAttack(bot, *f) && f->guid != w.ccGuid) return f->guid;
    if (const Entity* p = w.player()) {
        if (p->victim && p->victim != w.ccGuid) {
            const Entity* t = w.entity(p->victim);
            if (t && t->alive() && w.canAttack(bot, *t)) return t->guid;
        }
    }
    // The tank leads; the others assist the tank's target.
    if (bot.botRole != (uint8_t)Role::Tank) {
        if (const Entity* t = tankOf(w)) {
            if (t->victim && t->victim != w.ccGuid) {
                const Entity* v = w.entity(t->victim);
                if (v && v->alive() && w.canAttack(bot, *v)) return v->guid;
            }
        }
    }
    const bool playerInCombat = w.player() && w.player()->victim != 0;
    const float reach = bot.botRole == (uint8_t)Role::Tank ? 14.0f : 24.0f;
    uint64_t best = 0;
    float bestD = reach;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = w.byIndex(i);
        if (!e || !e->used || e->objType != 3 || !e->alive()) continue;
        if (!w.hostileTowards(bot, *e)) continue;
        if (e->guid == w.ccGuid) continue;
        if (w.ccHeld(*e)) continue;   // (batch D: held by a companion's crowd control: left alone)
        const float d = dist2d(bot.x, bot.y, e->x, e->y);
        if (d >= bestD) continue;
        // Pull discipline: do not grab a fresh pack unless it is the only one nearby and the party
        // is already fighting (or it is already close to the player).
        if (!playerInCombat) {
            const Entity* p = w.player();
            if (p && w.nearbyHostileCount(*e, 9.0f) > 2 && dist2d(p->x, p->y, e->x, e->y) > 10.0f) continue;
        }
        bestD = d;
        best = e->guid;
    }
    return best;
}

}  // namespace

const char* actionName(TacticalAction a) {
    switch (a) {
        case TacticalAction::BasicAttack: return "attack";
        case TacticalAction::HighPriority: return "ability";
        case TacticalAction::Defensive: return "defensive";
        case TacticalAction::HealSupport: return "heal";
        case TacticalAction::InterruptCc: return "interrupt";
        case TacticalAction::Reposition: return "reposition";
        case TacticalAction::Retreat: return "retreat";
        case TacticalAction::Hold: return "hold";
    }
    return "?";
}

void formationSlot(const World& w, const Entity& bot, float* x, float* y) {
    const Entity* p = w.player();
    if (!p) { *x = bot.x; *y = bot.y; return; }
    const int role = bot.botRole;
    float back = 5.0f, side = 0.0f;
    if (bot.botIndex >= kRaidAlly0) {   // batch H: a raid ally - its rank behind us (rows of five, by subgroup)
        const int at = bot.botIndex - kRaidAlly0;
        back = 10.0f + 2.5f * (float)(at / 5);
        side = ((float)(at % 5) - 2.0f) * 2.8f;
        if (role == (uint8_t)Role::Tank) back = -5.0f - 1.5f * (float)(at % 3);
        const float c = std::cos(p->o), s = std::sin(p->o);
        *x = p->x - c * back - s * side;
        *y = p->y - s * back + c * side;
        return;
    }
    static constexpr float kSide[4] = {3.0f, -3.0f, -5.0f, 5.0f};
    side = kSide[std::clamp<int>(bot.botIndex, 0, 3)];
    if (role == (uint8_t)Role::Tank) back = -5.0f; // ahead, outside the player's reach
    else if (role == (uint8_t)Role::Healer) back = 8.0f;
    else back = 7.0f;
    const float c = std::cos(p->o), s = std::sin(p->o);
    *x = p->x - c * back - s * side;
    *y = p->y - s * back + c * side;
}

void buildFeatures(const World& w, const Entity& bot, TacticalFeatures& f, uint32_t nowMs) {
    const Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    const Entity* tank = tankOf(w);
    const Entity* healer = healerOf(w);
    const float hpF = bot.maxHp ? (float)bot.hp / (float)bot.maxHp : 0.0f;
    const float powF = bot.maxPower ? (float)bot.power / (float)bot.maxPower : 0.0f;
    uint64_t lowWho = 0;
    const float lowAlly = w.lowestPartyHealthFraction(&lowWho);
    const float targetHp = target && target->maxHp ? (float)target->hp / (float)target->maxHp : 0.0f;
    const float distT = target ? dist2d(bot.x, bot.y, target->x, target->y) : 40.0f;
    const int32_t topThreat = target ? [&] {
        int32_t t = 0;
        for (int i = 0; i < kMaxEntities; ++i) {
            const Entity* e = w.byIndex(i);
            if (!e || !e->used) continue;
            t = std::max(t, w.threatOf(*target, e->guid));
        }
        return t;
    }() : 0;
    const int32_t myThreat = target ? w.threatOf(*target, bot.guid) : 0;
    const bool interruptReady = [] {
        return true;   // refined below by legalActionMask; the feature says "a tool exists"
    }();
    const SpellDef* main = target ? mainAbility(w, bot, target, nowMs) : nullptr;
    const SpellDef* heal = healSpell(w, bot, nowMs);
    const bool enemyCasting = target && target->castSpell != 0;

    f.set(0, hpF);
    f.set(1, powF);
    f.set(2, tank && tank->maxHp ? (float)tank->hp / (float)tank->maxHp : 0.0f);
    f.set(3, lowAlly);
    f.set(4, (float)w.injuredPartyMembers(80) / 4.0f);
    f.set(5, targetHp);
    f.set(6, distT / 40.0f);
    f.set(7, topThreat > 0 ? (float)myThreat / (float)(topThreat + 1) : 0.0f);
    f.set(8, (float)w.nearbyHostileCount(bot, 12.0f) / 5.0f);
    f.set(9, (float)[&] {
        int n = 0;
        if (w.player() && w.player()->victim) ++n;
        for (int i = 0; i < kMaxGroup; ++i) { const Entity* b = w.bot(i); if (b && b->alive() && b->victim) ++n; }
        return n;
    }() / 4.0f);
    f.set(10, enemyCasting ? 1.0f : 0.0f);
    f.set(11, (interruptReady && enemyCasting && readySpell(w, bot, SpellKind::Interrupt, target, nowMs)) ? 1.0f : 0.0f);
    f.set(12, (heal || readySpell(w, bot, SpellKind::Taunt, target, nowMs)) ? 1.0f : 0.0f);
    f.set(13, main ? 1.0f : 0.0f);
    f.set(14, 1.0f);   // line of sight is not simulated offline (see docs); the client still renders walls
    f.set(15, (target && distT > (bot.botRole == (uint8_t)Role::Tank ? 4.5f : 24.0f)) ? 1.0f : 0.0f);
    f.set(16, healerUnderAttack(w) ? 1.0f : 0.0f);
    f.set(17, (target && (target->victim == (healer ? healer->guid : 0) || targetHp < 0.35f)) ? 1.0f : 0.0f);
    f.set(18, 0.0f);   // crowd-control restrictions: not implemented in the first subset
    f.set(19, (float)bot.tacticalMode / 3.0f);
    f.set(20, (float)bot.botRole / 3.0f);
    f.set(21, (float)classOf(w, bot) / 11.0f);
    f.set(22, std::min(1.0f, (float)bot.incomingDamage / 100.0f));
    f.set(23, (float)bot.lastAction / 7.0f);
}

uint32_t legalActionMask(const World& w, const Entity& bot, uint32_t nowMs) {
    uint32_t m = 0;
    const Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    const bool alive = bot.alive();
    if (!alive) return 1u << (uint32_t)TacticalAction::Hold;
    const bool assist = bot.tacticalMode == 1 || bot.victim != 0;
    if (target && assist) {
        m |= 1u << (uint32_t)TacticalAction::BasicAttack;
        if (mainAbility(w, bot, target, nowMs)) m |= 1u << (uint32_t)TacticalAction::HighPriority;
        if (readySpell(w, bot, SpellKind::Taunt, target, nowMs) || readySpell(w, bot, SpellKind::Buff, &bot, nowMs))
            m |= 1u << (uint32_t)TacticalAction::Defensive;
        if (target->castSpell && readySpell(w, bot, SpellKind::Interrupt, target, nowMs))
            m |= 1u << (uint32_t)TacticalAction::InterruptCc;
    }
    if (healSpell(w, bot, nowMs)) {
        const Entity* hurt = lowestAliveAlly(w, bot);
        if (hurt && hurt->maxHp && hurt->hp < (int32_t)(hurt->maxHp * 95 / 100) &&
            dist2d(bot.x, bot.y, hurt->x, hurt->y) <= 40.0f)
            m |= 1u << (uint32_t)TacticalAction::HealSupport;
    }
    m |= 1u << (uint32_t)TacticalAction::Reposition;
    if (bot.hp * 100 < (int)bot.maxHp * 35 || (bot.powerType == 0 && bot.power * 100 < (int)bot.maxPower * 10 && w.injuredPartyMembers(60) > 2))
        m |= 1u << (uint32_t)TacticalAction::Retreat;
    m |= 1u << (uint32_t)TacticalAction::Hold;
    return m;
}

TacticalAction utilityChoose(const World& w, const Entity& bot, uint32_t legalMask, uint32_t nowMs) {
    const Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    const int32_t hpPct = bot.maxHp ? (int)bot.hp * 100 / (int)bot.maxHp : 0;
    const float lowAlly = w.lowestPartyHealthFraction();
    int bestScore = -1000;
    TacticalAction best = TacticalAction::Hold;
    auto consider = [&](TacticalAction a, int score) {
        if (!(legalMask & (1u << (uint32_t)a))) return;
        if (score > bestScore) { bestScore = score; best = a; }
    };
    const bool isHealer = bot.botRole == (uint8_t)Role::Healer;
    const bool isTank = bot.botRole == (uint8_t)Role::Tank;

    consider(TacticalAction::Retreat, hpPct < 25 ? 140 : 100);
    if (isHealer) {
        consider(TacticalAction::HealSupport, lowAlly < 0.35f ? 130 : lowAlly < 0.6f ? 100 : lowAlly < 0.85f ? 60 : 15);
        // A healer only spends damage mana when everyone is comfortable.
        consider(TacticalAction::HighPriority, lowAlly > 0.75f && bot.power * 100 > (int)bot.maxPower * 60 ? 35 : 0);
    } else {
        consider(TacticalAction::HighPriority, 70);
    }
    consider(TacticalAction::Defensive, isTank && healerUnderAttack(w) ? 110 : 20);
    consider(TacticalAction::InterruptCc, 95);
    if (target) {
        const int32_t top = [&] {
            int32_t t = 0;
            for (int i = 0; i < kMaxEntities; ++i) { const Entity* e = w.byIndex(i); if (e && e->used) t = std::max(t, w.threatOf(*target, e->guid)); }
            return t;
        }();
        // DPS respect the tank's threat: at 80% they hold instead of pulling aggro.
        const bool threatCapped = !isTank && !isHealer && top > 0 && w.threatOf(*target, bot.guid) * 100 > top * 80;
        if (!threatCapped) consider(TacticalAction::BasicAttack, 50);
        else consider(TacticalAction::Hold, 45);
        consider(TacticalAction::Reposition, 30);
    } else {
        consider(TacticalAction::Reposition, 40);
    }
    consider(TacticalAction::Hold, 5);
    return best;
}

namespace {

void followSlot(World& w, Entity& bot, uint32_t nowMs) {
    float fx = bot.x, fy = bot.y;
    formationSlot(w, bot, &fx, &fy);
    const float d = dist2d(bot.x, bot.y, fx, fy);
    if (bot.bot && bot.alive()) {
        const Entity* player = w.player();
        const bool tooFar = player && dist2d(bot.x, bot.y, player->x, player->y) > 55.0f;
        if (!bot.followCheckMs || nowMs - bot.followCheckMs >= 8000u) {
            const bool stalled = bot.followCheckMs && d > 10.0f &&
                dist2d(bot.x, bot.y, bot.followCheckX, bot.followCheckY) < 1.0f;
            bot.followCheckMs = nowMs;
            bot.followCheckX = bot.x;
            bot.followCheckY = bot.y;
            if ((tooFar || stalled) && player) {
                w.setPosition(bot, fx, fy, player->z, player->o);
                bot.moving = false;
                bot.netMoveState = 1; // send a position correction on the next movement tick
                bot.followCheckX = fx; bot.followCheckY = fy;
                return;
            }
        } else if (tooFar && player) {
            w.setPosition(bot, fx, fy, player->z, player->o);
            bot.moving = false;
            bot.netMoveState = 1;
            bot.followCheckMs = nowMs;
            bot.followCheckX = fx; bot.followCheckY = fy;
            return;
        }
    }
    const float dx = fx - bot.moveX, dy = fy - bot.moveY;
    const bool slotMoved = dx * dx + dy * dy > 6.25f;   // the player moved / turned enough to matter
    if (d > 2.6f && (slotMoved || !bot.moving)) w.moveEntity(bot, fx, fy, nowMs, 0.35f);
    else if (d < 1.4f) bot.moving = false;
}

void orderMoveToTarget(World& w, Entity& bot, const Entity* target, uint32_t nowMs) {
    if (!target) return;
    const float melee = bot.botRole == (uint8_t)Role::Tank || bot.botRole == (uint8_t)Role::Dps ? 4.0f : 0.0f;
    if (melee > 0) {
        if (dist2d(bot.x, bot.y, target->x, target->y) > 4.2f)
            w.moveEntity(bot, target->x, target->y, nowMs, 3.8f);
        else
            bot.moving = false;
        return;
    }
    // Ranged roles keep a comfortable distance.
    const float d = dist2d(bot.x, bot.y, target->x, target->y);
    if (d > 28.0f) {
        w.moveEntity(bot, target->x, target->y, nowMs, 24.0f);
    } else if (d < 10.0f) {
        const float dx = bot.x - target->x, dy = bot.y - target->y;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len > 0.1f) w.moveEntity(bot, target->x + dx / len * 16.0f, target->y + dy / len * 16.0f, nowMs, 0.2f);
    } else {
        bot.moving = false;
    }
}

bool castAt(World& w, Entity& bot, const SpellDef* s, const Entity* target, uint32_t nowMs) {
    if (!s || !target) return false;
    if (w.tryCast(bot, s->id, target->guid, nowMs)) {
        bot.lastAction = (uint8_t)(s->kind == SpellKind::Heal ? TacticalAction::HealSupport
                                  : s->kind == SpellKind::Interrupt ? TacticalAction::InterruptCc
                                  : s->kind == SpellKind::Taunt ? TacticalAction::Defensive
                                  : TacticalAction::HighPriority);
        return true;
    }
    return false;
}

void executeAction(World& w, Entity& bot, TacticalAction action, uint32_t nowMs) {
    const Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    const bool isMelee = bot.botRole == (uint8_t)Role::Tank || bot.botRole == (uint8_t)Role::Dps;
    switch (action) {
        case TacticalAction::BasicAttack:
            if (!target) { bot.moving = false; break; }
            if (isMelee) {
                if (!bot.victim) w.startAttack(bot, target->guid, nowMs);
                orderMoveToTarget(w, bot, target, nowMs);
                bot.lastAction = (uint8_t)action;
            } else {
                const SpellDef* s = bot.botRole == (uint8_t)Role::Healer ? nullptr : areaSpell(w, bot, target, nowMs);
                if (!s) s = readySpell(w, bot, SpellKind::Damage, target, nowMs);
                if (!castAt(w, bot, s, target, nowMs)) {
                    // No damage spell: step in and swing (a healer out of mana still defends itself).
                    if (!bot.victim) w.startAttack(bot, target->guid, nowMs);
                    orderMoveToTarget(w, bot, target, nowMs);
                } else if (bot.victim) {
                    w.stopAttack(bot, nowMs);
                }
            }
            break;
        case TacticalAction::HighPriority: {
            const SpellDef* s = mainAbility(w, bot, target, nowMs);
            if (s && target) {
                castAt(w, bot, s, target, nowMs);
                if (s->startsAutoAttack && !bot.victim) w.startAttack(bot, target->guid, nowMs);
            }
            orderMoveToTarget(w, bot, target, nowMs);
            break;
        }
        case TacticalAction::Defensive: {
            const SpellDef* taunt = readySpell(w, bot, SpellKind::Taunt, target, nowMs);
            if (taunt && target) castAt(w, bot, taunt, target, nowMs);
            else {
                const SpellDef* buff = readySpell(w, bot, SpellKind::Buff, &bot, nowMs);
                if (buff) castAt(w, bot, buff, &bot, nowMs);
            }
            bot.lastAction = (uint8_t)action;
            break;
        }
        case TacticalAction::HealSupport: {
            const SpellDef* heal = healSpell(w, bot, nowMs);
            const Entity* hurt = lowestAliveAlly(w, bot);
            if (heal && hurt && hurt->alive()) {
                if (bot.victim) w.stopAttack(bot, nowMs);
                castAt(w, bot, heal, hurt, nowMs);
            }
            break;
        }
        case TacticalAction::InterruptCc: {
            const SpellDef* kick = readySpell(w, bot, SpellKind::Interrupt, target, nowMs);
            if (kick && target) castAt(w, bot, kick, target, nowMs);
            break;
        }
        case TacticalAction::Reposition: {
            if (target) {
                orderMoveToTarget(w, bot, target, nowMs);
            } else {
                followSlot(w, bot, nowMs);
            }
            bot.lastAction = (uint8_t)action;
            break;
        }
        case TacticalAction::Retreat:
            bot.recoveringUntilMs = nowMs + 5000;
            if (bot.victim) w.stopAttack(bot, nowMs);
            bot.moving = false;
            bot.lastAction = (uint8_t)action;
            break;
        case TacticalAction::Hold:
            if (bot.victim && bot.botRole == (uint8_t)Role::Healer) w.stopAttack(bot, nowMs);
            bot.moving = false;
            bot.lastAction = (uint8_t)action;
            break;
    }
}

}  // namespace

void companionThink(World& w, Entity& bot, uint32_t nowMs);

void botThink(World& w, Entity& bot, uint32_t nowMs) {
    if (!bot.alive() || !w.data()) return;
    if (w.engineBot(bot)) {   // WoWVita step 8: a whole character with its spec's rotation
        if ((bot.tacticalMode == 0 || bot.tacticalMode == 2) && !bot.victim && !w.busyCasting(bot)) {
            companionThink(w, bot, nowMs);   // (heals, buffs, follow / stay inside)
            return;
        }
        if (bot.tacticalMode == 3) { bot.moving = false; return; }
        companionThink(w, bot, nowMs);
        return;
    }
    if (bot.tacticalMode == 0 || bot.tacticalMode == 2) {
        // Follow / stay: defend only when a creature has already engaged this bot.
        if (!bot.victim) {
            if (bot.tacticalMode == 0) {
                followSlot(w, bot, nowMs);
            } else {
                bot.moving = false;
            }
            bot.lastAction = (uint8_t)TacticalAction::Hold;
            return;
        }
    }
    if (bot.tacticalMode == 3) { bot.moving = false; bot.lastAction = (uint8_t)TacticalAction::Retreat; return; }

    const Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    if (bot.victim && !target) w.stopAttack(bot, nowMs);

    TacticalFeatures features;
    buildFeatures(w, bot, features, nowMs);
    const uint32_t legal = legalActionMask(w, bot, nowMs);

    // ---- emergency rules: deterministic, always ahead of the model (never bypassed)
    TacticalAction action = TacticalAction::Hold;
    const float lowAlly = w.lowestPartyHealthFraction();
    const bool isHealer = bot.botRole == (uint8_t)Role::Healer;
    if (isHealer && lowAlly < 0.30f && (legal & (1u << (uint32_t)TacticalAction::HealSupport)))
        action = TacticalAction::HealSupport;
    else if (bot.botRole == (uint8_t)Role::Tank && healerUnderAttack(w) &&
             (legal & (1u << (uint32_t)TacticalAction::Defensive)))
        action = TacticalAction::Defensive;
    else if (bot.hp * 100 < (int)bot.maxHp * 20 && (legal & (1u << (uint32_t)TacticalAction::Retreat)))
        action = TacticalAction::Retreat;
    else {
        // ---- optional learned policy
        NeuralPolicy* nn = neuralPolicy();
        int chosen = -1;
        if (nn && nn->ready()) chosen = nn->infer(features.v);
        if (chosen >= 0 && chosen < kActionCount && (legal & (1u << (uint32_t)chosen)))
            action = (TacticalAction)chosen;
        else
            action = utilityChoose(w, bot, legal, nowMs);
    }
    executeAction(w, bot, action, nowMs);
    if (action != TacticalAction::Reposition) {
        // Keep following the group when there is nothing to fight.
        if (!target && !bot.victim) followSlot(w, bot, nowMs);
    }
}


// ================================================================= WoWVita step 8: companions' rotations
// Playerbot-style: every 200 ms the first rule of the companion's spec whose spell it knows (its highest rank), whose
// conditions hold and that the spell engine accepts is cast. Healers heal first, tanks keep aggro, everyone keeps up
// its stance / form, armor and party buffs, eats and drinks out of combat and brings the dead back.
namespace {
enum Tgt : uint8_t { En, Me, Hurt, Tank, Buff, Dead };
enum : uint32_t {
    NoAura = 1u << 0,      // the target lacks this spell's aura (an enemy: mine)
    InCombat = 1u << 1, Ooc = 1u << 2,
    TgtHpBelow = 1u << 3,  // p: the target's health %
    MyHpBelow = 1u << 4,   // p2: my health %
    PowAbove = 1u << 5,    // p2: rage / energy points, or mana %
    PowBelow = 1u << 6,
    Casting = 1u << 7,     // the enemy is casting
    Aoe = 1u << 8,         // at least p enemies within 8 yd of the target
    Combo = 1u << 9,       // at least p combo points
    NotMine = 1u << 10,    // the enemy is not on me (taunts)
    Melee = 1u << 11,      // the target is in melee range
    Stacks = 1u << 12,     // my aura of this spell on the target has fewer than p stacks
    OnMe = 1u << 13,       // an enemy is attacking me
    Shield = 1u << 14,     // I carry a shield
    Far = 1u << 15,        // the target is 8 - 25 yd away (Charge)
    Many = 1u << 16,       // at least p allies under p2 % health (group heals)
    ManaUser = 1u << 17,   // a party buff for those with mana / without
    NoMana = 1u << 18,
    AllWell = 1u << 19,    // nobody under 90 % (a healer's damage filler)
    HpAbove = 1u << 20,    // p2: my health above (Life Tap)
    Seal = 1u << 21,       // one of my seals is up (Judgement)
    NoWeak = 1u << 22,     // no Weakened Soul on the target (Power Word: Shield)
    Big = 1u << 23,        // the enemy has three times my health or more (cooldowns)
    Near = 1u << 24,       // the target within 10 yd of me (point-blank area spells)
    Fresh = 1u << 25,      // the enemy is at full health (openers)
    HasAura = 1u << 26,    // I have p2's aura... (unused)
    NotTank = 1u << 27,    // I am not the party's tank (threat dumps)
    Stealthed = 1u << 28,  // batch G: I am in Stealth (openers)
};
struct Rule { const char* spell; uint8_t tgt; uint32_t cond; int p; int p2; };
struct Rotation { uint8_t cls; const char* spec; int role; std::vector<Rule> rules; };

const std::vector<Rotation>& rotations() {
    static const std::vector<Rotation> k = {
        {1, "protection", -1, {
            {"Battle Shout", Me, NoAura, 0, 0}, {"Bloodrage", Me, InCombat | PowBelow, 0, 20},
            {"Last Stand", Me, InCombat | MyHpBelow, 0, 25}, {"Shield Wall", Me, InCombat | MyHpBelow, 0, 15},
            {"Taunt", En, InCombat | NotMine, 0, 0}, {"Mocking Blow", En, InCombat | NotMine | Melee, 0, 0},
            {"Shield Bash", En, Casting | Shield | Melee, 0, 0}, {"Revenge", En, Melee, 0, 0},
            {"Shield Block", Me, InCombat | Shield | OnMe, 0, 0}, {"Shield Slam", En, Melee | Shield, 0, 0},
            {"Demoralizing Shout", En, NoAura | Aoe | Melee, 2, 0}, {"Thunder Clap", En, Aoe | Melee | NoAura, 3, 0},
            {"Sunder Armor", En, Melee | Stacks, 5, 0}, {"Cleave", En, Aoe | Melee | PowAbove, 2, 40},
            {"Heroic Strike", En, Melee | PowAbove, 0, 45}}},
        {1, "arms", -1, {
            {"Battle Shout", Me, NoAura, 0, 0}, {"Charge", En, Far | Ooc, 0, 0}, {"Bloodrage", Me, InCombat | PowBelow, 0, 15},
            {"Execute", En, TgtHpBelow | Melee, 20, 0}, {"Overpower", En, Melee, 0, 0}, {"Mortal Strike", En, Melee, 0, 0},
            {"Sweeping Strikes", Me, InCombat | Aoe, 2, 0}, {"Rend", En, NoAura | Melee, 0, 0},
            {"Thunder Clap", En, Aoe | Melee | NoAura, 3, 0}, {"Cleave", En, Aoe | Melee | PowAbove, 2, 50},
            {"Heroic Strike", En, Melee | PowAbove, 0, 55}}},
        {1, "fury", -1, {
            {"Battle Shout", Me, NoAura, 0, 0}, {"Charge", En, Far | Ooc, 0, 0}, {"Bloodrage", Me, InCombat | PowBelow, 0, 15},
            {"Pummel", En, Casting | Melee, 0, 0}, {"Execute", En, TgtHpBelow | Melee, 20, 0}, {"Death Wish", Me, InCombat | Big, 0, 0},
            {"Bloodthirst", En, Melee, 0, 0}, {"Whirlwind", En, Melee, 0, 0}, {"Overpower", En, Melee, 0, 0},
            {"Cleave", En, Aoe | Melee | PowAbove, 2, 50}, {"Heroic Strike", En, Melee | PowAbove, 0, 50}}},
        {2, "might", 0, {   // a protection paladin
            {"Righteous Fury", Me, NoAura, 0, 0}, {"Devotion Aura", Me, NoAura, 0, 0},
            {"Lay on Hands", Me, InCombat | MyHpBelow, 0, 10}, {"Hammer of Justice", En, Casting | Melee, 0, 0},
            {"Seal of Righteousness", Me, InCombat | NoAura, 0, 0}, {"Judgement", En, InCombat | Seal | Melee | PowAbove, 0, 30},
            {"Holy Shield", Me, InCombat | Shield | NoAura | OnMe, 0, 0}, {"Consecration", En, Aoe | Melee | PowAbove, 2, 30},
            {"Holy Light", Me, InCombat | MyHpBelow, 0, 35}}},
        {2, "might", -1, {  // retribution
            {"Retribution Aura", Me, NoAura, 0, 0}, {"Devotion Aura", Me, NoAura, 0, 0},
            {"Hammer of Justice", En, Casting | Melee, 0, 0}, {"Seal of Command", Me, InCombat | NoAura, 0, 0},
            {"Seal of Righteousness", Me, InCombat | NoAura, 0, 0}, {"Judgement", En, InCombat | Seal | Melee | PowAbove, 0, 25},
            {"Consecration", En, Aoe | Melee | PowAbove, 3, 50}, {"Holy Light", Me, InCombat | MyHpBelow, 0, 30}}},
        {2, "magic", -1, {
            {"Concentration Aura", Me, NoAura, 0, 0}, {"Devotion Aura", Me, NoAura, 0, 0},
            {"Lay on Hands", Hurt, InCombat, 10, 0}, {"Divine Shield", Me, InCombat | MyHpBelow | OnMe, 0, 20},
            {"Holy Shock", Hurt, InCombat, 40, 0}, {"Holy Light", Hurt, 0, 55, 0}, {"Flash of Light", Hurt, 0, 85, 0},
            {"Hammer of Justice", En, Casting | Melee, 0, 0}}},
        {3, "", -1, {
            {"Hunter's Mark", En, NoAura | InCombat, 0, 0}, {"Aimed Shot", En, Fresh, 0, 0},
            {"Multi-Shot", En, Aoe, 2, 0}, {"Serpent Sting", En, NoAura, 0, 0}, {"Arcane Shot", En, PowAbove, 0, 30},
            {"Concussive Shot", En, OnMe, 0, 0}, {"Mongoose Bite", En, Melee, 0, 0}, {"Wing Clip", En, Melee | OnMe | NoAura, 0, 0},
            {"Raptor Strike", En, Melee, 0, 0}}},
        {4, "", -1, {
            {"Cheap Shot", En, Stealthed | Melee, 0, 0},   // (batch G: the opener from Stealth)
            {"Kick", En, Casting | Melee, 0, 0}, {"Evasion", Me, InCombat | OnMe | MyHpBelow, 0, 50},
            {"Adrenaline Rush", Me, InCombat | Big, 0, 0}, {"Blade Flurry", Me, InCombat | Aoe, 2, 0},
            {"Slice and Dice", Me, InCombat | NoAura | Combo, 2, 0}, {"Eviscerate", En, Combo | Melee, 5, 0},
            {"Riposte", En, Melee, 0, 0}, {"Sinister Strike", En, Melee, 0, 0}}},
        {5, "holy", -1, {
            {"Inner Fire", Me, NoAura, 0, 0}, {"Fade", Me, InCombat | OnMe, 0, 0},
            {"Power Word: Shield", Tank, InCombat | NoAura | NoWeak | TgtHpBelow, 85, 0},
            {"Prayer of Healing", Me, Many, 3, 65}, {"Flash Heal", Hurt, 0, 45, 0}, {"Greater Heal", Hurt, 0, 55, 0},
            {"Heal", Hurt, 0, 60, 0}, {"Lesser Heal", Hurt, 0, 65, 0}, {"Renew", Hurt, NoAura, 85, 0},
            {"Holy Fire", En, AllWell | PowAbove, 0, 75}, {"Smite", En, AllWell | PowAbove, 0, 75}}},
        {5, "shadow", -1, {
            {"Inner Fire", Me, NoAura, 0, 0}, {"Power Word: Shield", Me, InCombat | OnMe | NoAura | NoWeak, 0, 0},
            {"Psychic Scream", Me, InCombat | OnMe | Near, 0, 0}, {"Vampiric Embrace", En, InCombat | NoAura, 0, 0},
            {"Shadow Word: Pain", En, NoAura, 0, 0}, {"Devouring Plague", En, NoAura | Big, 0, 0}, {"Mind Blast", En, 0, 0, 0},
            {"Mind Flay", En, 0, 0, 0}, {"Smite", En, PowAbove, 0, 40}, {"Flash Heal", Hurt, 0, 30, 0}}},
        {7, "enhancement", -1, {
            {"Lightning Shield", Me, NoAura, 0, 0}, {"Earth Shock", En, Casting, 0, 0}, {"Stormstrike", En, Melee, 0, 0},
            {"Flame Shock", En, NoAura | Melee, 0, 0}, {"Earth Shock", En, Melee | PowAbove, 0, 60},
            {"Healing Wave", Me, MyHpBelow, 0, 30}}},
        {7, "elemental", -1, {
            {"Earth Shock", En, Casting, 0, 0}, {"Flame Shock", En, NoAura, 0, 0}, {"Chain Lightning", En, Aoe, 2, 0},
            {"Lightning Bolt", En, 0, 0, 0}, {"Healing Wave", Me, MyHpBelow, 0, 30}}},
        {7, "restoration", -1, {
            {"Chain Heal", Hurt, Many, 3, 75}, {"Lesser Healing Wave", Hurt, 0, 45, 0}, {"Healing Wave", Hurt, 0, 65, 0},
            {"Earth Shock", En, Casting, 0, 0}, {"Lightning Bolt", En, AllWell | PowAbove, 0, 80}}},
        {8, "fire", -1, {
            {"Counterspell", En, Casting, 0, 0}, {"Frost Nova", Me, InCombat | OnMe | Near, 0, 0},
            {"Evocation", Me, InCombat | PowBelow, 0, 15}, {"Combustion", Me, InCombat | Big, 0, 0},
            {"Pyroblast", En, Fresh, 0, 0}, {"Flamestrike", En, Aoe, 3, 0}, {"Arcane Explosion", En, Aoe | Near, 3, 0},
            {"Blast Wave", En, Aoe | Near, 2, 0}, {"Fire Blast", En, 0, 0, 0}, {"Fireball", En, 0, 0, 0}}},
        {8, "frost", -1, {
            {"Counterspell", En, Casting, 0, 0}, {"Ice Barrier", Me, InCombat | NoAura, 0, 0},
            {"Frost Nova", Me, InCombat | OnMe | Near, 0, 0}, {"Evocation", Me, InCombat | PowBelow, 0, 15},
            {"Cone of Cold", En, Aoe | Near, 2, 0}, {"Blizzard", En, Aoe, 3, 0}, {"Frostbolt", En, 0, 0, 0}}},
        {8, "arcane", -1, {
            {"Counterspell", En, Casting, 0, 0}, {"Frost Nova", Me, InCombat | OnMe | Near, 0, 0},
            {"Evocation", Me, InCombat | PowBelow, 0, 15}, {"Arcane Power", Me, InCombat | Big, 0, 0},
            {"Presence of Mind", Me, InCombat | Big, 0, 0}, {"Arcane Explosion", En, Aoe | Near, 3, 0},
            {"Arcane Missiles", En, 0, 0, 0}, {"Frostbolt", En, 0, 0, 0}, {"Fireball", En, 0, 0, 0}}},
        {9, "", -1, {
            {"Life Tap", Me, PowBelow | HpAbove, 0, 30}, {"Death Coil", En, OnMe, 0, 0},
            {"Shadowburn", En, TgtHpBelow, 20, 0}, {"Rain of Fire", En, Aoe, 3, 0}, {"Curse of Agony", En, NoAura, 0, 0},
            {"Corruption", En, NoAura, 0, 0}, {"Immolate", En, NoAura, 0, 0}, {"Conflagrate", En, 0, 0, 0},
            {"Drain Life", En, MyHpBelow, 0, 40}, {"Shadow Bolt", En, 0, 0, 0}}},
        {11, "feral", 0, {   // bear
            {"Growl", En, InCombat | NotMine, 0, 0}, {"Bash", En, Casting | Melee, 0, 0},
            {"Frenzied Regeneration", Me, InCombat | MyHpBelow, 0, 30}, {"Enrage", Me, InCombat | PowBelow, 0, 10},
            {"Faerie Fire (Feral)", En, NoAura, 0, 0}, {"Demoralizing Roar", En, NoAura | Melee, 0, 0},
            {"Swipe", En, Aoe | Melee | PowAbove, 2, 20}, {"Maul", En, Melee | PowAbove, 0, 15}}},
        {11, "feral", -1, {  // cat
            {"Faerie Fire (Feral)", En, NoAura, 0, 0}, {"Tiger's Fury", Me, InCombat | NoAura | PowAbove, 0, 80},
            {"Rip", En, Combo | NoAura | Melee, 5, 0}, {"Ferocious Bite", En, Combo | Melee, 5, 0},
            {"Rake", En, NoAura | Melee, 0, 0}, {"Claw", En, Melee, 0, 0}}},
        {11, "balance", -1, {
            {"Innervate", Me, InCombat | PowBelow, 0, 20}, {"Faerie Fire", En, NoAura, 0, 0}, {"Insect Swarm", En, NoAura, 0, 0},
            {"Moonfire", En, NoAura, 0, 0}, {"Hurricane", En, Aoe, 3, 0}, {"Starfire", En, 0, 0, 0}, {"Wrath", En, 0, 0, 0}}},
        {11, "restoration", -1, {
            {"Innervate", Me, InCombat | PowBelow, 0, 20}, {"Rebirth", Dead, InCombat, 0, 0},
            {"Tranquility", Me, InCombat | Many, 3, 50}, {"Swiftmend", Hurt, 0, 40, 0}, {"Healing Touch", Hurt, 0, 50, 0},
            {"Regrowth", Hurt, NoAura, 65, 0}, {"Rejuvenation", Hurt, NoAura, 90, 0},
            {"Moonfire", En, AllWell | NoAura | PowAbove, 0, 80}, {"Wrath", En, AllWell | PowAbove, 0, 85}}},
    };
    return k;
}

// party buffs out of combat (and when they drop): by class
struct BuffRule { uint8_t cls; const char* spell; uint32_t cond; uint8_t tgt; };
const BuffRule kBuffs[] = {
    {5, "Power Word: Fortitude", 0, Buff}, {5, "Divine Spirit", ManaUser, Buff},
    {8, "Arcane Intellect", ManaUser, Buff},
    {11, "Mark of the Wild", 0, Buff}, {11, "Thorns", 0, Tank},
    {2, "Blessing of Kings", 0, Buff}, {2, "Blessing of Might", NoMana, Buff}, {2, "Blessing of Wisdom", ManaUser, Buff},
    {9, "Demon Armor", 0, Me}, {9, "Demon Skin", 0, Me},
    {8, "Ice Armor", 0, Me}, {8, "Frost Armor", 0, Me}, {8, "Mage Armor", 0, Me},
    {3, "Aspect of the Hawk", 0, Me}, {3, "Aspect of the Monkey", 0, Me},
    {7, "Lightning Shield", 0, Me}, {5, "Inner Fire", 0, Me},
};

bool isManaUser(const World& w, const Entity& e) {
    const uint8_t c = w.profileOf(e).cls;
    return c != 1 && c != 4;
}
const char* specOf(const World& w, const Entity& bot) {
    const CharacterProfile& p = w.profileOf(bot);
    return companionSpecName(p.cls, p.skinLook[1]);
}
const Rotation* rotationOf(const World& w, const Entity& bot) {
    const CharacterProfile& p = w.profileOf(bot);
    const char* spec = specOf(w, bot);
    for (const Rotation& r : rotations())
        if (r.cls == p.cls && (!r.spec[0] || !std::strcmp(r.spec, spec)) && (r.role < 0 || r.role == (int)bot.botRole)) return &r;
    return nullptr;
}
float pctHp(const Entity& e) { return e.maxHp ? 100.0f * (float)std::max(0, e.hp) / (float)e.maxHp : 0.0f; }
float powerOf(const Entity& e) {   // rage / energy points, mana in %
    if (e.powerType == 0) return e.maxPower ? 100.0f * (float)e.power / (float)e.maxPower : 0.0f;
    return (float)e.power;
}
template <class F> void forParty(World& w, F f) {
    if (Entity* p = w.player()) f(*p);
    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) f(*b);
}
bool enemyOn(const World& w, const Entity& who) {
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = w.byIndex(i);
        if (e && e->used && e->objType == 3 && e->alive() && e->victim == who.guid) return true;
    }
    return false;
}
int enemiesNear(const World& w, const Entity& bot, float x, float y, float r) {
    int n = 0;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = w.byIndex(i);
        if (!e || !e->used || e->objType != 3 || !e->alive() || e->guid == w.ccGuid) continue;
        if (!e->victim && !w.hostileTowards(bot, *e)) continue;
        if (dist2d(x, y, e->x, e->y) <= r) ++n;
    }
    return n;
}
bool hasShield(const World& w, const Entity& bot) {
    const ItemTemplate* t = w.data()->item(w.profileOf(bot).equipment[16]);
    return t && t->inventoryType == 14;
}
bool partyInCombat(World& w) {
    bool c = false;
    forParty(w, [&](Entity& e) { if (e.alive() && (e.victim || enemyOn(w, e))) c = true; });
    return c;
}
Entity* tankEntity(World& w) {
    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (b->alive() && b->botRole == (uint8_t)Role::Tank) return b;
    return w.player() && w.player()->alive() ? w.player() : nullptr;
}

// the stance / form its spec fights in (Defensive Stance, Bear / Cat Form, Moonkin Form, Shadowform): 0 none
uint32_t wantedForm(const World& w, const Entity& bot, uint8_t* form, bool inCombat) {
    const CharacterProfile& p = w.profileOf(bot);
    const char* spec = specOf(w, bot);
    auto pick = [&](const char* n, uint8_t f) -> uint32_t { const uint32_t s = w.bestCompanionSpell(bot, n); if (s) *form = f; return s; };
    uint32_t s = 0;
    switch (p.cls) {
        case 1:
            if (bot.botRole == (uint8_t)Role::Tank) s = pick("Defensive Stance", 18);
            else if (!std::strcmp(spec, "fury")) s = pick("Berserker Stance", 19);
            if (!s) s = pick("Battle Stance", 17);
            break;
        case 11:
            if (!inCombat) return 0;   // (out of combat in caster form: buffs, heals)
            if (!std::strcmp(spec, "feral")) {
                if (bot.botRole == (uint8_t)Role::Tank || !w.bestCompanionSpell(bot, "Cat Form")) {
                    s = pick("Dire Bear Form", 8);
                    if (!s) s = pick("Bear Form", 5);
                } else s = pick("Cat Form", 1);
            } else if (!std::strcmp(spec, "balance")) s = pick("Moonkin Form", 31);
            break;
        case 5:
            if (!std::strcmp(spec, "shadow")) s = pick("Shadowform", 28);
            break;
        default: break;
    }
    return s;
}

bool tryCompanionCast(World& w, Entity& bot, uint32_t spell, Entity& target, uint32_t nowMs) {
    if (!spell) return false;
    const uint8_t r = w.castSpell(bot, spell, target.guid, nullptr, nowMs, false, 0);
    if (r == 42) {   // (batch A: out of sight - step towards it, along the target's way, until it can see it)
        if (target.objType == 3) w.chaseTo(bot, target, nowMs, 2.0f);
        else w.moveEntity(bot, target.x, target.y, nowMs, 2.0f);
        return false;
    }
    if (r != 0) return false;
    if (w.busyCasting(bot)) bot.moving = false;   // (a cast with a cast time: it stands still)
    return true;
}

bool condOk(World& w, Entity& bot, const Rule& r, Entity& t, uint32_t spell, uint32_t nowMs) {
    (void)nowMs;
    const SpellInfo* s = w.data()->spellInfo(spell);
    if (!s) return false;
    if ((r.cond & InCombat) && !(bot.victim || enemyOn(w, bot) || partyInCombat(w))) return false;
    if ((r.cond & Ooc) && (bot.victim || enemyOn(w, bot))) return false;
    if (r.cond & NoAura) {
        const bool enemy = t.objType == 3;
        if (w.hasAuraNamed(t, s->name, enemy ? bot.guid : 0)) return false;
    }
    if ((r.cond & TgtHpBelow) && !(pctHp(t) < (float)r.p)) return false;
    if ((r.cond & MyHpBelow) && !(pctHp(bot) < (float)r.p2)) return false;
    if ((r.cond & HpAbove) && !(pctHp(bot) > 60.0f)) return false;
    if ((r.cond & PowAbove) && !(powerOf(bot) >= (float)r.p2)) return false;
    if ((r.cond & PowBelow) && !(powerOf(bot) < (float)r.p2)) return false;
    if ((r.cond & Casting) && !(t.castSpell || w.busyCasting(t))) return false;
    if ((r.cond & Aoe) && enemiesNear(w, bot, t.x, t.y, 8.0f) < r.p) return false;
    if ((r.cond & Aoe) && !w.companionAoe && nowMs >= w.aoeNowUntilMs) return false;   // ".z toggle aoe"
    if ((r.cond & Combo) && w.comboOn(bot, t.guid) < r.p) return false;
    if ((r.cond & NotMine) && (t.victim == bot.guid || !t.victim)) return false;
    if ((r.cond & Melee) && !w.inMeleeRange(bot, t)) return false;
    if (r.cond & Stacks) { uint8_t n = 0; if (w.hasAuraNamed(t, s->name, bot.guid, &n) && n >= r.p) return false; }
    if ((r.cond & OnMe) && !enemyOn(w, bot)) return false;
    if ((r.cond & Shield) && !hasShield(w, bot)) return false;
    if (r.cond & Far) { const float d = dist2d(bot.x, bot.y, t.x, t.y); if (d < 8.0f || d > 25.0f) return false; }
    if (r.cond & Many) {
        int n = 0;
        forParty(w, [&](Entity& e) { if (e.alive() && pctHp(e) < (float)r.p2 && dist2d(bot.x, bot.y, e.x, e.y) < 30.0f) ++n; });
        if (n < r.p) return false;
    }
    if ((r.cond & ManaUser) && !isManaUser(w, t)) return false;
    if ((r.cond & NoMana) && isManaUser(w, t)) return false;
    if (r.cond & AllWell) { bool well = true; forParty(w, [&](Entity& e) { if (e.alive() && pctHp(e) < 90.0f) well = false; }); if (!well) return false; }
    if (r.cond & Seal) {
        bool seal = false;
        if (const UnitSpellState* st = w.spellStateIf(bot))
            for (int i = 0; i < st->auraCount && !seal; ++i)
                if (const SpellInfo* a = w.data()->spellInfo(st->auras[i].spell)) seal = a->name.rfind("Seal of", 0) == 0;
        if (!seal) return false;
    }
    if ((r.cond & NoWeak) && w.hasAuraNamed(t, "Weakened Soul")) return false;
    if ((r.cond & Big) && !(t.maxHp >= bot.maxHp * 3)) return false;
    if ((r.cond & Near) && dist2d(bot.x, bot.y, t.x, t.y) > 10.0f) return false;
    if ((r.cond & Fresh) && t.hp < (int32_t)t.maxHp) return false;
    if (r.cond & Stealthed) { const UnitSpellState* st = w.spellStateIf(bot); if (!st || !st->stealthed) return false; }
    return true;
}

Entity* mostHurt(World& w, const Entity& bot, float below) {
    Entity* best = nullptr;
    float bf = below;
    forParty(w, [&](Entity& e) {
        if (!e.alive() || dist2d(bot.x, bot.y, e.x, e.y) > 40.0f) return;
        const float f = pctHp(e);
        if (f < bf) { bf = f; best = &e; }
    });
    return best;
}

// one rule: its target(s), its conditions, the cast
bool runRule(World& w, Entity& bot, const Rule& r, Entity* enemy, uint32_t nowMs) {
    const uint32_t spell = w.bestCompanionSpell(bot, r.spell);
    if (!spell) return false;
    switch (r.tgt) {
        case En:
            return enemy && condOk(w, bot, r, *enemy, spell, nowMs) && tryCompanionCast(w, bot, spell, *enemy, nowMs);
        case Me:
            return condOk(w, bot, r, bot, spell, nowMs) && tryCompanionCast(w, bot, spell, bot, nowMs);
        case Tank: {
            Entity* t = tankEntity(w);
            return t && t->alive() && condOk(w, bot, r, *t, spell, nowMs) && tryCompanionCast(w, bot, spell, *t, nowMs);
        }
        case Hurt: {
            Entity* t = mostHurt(w, bot, (float)r.p);
            return t && condOk(w, bot, r, *t, spell, nowMs) && tryCompanionCast(w, bot, spell, *t, nowMs);
        }
        case Buff: {
            bool done = false;
            forParty(w, [&](Entity& e) {
                if (done || !e.alive() || dist2d(bot.x, bot.y, e.x, e.y) > 30.0f) return;
                const SpellInfo* s = w.data()->spellInfo(spell);
                if (!s || w.hasAuraNamed(e, s->name)) return;
                if ((r.cond & ManaUser) && !isManaUser(w, e)) return;
                if ((r.cond & NoMana) && isManaUser(w, e)) return;
                // paladins: one blessing of theirs a target (Kings first when they have it)
                if (w.profileOf(bot).cls == 2 && (w.hasAuraNamed(e, "Blessing of Kings", bot.guid) ||
                                                  w.hasAuraNamed(e, "Blessing of Might", bot.guid) ||
                                                  w.hasAuraNamed(e, "Blessing of Wisdom", bot.guid))) return;
                done = tryCompanionCast(w, bot, spell, e, nowMs);
            });
            return done;
        }
        case Dead: {
            Entity* dead = nullptr;
            for (int i = 0; i < kMaxGroup && !dead; ++i)
                if (Entity* b = w.bot(i)) if (!b->alive() && b != &bot && dist2d(bot.x, bot.y, b->x, b->y) < 30.0f) dead = b;
            return dead && w.companionStartResurrect(bot, dead->guid, spell, nowMs);
        }
    }
    return false;
}

// ---- batch D: what Microbot's companions do beyond their rotations
// crowd control: the spell, the creature types it takes (CreatureType - 1 bits; 0 = the spell's own mask)
struct CcRule { uint8_t cls; const char* spell; uint32_t types; };
const CcRule kCc[] = {
    {8, "Polymorph", (1u << 0) | (1u << 6) | (1u << 7)},   // beasts, humanoids, critters
    {5, "Shackle Undead", 1u << 5},
    {9, "Banish", (1u << 2) | (1u << 3)},                  // demons, elementals
    {11, "Hibernate", (1u << 0) | (1u << 1)},              // beasts, dragonkin
    {9, "Fear", 0},
};
const char* const kCcAuras[] = {"Polymorph", "Shackle Undead", "Banish", "Hibernate", "Fear", "Freezing Trap Effect", "Sap", "Gouge",
                                "Polymorph: Pig", "Polymorph: Turtle", "Seduction"};
bool crowdControlled(const World& w, const Entity& e) {
    for (const char* n : kCcAuras) if (w.hasAuraNamed(e, n)) return true;
    return false;
}

// a second enemy on the party (the ".z ccmark" one first): kept out of the fight
bool crowdControl(World& w, Entity& bot, const Entity* target, uint32_t nowMs) {
    const CharacterProfile& p = w.profileOf(bot);
    const Entity* tank = tankOf(w);
    const uint64_t tankTarget = tank ? tank->victim : 0;
    const uint64_t playerTarget = w.player() ? w.player()->victim : 0;
    // the hunter: a Freezing Trap at its feet when something it isn't fighting comes for it
    if (p.cls == 3) {
        const uint32_t trap = w.bestCompanionSpell(bot, "Freezing Trap");
        if (!trap) return false;
        for (int i = 0; i < kMaxEntities; ++i) {
            const Entity* e = w.byIndex(i);
            if (!e || !e->used || e->objType != 3 || !e->alive() || e->victim != bot.guid) continue;
            if (target && e->guid == target->guid) continue;
            if (crowdControlled(w, *e) || dist2d(bot.x, bot.y, e->x, e->y) > 12.0f) continue;
            return tryCompanionCast(w, bot, trap, bot, nowMs);
        }
        return false;
    }
    for (const CcRule& c : kCc) {
        if (c.cls != p.cls) continue;
        const uint32_t spell = w.bestCompanionSpell(bot, c.spell);
        const SpellInfo* si = spell ? w.data()->spellInfo(spell) : nullptr;
        if (!si) continue;
        const uint32_t types = c.types ? c.types : si->targetCreatureType;
        // one of mine at a time
        bool mine = false;
        for (int i = 0; i < kMaxEntities && !mine; ++i) {
            const Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->alive() && w.hasAuraNamed(*e, si->name, bot.guid)) mine = true;
        }
        if (mine) return false;
        const Entity* best = nullptr;
        int engaged = 0;
        for (int i = 0; i < kMaxEntities; ++i) {
            const Entity* e = w.byIndex(i);
            if (!e || !e->used || e->objType != 3 || !e->alive() || e->petOwner || e->charmedBy) continue;
            const Entity* v = e->victim ? w.entity(e->victim) : nullptr;
            const bool onParty = v && (v->self || v->bot || v->petOwner);
            if (!onParty && e->guid != w.ccGuid) continue;
            ++engaged;
            if ((target && e->guid == target->guid) || e->guid == tankTarget || e->guid == playerTarget) continue;
            if (types && !(types & (1u << (e->creatureType - 1)))) continue;
            if (crowdControlled(w, *e) || dist2d(bot.x, bot.y, e->x, e->y) > 30.0f) continue;
            if (!best || e->guid == w.ccGuid) best = e;
        }
        if (!best || (engaged < 2 && best->guid != w.ccGuid)) continue;
        if (tryCompanionCast(w, bot, spell, const_cast<Entity&>(*best), nowMs)) return true;
    }
    return false;
}

// dispels: the party's harmful magic / curses / diseases / poisons the companion's class removes
struct DispelRule { uint8_t cls; const char* spell; };
const DispelRule kDispels[] = {
    {5, "Dispel Magic"}, {5, "Abolish Disease"}, {5, "Cure Disease"},
    {2, "Cleanse"}, {2, "Purify"},
    {7, "Cure Poison"}, {7, "Cure Disease"},
    {11, "Remove Curse"}, {11, "Abolish Poison"}, {11, "Cure Poison"},
    {8, "Remove Lesser Curse"},
};
bool dispelParty(World& w, Entity& bot, uint32_t nowMs) {
    const CharacterProfile& p = w.profileOf(bot);
    for (const DispelRule& d : kDispels) {
        if (d.cls != p.cls) continue;
        const uint32_t spell = w.bestCompanionSpell(bot, d.spell);
        const SpellInfo* si = spell ? w.data()->spellInfo(spell) : nullptr;
        if (!si) continue;
        uint32_t types = 0;   // the dispel types its effects take (1 magic, 2 curse, 3 disease, 4 poison)
        for (int k = 0; k < 3; ++k) if (si->effect[k] == 38 && si->miscValue[k] > 0 && si->miscValue[k] < 32) types |= 1u << si->miscValue[k];
        if (si->name.rfind("Abolish", 0) == 0) types |= si->name.find("Poison") != std::string::npos ? (1u << 4) : (1u << 3);   // (an aura that cleanses)
        if (!types) continue;
        Entity* who = nullptr;
        forParty(w, [&](Entity& e) {
            if (who || !e.alive() || dist2d(bot.x, bot.y, e.x, e.y) > 30.0f) return;
            const UnitSpellState* st = w.spellStateIf(e);
            if (!st) return;
            for (int i = 0; i < st->auraCount; ++i) {
                if (st->auras[i].passive || st->auras[i].positive) continue;
                const SpellInfo* as = w.data()->spellInfo(st->auras[i].spell);
                if (as && as->dispel && (types & (1u << as->dispel))) { who = &e; return; }
            }
        });
        if (who && (si->name.rfind("Abolish", 0) != 0 || !w.hasAuraNamed(*who, si->name)) && tryCompanionCast(w, bot, spell, *who, nowMs)) return true;
    }
    return false;
}

// rogues' poisons and shamans' imbues on the main hand (out of combat, when it has none)
bool weaponEnchant(World& w, Entity& bot, uint32_t nowMs) {
    const CharacterProfile& p = w.profileOf(bot);
    if (!p.equipment[15] || p.equipEnch[15].temp) return false;
    if (p.cls == 4 && bot.level >= 20) {   // Instant Poison I - VI (the item spells; companions carry their poisons)
        static const struct { uint16_t lvl; uint32_t spell; } kPoison[] = {{60, 11340}, {52, 11339}, {44, 11338}, {36, 8688}, {28, 8686}, {20, 8679}};
        for (const auto& x : kPoison)
            if (bot.level >= x.lvl && w.data()->spellInfo(x.spell)) return w.castSpell(bot, x.spell, bot.guid, nullptr, nowMs, true, 0) == 0;
        return false;
    }
    if (p.cls == 7) {
        const bool enh = bot.botRole == (uint8_t)Role::Dps || bot.botRole == (uint8_t)Role::Tank;
        const char* order[] = {enh ? "Windfury Weapon" : "Flametongue Weapon", enh ? "Rockbiter Weapon" : "Rockbiter Weapon", "Flametongue Weapon"};
        for (const char* n : order)
            if (const uint32_t sp = w.bestCompanionSpell(bot, n)) return tryCompanionCast(w, bot, sp, bot, nowMs);
    }
    return false;
}

// out of combat: buffs, the dead, food and drink
bool outOfCombat(World& w, Entity& bot, uint32_t nowMs) {
    const CharacterProfile& p = w.profileOf(bot);
    // resurrect: companions first, then the player (its body, or where its corpse lies)
    static const char* kRes[] = {"Resurrection", "Redemption", "Ancestral Spirit", "Rebirth"};
    uint32_t res = 0;
    for (const char* n : kRes) if (!res) res = w.bestCompanionSpell(bot, n);
    if (res) {
        for (int i = 0; i < kMaxGroup; ++i) {
            Entity* b = w.bot(i);
            if (!b || b == &bot || b->alive()) continue;
            if (dist2d(bot.x, bot.y, b->x, b->y) > 28.0f) { w.moveEntity(bot, b->x, b->y, nowMs, 20.0f); return true; }
            if (w.companionStartResurrect(bot, b->guid, res, nowMs)) return true;
        }
        Entity* pl = w.player();
        if (pl && !pl->alive() && !w.playerResOffer.from) {
            const float cx = w.playerGhost && w.playerCorpseSet ? w.playerCorpse[0] : pl->x;
            const float cy = w.playerGhost && w.playerCorpseSet ? w.playerCorpse[1] : pl->y;
            if (dist2d(bot.x, bot.y, cx, cy) > 28.0f) { w.moveEntity(bot, cx, cy, nowMs, 20.0f); return true; }
            if (w.companionStartResurrect(bot, pl->guid, res, nowMs)) return true;
        }
    }
    w.companionPets(bot, nowMs);   // parity pass: a hunter's beast, a warlock's demon
    if (dispelParty(w, bot, nowMs)) return true;     // batch D
    if (weaponEnchant(w, bot, nowMs)) return true;
    if (p.cls == 4) {   // batch G: a rogue sneaks along (Stealth), and Saps the ".z ccmark" one before the pull
        const UnitSpellState* st = w.spellStateIf(bot);
        const bool hidden = st && st->stealthed;
        if (!hidden && !w.companionSitting(bot))
            if (const uint32_t sp = w.bestCompanionSpell(bot, "Stealth")) if (tryCompanionCast(w, bot, sp, bot, nowMs)) return true;
        if (hidden && w.ccGuid)
            if (Entity* c = w.entity(w.ccGuid); c && c->alive() && !c->victim && c->creatureType == 7 && !w.ccHeld(*c))
                if (const uint32_t sap = w.bestCompanionSpell(bot, "Sap")) {
                    if (dist2d(bot.x, bot.y, c->x, c->y) > 5.0f) { w.moveEntity(bot, c->x, c->y, nowMs, 4.0f); return true; }
                    if (tryCompanionCast(w, bot, sap, *c, nowMs)) return true;
                }
    }
    // buffs
    for (const BuffRule& b : kBuffs) {
        if (b.cls != p.cls) continue;
        const uint32_t spell = w.bestCompanionSpell(bot, b.spell);
        if (!spell) continue;
        Rule r{b.spell, b.tgt, b.cond | (b.tgt == Me || b.tgt == Tank ? NoAura : 0), 0, 0};
        // one armor / aspect at a time: the first known of its list
        if (b.tgt == Me) {
            bool other = false;
            for (const BuffRule& o : kBuffs)
                if (o.cls == p.cls && o.tgt == Me && &o < &b && w.bestCompanionSpell(bot, o.spell)) {
                    const bool sameKind = (std::strstr(o.spell, "Armor") && std::strstr(b.spell, "Armor")) ||
                                          (std::strstr(o.spell, "Aspect") && std::strstr(b.spell, "Aspect")) ||
                                          (std::strstr(o.spell, "Demon") && std::strstr(b.spell, "Demon"));
                    if (sameKind) other = true;
                }
            if (other) continue;
        }
        if (runRule(w, bot, r, nullptr, nowMs)) return true;
    }
    // eat / drink: playerbots sit down below 60 % health / 45 % mana (and get up when full)
    const bool sitting = w.companionSitting(bot);
    const bool lowHp = pctHp(bot) < (sitting ? 99.0f : 60.0f);
    const bool lowMana = bot.powerType == 0 && bot.maxPower && powerOf(bot) < (sitting ? 99.0f : 45.0f);
    if (lowHp || lowMana) {
        bool ok = true;
        if (lowMana) ok = w.companionEat(bot, true, nowMs);
        if (lowHp) ok = w.companionEat(bot, false, nowMs) || ok;
        if (ok) return true;
    }
    if (sitting) w.companionStand(bot);
    return false;
}
}  // namespace

void companionThink(World& w, Entity& bot, uint32_t nowMs) {
    if (!bot.alive()) return;
    w.companionTick(bot, nowMs);
    if (w.companionResurrecting(bot) || w.busyCasting(bot)) { bot.moving = false; return; }
    const bool fight = bot.tacticalMode == 1 || bot.victim != 0;
    Entity* target = w.entity(chooseTarget(w, bot, nowMs));
    if (target && !target->alive()) target = nullptr;
    const bool combat = (target && fight) || bot.victim || enemyOn(w, bot);
    // a sitting companion gets up for a fight, or when the party walks away
    if (w.companionSitting(bot)) {
        const Entity* pl = w.player();
        if (combat || (pl && dist2d(bot.x, bot.y, pl->x, pl->y) > 30.0f)) w.companionStand(bot);
        else { outOfCombat(w, bot, nowMs); return; }
    }
    // stance / form
    uint8_t form = 0;
    if (const uint32_t fs = wantedForm(w, bot, &form, combat))
        if (w.formOf(bot) != form) tryCompanionCast(w, bot, fs, bot, nowMs);
    if (!combat) {
        if (outOfCombat(w, bot, nowMs)) return;
        // druids leave their forms out of combat (to buff and heal)
        if (w.profileOf(bot).cls == 11 && w.formOf(bot)) {
            for (const char* n : {"Bear Form", "Dire Bear Form", "Cat Form", "Moonkin Form"})
                if (const uint32_t s = w.bestCompanionSpell(bot, n)) w.removeSpellAura(bot, s, 0);
        }
        if (bot.tacticalMode != 2) followSlot(w, bot, nowMs);
        else bot.moving = false;
        if (bot.victim) w.stopAttack(bot, nowMs);
        return;
    }
    const Rotation* rot = rotationOf(w, bot);
    const bool isHealer = bot.botRole == (uint8_t)Role::Healer;
    const bool melee = bot.botRole == (uint8_t)Role::Tank || bot.botRole == (uint8_t)Role::Dps;
    // movement: melee to the target, casters / healers / hunters at range
    if (target && fight) {
        if (melee) {
            if (!bot.victim || bot.victim != target->guid) w.startAttack(bot, target->guid, nowMs);
            orderMoveToTarget(w, bot, target, nowMs);
        } else {
            const float d = dist2d(bot.x, bot.y, target->x, target->y);
            if (d > 30.0f) w.moveEntity(bot, target->x, target->y, nowMs, 26.0f);
            else if (d < 8.0f && w.profileOf(bot).cls == 3 && !w.inMeleeRange(bot, *target)) {
                const float dx = bot.x - target->x, dy = bot.y - target->y, len = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
                w.moveEntity(bot, target->x + dx / len * 12.0f, target->y + dy / len * 12.0f, nowMs, 0.2f);
            } else bot.moving = false;
        }
    } else if (isHealer) {
        const Entity* pl = w.player();
        if (pl && dist2d(bot.x, bot.y, pl->x, pl->y) > 25.0f) w.moveEntity(bot, pl->x, pl->y, nowMs, 15.0f);
    }
    if (target && fight) bot.target = target->guid;   // (parity pass: what it fights, for its pet)
    if (target && fight && w.companionTotems(bot, target, nowMs)) return;   // parity pass
    // batch D: healers cleanse first; crowd control of a second enemy; the others cleanse between their casts
    if (isHealer && dispelParty(w, bot, nowMs)) return;
    if (fight && g_realm.companionCc && crowdControl(w, bot, target, nowMs)) return;
    if (!isHealer && ((nowMs / 1000) & 1) && dispelParty(w, bot, nowMs)) return;
    if (rot)
        for (const Rule& r : rot->rules) {
            if (!fight && r.tgt == En) continue;   // (follow / stay: heals and self-defence only)
            if (runRule(w, bot, r, target, nowMs)) return;
        }
    // nothing cast: the ranged weapon / wand for casters and hunters, else the melee swing goes on
    if (target && fight && !melee && !w.busyCasting(bot)) {
        const bool hunter = w.profileOf(bot).cls == 3;
        if (hunter || !isHealer || powerOf(bot) < 30.0f || true) {
            if (w.companionHasRanged(bot) && w.companionShoot(bot, *target, nowMs)) { bot.moving = false; return; }
            if (hunter && w.inMeleeRange(bot, *target) && bot.victim != target->guid) w.startAttack(bot, target->guid, nowMs);
        }
    }

}

void World::tickPseudoPlayer(Entity& actor, uint32_t nowMs) {
    if (!actor.used || !actor.pseudoPlayer || !actor.alive() || nowMs < actor.nextDecisionMs) return;
    actor.nextDecisionMs = nowMs + 500;
    const CharacterProfile& profile = profileOf(actor);
    Entity* target = actor.victim ? entity(actor.victim) : nullptr;
    if (!target || !target->alive() || !canAttack(actor, *target)) {
        actor.victim = actor.target = 0;
        target = nullptr;
    }
    // Hostile encounters attack the player on sight, even while a skirmish is already underway.
    if (player_ && player_->alive() && canAttack(actor, *player_) &&
        dist2d(actor.x, actor.y, player_->x, player_->y) <= 65.0f && lineOfSight(actor, *player_)) {
        if (actor.victim != player_->guid) startAttack(actor, player_->guid, nowMs);
        target = player_;
    }
    // Members of a generated party focus the leader's live target.
    if (!target) {
        for (const Entity& ally : pool_) {
            if (!ally.used || !ally.pseudoPlayer || ally.pseudoEncounter != actor.pseudoEncounter ||
                ally.pseudoTeam != actor.pseudoTeam || !ally.victim) continue;
            Entity* shared = entity(ally.victim);
            if (shared && shared->alive() && hostileTowards(actor, *shared)) { target = shared; break; }
        }
    }
    if (!target) {
        float best = 1e9f;
        for (Entity& candidate : pool_) {
            if (!candidate.used || &candidate == &actor || !candidate.alive() ||
                !hostileTowards(actor, candidate) || !lineOfSight(actor, candidate)) continue;
            const float d = dist2d(actor.x, actor.y, candidate.x, candidate.y);
            const float range = candidate.self || candidate.bot || candidate.pseudoPlayer ? 65.0f : 28.0f;
            if (d > range) continue;
            const Entity* victim = candidate.victim ? entity(candidate.victim) : nullptr;
            const bool alreadyAttackingOurSide = victim && victim->pseudoPlayer &&
                                                  victim->pseudoEncounter == actor.pseudoEncounter;
            const float score = d - (alreadyAttackingOurSide ? 24.0f : 0.0f);
            if (score < best) { best = score; target = &candidate; }
        }
        if (target) startAttack(actor, target->guid, nowMs);
    }

    // A healer keeps the generated group alive, using the same learned class spells as companions.
    if (actor.botRole == (uint8_t)Role::Healer) {
        Entity* hurt = nullptr;
        float health = 0.84f;
        for (Entity& ally : pool_) {
            if (!ally.used || !ally.pseudoPlayer || ally.pseudoEncounter != actor.pseudoEncounter ||
                ally.pseudoTeam != actor.pseudoTeam || !ally.alive() || !ally.maxHp) continue;
            const float fraction = (float)ally.hp / (float)ally.maxHp;
            if (fraction < health && dist2d(actor.x, actor.y, ally.x, ally.y) <= 38.0f) {
                hurt = &ally;
                health = fraction;
            }
        }
        if (hurt)
            for (uint32_t spell : bookOf(actor))
                if (const SpellDef* s = data_ ? data_->spell(spell) : nullptr; s && s->kind == SpellKind::Heal &&
                    cooldownLeft(actor, spell, nowMs) == 0 && tryCast(actor, spell, hurt->guid, nowMs)) return;
    }

    if (actor.pseudoRetreatUntilMs > nowMs) {
        if (target) {
            const float dx = actor.x - target->x, dy = actor.y - target->y;
            const float len = std::max(0.1f, std::hypot(dx, dy));
            moveEntity(actor, actor.x + dx / len * 24.0f, actor.y + dy / len * 24.0f, nowMs, 2.0f);
        }
        return;
    }
    if (target && actor.maxHp && actor.hp * 100 < (int32_t)actor.maxHp * 20 &&
        profile.cls != 1 && actor.botRole != (uint8_t)Role::Tank) {
        actor.pseudoRetreatUntilMs = nowMs + 3500;
        stopAttack(actor, nowMs);
        const float dx = actor.x - target->x, dy = actor.y - target->y;
        const float len = std::max(0.1f, std::hypot(dx, dy));
        moveEntity(actor, actor.x + dx / len * 24.0f, actor.y + dy / len * 24.0f, nowMs, 2.0f);
        return;
    }

    if (!target) {
        actor.moving = false;
        return;
    }
    actor.target = target->guid;
    const float d = dist2d(actor.x, actor.y, target->x, target->y);
    const SpellDef* chosen = nullptr;
    float chosenRange = 0;
    for (uint32_t spell : bookOf(actor)) {
        const SpellDef* s = data_ ? data_->spell(spell) : nullptr;
        if (!s || (s->kind != SpellKind::Damage && s->kind != SpellKind::Dot &&
                   s->kind != SpellKind::Melee && s->kind != SpellKind::Interrupt)) continue;
        if (cooldownLeft(actor, spell, nowMs) || (s->kind == SpellKind::Interrupt && !target->castSpell)) continue;
        if (d + 0.5f < s->minRange || (s->maxRange > 0 && d > s->maxRange + 2.0f)) continue;
        chosen = s; chosenRange = s->maxRange; break;
    }
    if (chosen && tryCast(actor, chosen->id, target->guid, nowMs)) {
        actor.moving = false;
        return;
    }
    if (chosenRange > 8.0f && d < 8.0f) {
        const float dx = actor.x - target->x, dy = actor.y - target->y;
        const float len = std::max(0.1f, std::hypot(dx, dy));
        moveEntity(actor, target->x + dx / len * 12.0f, target->y + dy / len * 12.0f, nowMs, 0.5f);
    } else {
        chaseTo(actor, *target, nowMs, std::max(1.0f, actor.combatReach + target->boundingRadius) * 0.9f);
    }
}


void pseudoplayerThink(World& w, Entity& actor, uint32_t nowMs) {
    if (!actor.pseudoplayer || !actor.alive() || !w.data() || !w.player()) return;
    const Entity* player = w.player();
    const bool hostileCity = w.hostileTowards(actor, *player);
    if (!hostileCity) {
        if (actor.victim) w.stopAttack(actor, nowMs);
        if (actor.pseudoActivity == 1 || actor.pseudoActivity == 3) {
            const float d = std::hypot(actor.x - actor.pseudoActivityX, actor.y - actor.pseudoActivityY);
            if (d <= 2.5f) {
                actor.moving = false;
                actor.pseudoActivity = actor.pseudoActivity == 1 ? 2 : 4;
                actor.pseudoActivityUntilMs = nowMs + (actor.pseudoActivity == 2 ? 7000u : 9000u) + w.rng().below(9000u);
                if (actor.pseudoActivity == 2) {
                    if (const Entity* vendor = w.entity(actor.pseudoActivityTarget))
                        actor.o = std::atan2(vendor->y - actor.y, vendor->x - actor.x);
                    w.pseudoplayerEmote(actor, 1); // talk gesture toward the merchant
                    static const char* vendorTalk[] = {"Good day!", "Those look useful.", "Business is steady."};
                    if (w.rng().below(100) < 30) w.pseudoplayerTalk(actor, vendorTalk[w.rng().below(3)], nowMs);
                } else {
                    w.pseudoplayerEmote(actor, w.rng().below(2) ? 1u : 3u); // talk or wave to the group
                    static const char* smallTalk[] = {"Nice weather.", "How are things?", "Safe travels.", "Good to see you."};
                    if (w.rng().below(100) < 35) w.pseudoplayerTalk(actor, smallTalk[w.rng().below(4)], nowMs);
                }
            } else if (!actor.moving) {
                w.moveEntity(actor, actor.pseudoActivityX, actor.pseudoActivityY, nowMs, 2.0f);
            }
            return;
        }
        if (actor.pseudoActivity == 2 || actor.pseudoActivity == 4) {
            actor.moving = false;
            if (actor.pseudoActivity == 2) {
                if (const Entity* vendor = w.entity(actor.pseudoActivityTarget))
                    actor.o = std::atan2(vendor->y - actor.y, vendor->x - actor.x);
            }
            if (nowMs >= actor.pseudoActivityUntilMs) {
                actor.pseudoActivity = 0;
                actor.pseudoActivityTarget = 0;
                actor.pseudoNextActivityMs = nowMs + 6000u + w.rng().below(16000u);
            }
            return;
        }
        if (nowMs >= actor.pseudoNextActivityMs) {
            const int spots = w.pseudoSpotCount();
            const int vendors = std::max(0, spots - 1);
            if (vendors && w.rng().below(100) < 60) {
                const World::PseudoSpot* spot = w.pseudoSpot(1 + (int)w.rng().below((uint32_t)vendors));
                if (spot) {
                    const float a = (float)w.rng().below(628) / 100.0f;
                    actor.pseudoActivity = 1;
                    const float standOff = 4.0f + (float)(actor.pseudoSocialGroup % 3) * 1.5f;
                    actor.pseudoActivityX = spot->x + std::cos(a) * standOff;
                    actor.pseudoActivityY = spot->y + std::sin(a) * standOff;
                    actor.pseudoActivityZ = spot->z;
                    actor.pseudoActivityTarget = spot->vendorGuid;
                    w.moveEntity(actor, actor.pseudoActivityX, actor.pseudoActivityY, nowMs, 2.0f);
                    return;
                }
            }
            float sx = 0, sy = 0, sz = 0; int members = 0;
            for (int i = kRaidAlly0; i < kMaxGroup; ++i) {
                const Entity* mate = w.pseudoplayer(i);
                if (!mate || mate->pseudoSocialGroup != actor.pseudoSocialGroup) continue;
                sx += mate->homeX; sy += mate->homeY; sz += mate->homeZ; ++members;
            }
            if (members) { sx /= members; sy /= members; sz /= members; }
            else { sx = actor.homeX; sy = actor.homeY; sz = actor.homeZ; }
            // Keep each member's original formation offset. Sending all four to the
            // exact centroid made them converge and continuously repath in city crowds.
            const float ox = actor.homeX - sx, oy = actor.homeY - sy;
            actor.pseudoActivity = 3;
            actor.pseudoActivityX = sx + ox; actor.pseudoActivityY = sy + oy; actor.pseudoActivityZ = sz;
            w.moveEntity(actor, actor.pseudoActivityX, actor.pseudoActivityY, nowMs, 2.0f);
            return;
        }
        if (!actor.moving && nowMs >= actor.moveTargetValidUntil) {
            const float dx = actor.x - actor.homeX, dy = actor.y - actor.homeY;
            float tx = actor.homeX, ty = actor.homeY;
            if (std::hypot(dx, dy) < 10.0f) {
                const float a = (float)w.rng().below(628) / 100.0f;
                const float r = 2.0f + (float)w.rng().below(700) / 100.0f;
                tx += std::cos(a) * r; ty += std::sin(a) * r;
            }
            w.moveEntity(actor, tx, ty, nowMs, 1.0f);
            actor.moveTargetValidUntil = nowMs + 1500;
        }
        return;
    }

    if (actor.recoveringUntilMs && nowMs < actor.recoveringUntilMs) {
        if (actor.victim) w.stopAttack(actor, nowMs);
        const float dx = actor.x - player->x, dy = actor.y - player->y;
        const float d = std::max(0.1f, std::hypot(dx, dy));
        w.moveEntity(actor, actor.x + dx / d * 6.0f, actor.y + dy / d * 6.0f, nowMs, 1.0f);
        return;
    }

    const Entity* target = actor.victim ? w.entity(actor.victim) : nullptr;
    if (target && (!target->alive() || !w.hostileTowards(actor, *target))) target = nullptr;
    if (!target) {
        // Group members share the first valid hostile target they can see.
        for (int i = kRaidAlly0; i < kMaxGroup && !target; ++i) {
            const Entity* ally = w.pseudoplayer(i);
            if (!ally || ally->pseudoGroup != actor.pseudoGroup || !ally->victim) continue;
            const Entity* candidate = w.entity(ally->victim);
            if (candidate && candidate->alive() && w.hostileTowards(actor, *candidate) &&
                w.distance(actor, *candidate) <= 60.0f && w.lineOfSight(actor, *candidate)) target = candidate;
        }
    }
    if (!target) {
        float best = 48.0f;
        auto consider = [&](const Entity* candidate) {
            if (!candidate || !candidate->alive() || !w.hostileTowards(actor, *candidate)) return;
            const float d = w.distance(actor, *candidate);
            if (d >= best || !w.lineOfSight(actor, *candidate)) return;
            best = d; target = candidate;
        };
        consider(player);
        for (int i = 0; i < kMaxGroup; ++i) consider(w.bot(i));
    }
    if (!target) {
        if (actor.victim) w.stopAttack(actor, nowMs);
        actor.moving = false;
        return;
    }
    if (!actor.victim) w.startAttack(actor, target->guid, nowMs);
    actor.o = std::atan2(target->y - actor.y, target->x - actor.x);

    const uint8_t cls = w.profileOf(actor).cls;
    const float hpFrac = actor.maxHp ? (float)actor.hp / (float)actor.maxHp : 1.0f;
    if (hpFrac < 0.20f && actor.botRole != (uint8_t)Role::Tank && cls != 1) {
        w.stopAttack(actor, nowMs);
        actor.recoveringUntilMs = nowMs + 5000;
        const float dx = actor.x - target->x, dy = actor.y - target->y;
        const float d = std::max(0.1f, std::hypot(dx, dy));
        w.moveEntity(actor, actor.x + dx / d * 8.0f, actor.y + dy / d * 8.0f, nowMs, 1.0f);
        return;
    }

    if (actor.botRole == (uint8_t)Role::Healer) {
        const SpellDef* heal = nullptr;
        const Entity* hurt = nullptr;
        float lowest = 0.70f;
        for (int i = kRaidAlly0; i < kMaxGroup; ++i) {
            const Entity* ally = w.pseudoplayer(i);
            if (!ally || ally == &actor || ally->pseudoGroup != actor.pseudoGroup || !ally->alive() || !ally->maxHp) continue;
            if (w.hostileTowards(actor, *ally)) continue;
            const float f = (float)ally->hp / (float)ally->maxHp;
            if (f >= lowest) continue;
            if (const SpellDef* s = readySpell(w, actor, SpellKind::Heal, ally, nowMs)) {
                lowest = f; hurt = ally; heal = s;
            }
        }
        if (heal && hurt) { w.tryCast(actor, heal->id, hurt->guid, nowMs); return; }
    }

    const float distance = w.distance(actor, *target);
    const SpellDef* damage = nullptr;
    if (actor.botRole == (uint8_t)Role::Caster || actor.botRole == (uint8_t)Role::Dps ||
        actor.botRole == (uint8_t)Role::Healer) {
        damage = readySpell(w, actor, SpellKind::Damage, target, nowMs);
        if (!damage) damage = readySpell(w, actor, SpellKind::Dot, target, nowMs);
    } else {
        damage = readySpell(w, actor, SpellKind::Melee, target, nowMs);
    }
    if (damage && (distance <= (damage->maxRange > 0 ? damage->maxRange + target->boundingRadius : 5.0f))) {
        w.tryCast(actor, damage->id, target->guid, nowMs);
    } else if (!w.inMeleeRange(actor, *target)) {
        w.moveEntity(actor, target->x, target->y, nowMs, 3.5f);
    }
}

}  // namespace offline
}  // namespace w3n

