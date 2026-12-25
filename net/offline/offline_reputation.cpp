// offline_reputation.cpp — WoWVita step 7: reputation, ported from vMaNGOS ReputationMgr / Player.
//
//   - ReputationMgr::Initialize (every faction with a reputation list id, its race / class default flags),
//     GetBaseReputation (FactionEntry::GetIndexFitTo), ReputationToRank (36000 3000 3000 3000 6000 12000 21000 1000),
//     SetOneFactionReputation (-42000 .. 42999, visible, at war at hostile or below), spillover templates
//   - Player::RewardReputation (creature_onkill_reputation: both sides, team-dependent, the rank cap, team factions
//     at half) and CalculateReputationGain (gray kills: 20 %, Rate.Reputation.LowLevel.Kill; quests 5+ levels under:
//     80 / 60 / 40 / 20 %)
//   - GetFactionReactionTo for creatures whose faction has a reputation (at war: neutral at best)
//   - GetReputationPriceDiscount (honored or better: 10 % off at vendors and flight masters)
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr int32_t kRepCap = 42999, kRepBottom = -42000;
constexpr int32_t kPointsInRank[8] = {36000, 3000, 3000, 3000, 6000, 12000, 21000, 1000};
enum : uint8_t { FLAG_VISIBLE = 0x01, FLAG_AT_WAR = 0x02, FLAG_HIDDEN = 0x04, FLAG_INVISIBLE_FORCED = 0x08, FLAG_PEACE_FORCED = 0x10 };
enum : uint8_t { REP_HATED = 0, REP_HOSTILE = 1, REP_UNFRIENDLY = 2, REP_NEUTRAL = 3, REP_FRIENDLY = 4, REP_HONORED = 5 };
uint32_t bitOf(uint32_t v) { return v >= 1 && v <= 32 ? 1u << (v - 1) : 0; }
bool hordeRace(uint8_t r) { return r == 2 || r == 5 || r == 6 || r == 8; }
}  // namespace

uint8_t World::repRankOf(int32_t standing) {
    int32_t limit = kRepCap + 1;
    for (int i = 7; i >= 0; --i) {
        limit -= kPointsInRank[i];
        if (standing >= limit) return (uint8_t)i;
    }
    return 0;
}

int32_t World::baseReputation(const FactionEntryInfo& f) const {
    const int idx = f.indexFor(bitOf(profiles_[0].race), bitOf(profiles_[0].cls));
    return idx >= 0 ? f.base[idx] : 0;
}

void World::initReputation() {
    rep.fill(RepState());
    repChanged.clear();
    repNowVisible.clear();
    if (!data_) return;
    for (const auto& [id, f] : data_->factionEntries) {
        if (f.repListId < 0 || f.repListId >= kRepListMax) continue;
        RepState& s = rep[(size_t)f.repListId];
        s.known = true;
        s.standing = 0;
        const int idx = f.indexFor(bitOf(profiles_[0].race), bitOf(profiles_[0].cls));
        s.flags = idx >= 0 ? (uint8_t)f.flags[idx] : 0;
    }
}

int32_t World::reputationOf(uint32_t factionId) const {
    const FactionEntryInfo* f = data_ ? data_->factionEntry(factionId) : nullptr;
    if (!f || f->repListId < 0 || f->repListId >= kRepListMax) return 0;
    const RepState& s = rep[(size_t)f->repListId];
    return baseReputation(*f) + (s.known ? s.standing : 0);
}

// vMaNGOS ReputationMgr::m_forcedReactions, derived from the player's auras instead of stored:
// HandleForceReaction (aura 139, player only) applies misc value = faction id, amount = rank -
// Scarlet Illusion / Gordok ogre suit / Furbolg form force Friendly (4), the Corrupted Ashbringer's
// own 139 effect forces the Argent Dawn (529) to Hostile (1), the Silithyst flags likewise. On top
// of that the Ashbringer script (spell_item.cpp AshbringerAuraScript, "friendly with Scarlet Crusade
// too") forces faction 56 to its literal rank 7, so it wins over a Scarlet Illusion's 4 while both
// are up and survives the illusion coming off. A forced reaction changes no standing, so
// reputationOf/repRank are untouched. (One party reputation state: companions share the reaction,
// as with every other faction here.)
std::map<uint32_t, uint32_t> World::forcedReactions() const {
    std::map<uint32_t, uint32_t> out;
    if (!player_) return out;
    if (const UnitSpellState* st = spellStateIf(*player_))
        for (int i = 0; i < st->auraCount; ++i)
            for (int k = 0; k < 3; ++k)
                if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 139 && st->auras[i].misc[k] > 0)
                    out[(uint32_t)st->auras[i].misc[k]] = (uint32_t)std::clamp(st->auras[i].amount[k], 0, 7);
    if (hasAura(*player_, 28282)) out[56] = 7;
    return out;
}

int World::repReaction(const Entity& unit) const {
    if (!data_ || unit.objType != 3 || data_->factionEntries.empty()) return -1;
    const FactionTpl* t = data_->factionTpl(unit.faction);
    if (!t || !t->faction) return -1;
    // a forced reaction replaces the standing's rank outright (GetReactionTo checks it first),
    // including for a faction with no reputation list (the Scarlet Crusade)
    const auto forced = forcedReactions();
    if (auto it = forced.find(t->faction); it != forced.end()) return (int)it->second;
    const FactionEntryInfo* f = data_->factionEntry(t->faction);
    if (!f || f->repListId < 0 || f->repListId >= kRepListMax) return -1;
    const RepState& s = rep[(size_t)f->repListId];
    uint8_t r = repRankOf(baseReputation(*f) + (s.known ? s.standing : 0));
    if (s.known && (s.flags & FLAG_AT_WAR)) r = std::min<uint8_t>(r, REP_NEUTRAL);
    return r;
}

bool World::repAtWar(const Entity& unit) const {
    if (!data_ || unit.objType != 3 || data_->factionEntries.empty()) return false;
    const FactionTpl* t = data_->factionTpl(unit.faction);
    if (!t || !t->faction) return false;
    // a forced reaction is the whole reaction (GetReactionTo returns it before the at-war cap):
    // ticking At War does not make a force-friended faction attackable, and a force-hostile one
    // already is through its rank
    if (forcedReactions().count(t->faction)) return false;
    const FactionEntryInfo* f = data_->factionEntry(t->faction);
    if (!f || f->repListId < 0 || f->repListId >= kRepListMax) return false;
    const RepState& s = rep[(size_t)f->repListId];
    return s.known && (s.flags & FLAG_AT_WAR);
}

bool World::modifyReputation(uint32_t factionId, int32_t delta, bool noSpillover) {
    const FactionEntryInfo* f = data_ ? data_->factionEntry(factionId) : nullptr;
    if (!f) return false;
    auto one = [&](const FactionEntryInfo& fe, int32_t d) {
        if (fe.repListId < 0 || fe.repListId >= kRepListMax) return false;
        RepState& s = rep[(size_t)fe.repListId];
        if (!s.known) return false;
        const int32_t base = baseReputation(fe);
        int32_t standing = std::clamp(base + s.standing + d, kRepBottom, kRepCap);
        s.standing = standing - base;
        if (!(s.flags & (FLAG_INVISIBLE_FORCED | FLAG_HIDDEN)) && !(s.flags & FLAG_VISIBLE)) {
            s.flags |= FLAG_VISIBLE;
            repNowVisible.push_back((uint8_t)fe.repListId);
        }
        if (repRankOf(standing) <= REP_HOSTILE && !(s.flags & FLAG_AT_WAR) && !((s.flags & FLAG_PEACE_FORCED) && repRankOf(s.standing) > REP_HATED))
            s.flags |= FLAG_AT_WAR;
        if (std::find(repChanged.begin(), repChanged.end(), (uint8_t)fe.repListId) == repChanged.end()) repChanged.push_back((uint8_t)fe.repListId);
        return true;
    };
    if (!noSpillover) {
        auto sp = data_->repSpillover.find(factionId);
        if (sp != data_->repSpillover.end())
            for (int i = 0; i < 4; ++i) {
                if (!sp->second.faction[i]) continue;
                if (repRank(sp->second.faction[i]) <= sp->second.rank[i])
                    if (const FactionEntryInfo* sf = data_->factionEntry(sp->second.faction[i]))
                        one(*sf, (int32_t)((float)delta * sp->second.rate[i]));
            }
    }
    const bool r = one(*f, delta);
    if (r) emit(SimEvent::Message, player_ ? player_->guid : 0, 0, factionId, delta, 0, 0xF0);   // 0xF0: reputation changed
    if (r) refreshQuestItems();   // (Kalimdor audit: a reputation objective may be met now)
    return r;
}

// Player::CalculateReputationGain: a gain (not a loss) grows by MOD_REPUTATION_GAIN (156: Human Diplomacy +10 %) and,
// for kills, MOD_FACTION_REPUTATION_GAIN (190) of that faction, then the level rate; rand_dither at the end
int32_t World::reputationGain(bool kill, int32_t value, uint32_t faction, float levelRate) {
    if (value <= 0) return value;
    float percent = 100.0f;
    if (player_) {
        percent += auraTypeSum(*player_, 156);
        if (kill)
            if (const UnitSpellState* st = spellStateIf(*player_))
                for (int i = 0; i < st->auraCount; ++i)
                    for (int k = 0; k < 3; ++k)
                        if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 190 && (uint32_t)st->auras[i].misc[k] == faction)
                            percent += (float)st->auras[i].amount[k];
    }
    percent *= levelRate;
    if (percent <= 0.0f) return 0;
    const float f = (float)value * percent / 100.0f;
    int32_t gain = (int32_t)f;
    if (rng_.below(1000) < (uint32_t)((f - (float)gain) * 1000.0f)) ++gain;   // (rand_dither)
    return gain;
}

void World::rewardKillReputation(const Entity& victim) {
    if (!data_ || victim.objType != 3 || victim.petOwner) return;   // (RewardReputation: pets give none since patch 1.10)
    auto it = data_->onKillRep.find(victim.entry);
    if (it == data_->onKillRep.end()) return;
    const OnKillRep& r = it->second;
    const bool horde = hordeRace(profiles_[0].race);
    const int pl = player_ ? player_->level : profiles_[0].level;   // MaNGOS::XP::GetGrayLevel
    const int grayLevel = pl <= 5 ? 0 : pl <= 39 ? pl - 5 - pl / 10 : pl - 1 - pl / 5;
    for (int k = 0; k < 2; ++k) {
        if (!r.faction[k] || (r.teamDependent && (k == 0 ? horde : !horde))) continue;
        // CalculateReputationGain (REPUTATION_SOURCE_KILL): a gray creature gives 20 % (Rate.Reputation.LowLevel.Kill)
        const int32_t gain = reputationGain(true, r.value[k], r.faction[k], victim.level <= grayLevel ? 0.2f : 1.0f);
        const FactionEntryInfo* f = data_->factionEntry(r.faction[k]);
        if (!f) continue;
        if (repRank(r.faction[k]) <= r.maxRank[k]) modifyReputation(r.faction[k], gain);
        if (r.teamAward[k] && f->team) modifyReputation(f->team, gain / 2, true);   // the team's faction: half
    }
}

void World::rewardQuestReputation(uint32_t questId, uint16_t questLevel) {
    if (!data_) return;
    auto it = data_->questRep.find(questId);
    if (it == data_->questRep.end()) return;
    const uint16_t level = player_ ? player_->level : profiles_[0].level;
    for (int k = 0; k < 5; ++k) {
        const uint32_t fac = it->second.rewFaction[k];
        int32_t v = it->second.rewValue[k];
        if (!fac || !v) continue;
        if (v > 0) {   // CalculateReputationGain (REPUTATION_SOURCE_QUEST): 5 levels over the quest, 20 % less a level
            const int diff = level >= questLevel + 5 ? level - questLevel - 5 : 0;
            static const float kRate[5] = {1.0f, 0.8f, 0.6f, 0.4f, 0.2f};
            v = reputationGain(false, v, fac, kRate[std::min(diff, 4)]);
        }
        modifyReputation(fac, v);
    }
}

float World::repPriceMod(const Entity& npc) const {
    const FactionTpl* t = data_ ? data_->factionTpl(npc.faction) : nullptr;
    if (!t || !t->faction) return 1.0f;
    return repRank(t->faction) >= REP_HONORED ? 0.9f : 1.0f;   // (honor ranks: no PvP offline)
}

bool World::repAllowsItem(uint32_t item) const {
    if (!data_) return true;
    auto it = data_->itemRep.find(item);
    return it == data_->itemRep.end() || repRank(it->second.faction) >= it->second.rank;
}

bool World::repAllowsQuest(uint32_t questId) const {
    if (!data_) return true;
    auto it = data_->questRep.find(questId);
    if (it == data_->questRep.end()) return true;
    const QuestRep& r = it->second;
    if (r.minFaction && reputationOf(r.minFaction) < r.minValue) return false;
    if (r.maxFaction && reputationOf(r.maxFaction) >= r.maxValue) return false;
    return true;
}

// Forced reactions on/off (vMaNGOS HandleForceReaction / AshbringerAuraScript apply/remove, polled on
// the activation cadence since equip auras have no apply hook here; repReaction itself reads the auras
// live, so hostility flips at once and this only stops fights and tells the client): when a faction
// becomes forced Friendly or better, its creatures stop attacking the party and drop their threat on
// it, and the party stops attacking them (Unit::StopAttackFaction); on removal vMaNGOS stops attacks
// only if the real rank is Friendly or better - a faction with no reputation list (the Scarlet
// Crusade) has nothing to stop, it is simply hostile again through repReaction. Either way the client
// is told the whole list changed (event flag 0xEF -> SMSG_SET_FORCED_REACTIONS).
void World::forcedReactionTick(uint32_t nowMs) {
    const std::map<uint32_t, uint32_t> now = forcedReactions();
    if (now == forcedReactionsSent_) return;
    std::vector<uint32_t> stopFactions;
    for (const auto& [faction, rank] : now) {
        auto was = forcedReactionsSent_.find(faction);
        if (rank >= REP_FRIENDLY && (was == forcedReactionsSent_.end() || was->second != rank))
            stopFactions.push_back(faction);
    }
    for (const auto& [faction, rank] : forcedReactionsSent_) {
        if (now.count(faction) || !data_) continue;
        const FactionEntryInfo* f = data_->factionEntry(faction);
        if (f && f->repListId >= 0 && f->repListId < kRepListMax && repRank(faction) >= REP_FRIENDLY)
            stopFactions.push_back(faction);
        (void)rank;
    }
    forcedReactionsSent_ = now;
    if (!stopFactions.empty() && data_) {
        auto ofFaction = [&](const Entity& e) {
            if (e.objType != 3) return false;
            const FactionTpl* ft = data_->factionTpl(e.faction);
            return ft && std::find(stopFactions.begin(), stopFactions.end(), ft->faction) != stopFactions.end();
        };
        auto partySide = [&](uint64_t guid) {
            const Entity* e = entity(guid);
            if (!e) return false;
            const Entity& side = sideOf(*e);
            return side.self || side.bot;
        };
        for (Entity& e : pool_) {
            if (!e.used) continue;
            if (ofFaction(e)) {
                for (int i = 0; i < e.threatCount;) {
                    if (partySide(e.threat[i].who)) e.threat[i] = e.threat[--e.threatCount];
                    else ++i;
                }
                if (e.victim && partySide(e.victim)) stopAttack(e, nowMs);
            } else if ((e.self || e.bot) && e.victim) {
                if (const Entity* v = entity(e.victim); v && ofFaction(*v)) stopAttack(e, nowMs);
            }
        }
    }
    emit(SimEvent::Message, player_ ? player_->guid : 0, 0, 0, (int32_t)now.size(), 0, 0xEF);
}

}  // namespace offline
}  // namespace w3n
