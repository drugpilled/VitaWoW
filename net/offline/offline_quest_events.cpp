// offline_quest_events.cpp — WoWVita batch I: quest events only ScriptDev's C++ runs, ported by hand (src/scripts):
//   - Kirtonos the Herald (Scholomance, GOOpen_brazier_herald): the Brazier of the Herald, used, calls Kirtonos
//   - Earthen Arise (go_resonite_cask): the Resonite Cask, used, calls Goggeroc
//   - WANTED: Murkdeep! (Darkshore, at_murloc_camp): the murloc camp's bonfire, reached with the quest, calls Murkdeep
//     and two of his warriors
//   - The Affray (The Barrens, at_twiggy_flathead / npc_twiggy_flathead): the ring, entered with the quest - six
//     challengers come at you one at a time, then Big Will
//   - Plagued Lands (Darkshore, npc_rabid_thistle_bear): the Thistle Bear trap's spell on a Rabid Thistle Bear - it is
//     captured (Captured Rabid Thistle Bear, the quest's credit) and follows you for 500 s
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t GO_BRAZIER_HERALD = 175564, GO_RESONITE_CASK = 178145;
constexpr uint32_t NPC_KIRTONOS = 10506, NPC_GOGGEROC = 11920, NPC_MURKDEEP = 10323, NPC_MURLOC_WARRIOR = 2205,
                   NPC_MURLOC_HUNTER = 2206, NPC_TWIGGY = 6248, NPC_BIG_WILL = 6238, NPC_AFFRAY_CHALLENGER = 6240,
                   NPC_RABID_THISTLE_BEAR = 2164, NPC_CAPTURED_BEAR = 11836;
constexpr uint32_t AT_MURKDEEP = 1966, AT_TWIGGY = 522;
constexpr uint32_t QUEST_MURKDEEP = 4740, QUEST_AFFRAY = 1719;
constexpr uint32_t SPELL_TRAPPED_BEAR = 9439;
constexpr int32_t SAY_TWIGGY_BEGIN = 2301, SAY_TWIGGY_FRAY = 2318, SAY_TWIGGY_DOWN = 2355, SAY_TWIGGY_OVER = 2320,
                  SAY_BIG_WILL_READY = 2421;
constexpr float kChallenger[6][4] = {{-1683.0f, -4326.0f, 2.79f, 0.00f}, {-1682.0f, -4329.0f, 2.79f, 0.00f},
                                     {-1683.0f, -4330.0f, 2.79f, 0.00f}, {-1680.0f, -4334.0f, 2.79f, 1.49f},
                                     {-1674.0f, -4326.0f, 2.79f, 3.49f}, {-1677.0f, -4334.0f, 2.79f, 1.66f}};
constexpr uint32_t FACTION_FRIENDLY = 35, FACTION_MONSTER = 16, UF_FACTION = 35;
}  // namespace

Entity* World::nearestAlive(uint32_t entry, float x, float y, float range) {
    Entity* best = nullptr;
    float bd = range * range;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != entry || !e.alive()) continue;
        const float d = (e.x - x) * (e.x - x) + (e.y - y) * (e.y - y);
        if (d <= bd) { bd = d; best = &e; }
    }
    return best;
}

void World::setFactionOf(Entity& e, uint32_t faction) {
    e.faction = faction;
    emit(SimEvent::UnitField, e.guid, 0, UF_FACTION, faction, 0, 0);
}

void World::sendAt(Entity& e, Entity& who) {   // (a summon goes for the player)
    e.victim = e.target = who.guid;
    addThreat(e, who.guid, 10);
}

bool World::questEventObject(Entity& go, uint32_t nowMs) {
    if (!player_) return false;
    if (inst_.map) dungeonEventObject(go, nowMs);   // (Stratholme's postboxes ...)
    if (ekQuestObject(go, nowMs)) return true;      // (the Eastern Kingdoms audit: Lard's Picnic Basket ...)
    if (mobsObject(go, nowMs)) return true;         // (parity scripts: the Panther Cage ...)
    // Of Forgotten Memories (5781): disturbing the grave calls Mercutio and three Crypt Robbers.
    if (go.entry == 177240) {
        if (!questInLog(5781) || questComplete(5781) || !player_->alive()) return true;
        // Do not duplicate an active encounter or replace an unlooted corpse.
        for (const Entity& e : pool_) {
            if (!e.used || e.objType != 3 || (e.entry != 11886 && e.entry != 11887)) continue;
            if (std::hypot(e.x - go.x, e.y - go.y) < 60.0f && (e.alive() || e.entry == 11886)) return true;
        }
        if (Entity* m = summonCreature(11886, go.x + 3.0f, go.y, go.z, go.o, 300000, nowMs)) {
            sendAt(*m, *player_);
            for (int i = 0; i < 3; ++i)
                if (Entity* a = summonCreature(11887, go.x + 4.0f, go.y + (i - 1) * 2.0f, go.z, go.o, 300000, nowMs))
                    sendAt(*a, *player_);
        }
        return true;
    }
    if (go.entry == GO_BRAZIER_HERALD) {
        // GOOpen_brazier_herald (remainders 46): once called (IN_PROGRESS) or killed (DONE) the
        // brazier does nothing - he could be re-summoned after his death before; a wipe sets
        // FAIL through his database script and the brazier resets. The gate shuts on the call
        // (instance_scholomance TYPE_KIRTONOS) and the screech sounds.
        const uint32_t kirtonos = inst_.map == 289 ? instData(7) : 0;
        if (kirtonos == 1 || kirtonos == 3) return true;
        if (nearestAlive(NPC_KIRTONOS, go.x, go.y, 200.0f)) return true;
        if (inst_.map == 289) setInstData(7, 1, nowMs);
        emit(SimEvent::PlaySound, go.guid, 0, 557, 1, 0, 0);   // SOUND_SCREECH, at the brazier
        if (Entity* k = summonCreature(NPC_KIRTONOS, 315.028f, 70.53845f, 102.1496f, 0.3859715f, 900000, nowMs)) k->keepFar = true;
        return true;
    }
    if (go.entry == GO_RESONITE_CASK) {
        if (nearestAlive(NPC_GOGGEROC, go.x, go.y, 60.0f)) return true;
        if (Entity* g = summonCreature(NPC_GOGGEROC, go.x + 2.0f, go.y, go.z, go.o, 300000, nowMs)) sendAt(*g, *player_);
        return true;
    }
    return false;
}

// Field Repair Bot 74A (go_field_repair_bot_74A): a 300-engineer who does not know the bot yet
// learns it from one standing deployed. The deployed bot is a creature, not an object - spell
// 22700 is SUMMON_WILD (41) of creature 14337 (gossip/vendor/repair flags, template and spells
// already in the shipped pack) - so the teach hook belongs on its gossip hello, where the D4
// pass had it on object use and it could never fire.
void World::repairBotHello(Entity& bot, uint32_t nowMs) {
    if (!player_ || bot.entry != 14337 || !bot.alive() || !player_->alive()) return;
    const auto eng = skills().find(202);   // SKILL_ENGINEERING, base value (GetSkillValueBase)
    if (eng != skills().end() && eng->second.value >= 300 && !knowsWholeSpell(22704))
        castSpell(*player_, 22864, player_->guid, nullptr, nowMs, true, 0);
}

void World::questEventAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (!player_ || !player_->alive()) return;
    if (inst_.map) dungeonEventAreaTrigger(id, nowMs);   // (the Ring of Law)
    kalimdorAreaTrigger(id, nowMs);   // (Kalimdor audit: the Twilight Grove)
    ekAreaTriggerWorld(id, nowMs);    // (EK audit: Huldar and Miran's ambush)
    if (id == AT_MURKDEEP && questInLog(QUEST_MURKDEEP) && !questComplete(QUEST_MURKDEEP)) {
        if (nearestAlive(NPC_MURKDEEP, 4984.772f, 596.975f, 120.0f)) return;
        if (Entity* m = summonCreature(NPC_MURKDEEP, 4984.772f, 596.975f, -1.172f, 0, 1800000, nowMs)) sendAt(*m, *player_);
        if (Entity* a = summonCreature(NPC_MURLOC_WARRIOR, 4989.618f, 599.530f, -1.291f, 0, 600000, nowMs)) sendAt(*a, *player_);
        if (Entity* b = summonCreature(NPC_MURLOC_HUNTER, 4979.620f, 593.845f, -0.881f, 0, 600000, nowMs)) sendAt(*b, *player_);
        return;
    }
    if (id == AT_TWIGGY && questInLog(QUEST_AFFRAY) && !questComplete(QUEST_AFFRAY) && !affray_.active) {
        Entity* tw = nearestAlive(NPC_TWIGGY, player_->x, player_->y, 60.0f);
        if (!tw) return;
        affray_ = Affray();
        affray_.active = true;
        affray_.twiggy = tw->guid;
        aiSay(*tw, SAY_TWIGGY_BEGIN, -1, nullptr);
        for (int i = 0; i < 6; ++i)
            if (Entity* c = summonCreature(NPC_AFFRAY_CHALLENGER, kChallenger[i][0], kChallenger[i][1], kChallenger[i][2], kChallenger[i][3], 600000, nowMs)) {
                setFactionOf(*c, FACTION_FRIENDLY);
                affray_.challengers[i] = c->guid;
            }
        affray_.nextMs = nowMs + 5000;
    }
}

void World::questEventSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs) {
    // npc_sickly_critter (Curing the Sick): Apply Salve on a Sickly Deer/Gazelle - it bolts, and
    // 1.5 s later it is cured (the cured entry and model follow the player's team, not the critter:
    // Alliance a deer, Horde a gazelle), credited then, gone at 10 s. Once only (m_bIsHit).
    if (spell == 19512 && caster.self && target.alive() && (target.entry == 12298 || target.entry == 12296)) {
        bool already = false;
        for (const auto& sk : ekq_.sickly) already = already || sk.guid == target.guid;
        if (!already) {
            const uint8_t race = profiles_[0].race;
            const bool horde = race == 2 || race == 5 || race == 6 || race == 8;
            EkQuests::Sickly sk;
            sk.guid = target.guid; sk.cureAt = nowMs + 1500; sk.goneAt = nowMs + 10000;
            sk.cured = horde ? 12297 : 12299;         // NPC_CURED_GAZELLE / NPC_CURED_DEER
            sk.display = horde ? 1547 : 347;          // MODEL_CURED_GAZELLE / MODEL_CURED_DEER
            ekq_.sickly.push_back(sk);
            target.victim = target.target = 0; target.threatCount = 0;
            Brain& b = brain(target, nowMs);          // MoveFleeing(player)
            const float ang = std::atan2(target.y - caster.y, target.x - caster.x);
            b.seekAssist = false; b.fleePause = false;
            b.fleeX = target.x + std::cos(ang) * 25.0f;
            b.fleeY = target.y + std::sin(ang) * 25.0f;
            b.fleeUntilMs = nowMs + 10000;
        }
    }
    if (spell == 26374 && target.entry == 15467 && target.alive())   // boss_omen SpellHit: Elune's Candle makes Omen hurt himself (Self Damage)
        castSpell(target, 26544, target.guid, nullptr, nowMs, true);
    if (spell == SPELL_TRAPPED_BEAR && target.entry == NPC_RABID_THISTLE_BEAR && caster.self && target.alive()) {
        target.entry = NPC_CAPTURED_BEAR;   // UpdateEntry: captured, on the player's side, follows a while
        emit(SimEvent::UnitField, target.guid, 0, 3, NPC_CAPTURED_BEAR, 0, 0);   // OBJECT_FIELD_ENTRY
        setFactionOf(target, FACTION_FRIENDLY);
        target.victim = target.target = 0;
        target.threatCount = 0;
        for (Entity& o : pool_) if (o.used && o.victim == target.guid) o.victim = 0;
        questCredit(NPC_CAPTURED_BEAR, target.guid);
        target.scriptFollowTarget = caster.guid;   // MoveFollow: it trails you back to Tharnariun Treetender
        target.despawnMs = nowMs + 500000;
        target.summoned = true;
    }
}

void World::tickQuestEvents(uint32_t nowMs) {
    if (!affray_.active) return;
    Entity* tw = entity(affray_.twiggy);
    if (!player_ || !tw || !player_->alive() || !questInLog(QUEST_AFFRAY)) { affray_.active = false; return; }
    if (nowMs < affray_.nextMs) return;
    if (affray_.stage < 6) {   // the next challenger, once the last is down (or 25 s on)
        Entity* cur = affray_.stage > 0 ? entity(affray_.challengers[affray_.stage - 1]) : nullptr;
        if (cur && cur->alive() && nowMs < affray_.stageMs + 25000) { affray_.nextMs = nowMs + 1000; return; }
        if (affray_.stage > 0 && (!cur || !cur->alive())) aiSay(*tw, SAY_TWIGGY_DOWN, -1, nullptr);
        Entity* c = entity(affray_.challengers[affray_.stage]);
        if (c && c->alive()) { aiSay(*tw, SAY_TWIGGY_FRAY, -1, nullptr); setFactionOf(*c, FACTION_MONSTER); sendAt(*c, *player_); }
        ++affray_.stage;
        affray_.stageMs = nowMs;
        affray_.nextMs = nowMs + 2500;
        return;
    }
    if (affray_.stage == 6) {   // all of them done: Big Will
        bool any = false;
        for (uint64_t g : affray_.challengers) if (const Entity* c = entity(g)) any = any || c->alive();
        if (any) { affray_.nextMs = nowMs + 1000; return; }
        if (Entity* w = summonCreature(NPC_BIG_WILL, -1713.79f, -4342.09f, 6.05f, 6.15f, 300000, nowMs)) {
            setFactionOf(*w, FACTION_FRIENDLY);
            affray_.bigWill = w->guid;
        }
        affray_.stage = 7;
        affray_.nextMs = nowMs + 15000;
        return;
    }
    Entity* w = entity(affray_.bigWill);
    if (affray_.stage == 7) {
        if (w && w->alive()) { aiSay(*w, SAY_BIG_WILL_READY, -1, nullptr); setFactionOf(*w, FACTION_MONSTER); sendAt(*w, *player_); }
        affray_.stage = 8;
        affray_.nextMs = nowMs + 1000;
        return;
    }
    if (!w || !w->alive()) {   // Big Will is down (the quest's kill credit is his death)
        aiSay(*tw, SAY_TWIGGY_OVER, -1, nullptr);
        affray_.active = false;
        return;
    }
    affray_.nextMs = nowMs + 1000;
}

}  // namespace offline
}  // namespace w3n
