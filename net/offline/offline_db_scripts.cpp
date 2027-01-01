// batch B: vMaNGOS's database scripts beyond the creature AI (ScriptMgr: event_scripts, gossip_scripts,
// quest_start_scripts, quest_end_scripts, spell_scripts, gameobject_scripts, creature_movement_scripts), the
// conditions table (ConditionEntry::Meets), escorts (npc_escortAI over script_waypoint) and spell-cast quest
// objectives (Player::CastedCreatureOrGO).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <ctime>

#include "offline_core.hpp"
#include "offline_options.hpp"   // g_realm.respawn (the escort despawn timer)

namespace w3n {
namespace offline {

namespace {
inline float d2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
bool compare(int64_t have, int64_t want, int32_t how) { return how == 0 ? have == want : how == 1 ? have >= want : how == 2 ? have <= want : false; }
uint32_t teamOf(uint8_t race) { return (race == 1 || race == 3 || race == 4 || race == 7) ? 469u : 67u; }
constexpr float kEscortMaxPlayerDist = 100.0f;   // DEFAULT_MAX_PLAYER_DISTANCE
constexpr float kEscortAssistDist = 40.0f;       // DEFAULT_MAX_ASSIST_DISTANCE
// IsWithinDistInMap's default: 3D, less both bounding radii - a party 100 yd straight above the
// escortee (a cliff, a bridge) is out of range, where a 2D check kept the escort alive
bool escortWithin(const Entity& a, const Entity& b, float dist) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz) - a.boundingRadius - b.boundingRadius <= dist;
}
}  // namespace

// ---------------------------------------------------------------- conditions
bool World::conditionMet(uint32_t id, const Entity* target, const Entity* source, int depth) const {
    if (!id || !data_) return true;
    auto it = data_->conditions.find(id);
    if (it == data_->conditions.end() || depth > 8) return true;   // (a condition the pack lacks: no gate)
    const ConditionDef& c = it->second;
    if (c.flags & 0x2) std::swap(target, source);   // CONDITION_FLAG_SWAP_TARGETS
    const Entity* pl = target && target->self ? target : source && source->self ? source : nullptr;
    const CharacterProfile& pr = profiles_[0];
    auto sub = [&](int32_t v) { return conditionMet((uint32_t)v, target, source, depth + 1); };
    bool r = true;
    switch (c.type) {
        case -3: r = !sub(c.v[0]); break;   // NOT
        case -2: r = (c.v[0] && sub(c.v[0])) || (c.v[1] && sub(c.v[1])) || (c.v[2] && sub(c.v[2])) || (c.v[3] && sub(c.v[3])); break;   // OR
        case -1: r = sub(c.v[0]) && sub(c.v[1]) && (!c.v[2] || sub(c.v[2])) && (!c.v[3] || sub(c.v[3])); break;  // AND
        case 0: r = true; break;
        case 1: r = target && hasAuraFrom(*target, (uint32_t)c.v[0]); break;                                     // AURA
        case 2: case 23: r = pl && countPlayerItem((uint32_t)c.v[0], c.type == 23) >= (uint32_t)std::max(1, c.v[1]); break;   // ITEM / ITEM_WITH_BANK
        case 3: r = pl && std::find(pr.equipment.begin(), pr.equipment.end(), (uint32_t)c.v[0]) != pr.equipment.end(); break;
        case 4: r = zoneId == (uint32_t)c.v[0] || areaId == (uint32_t)c.v[0]; break;                             // AREAID
        case 5: r = pl && repRank((uint32_t)c.v[0]) >= (uint32_t)c.v[1]; break;                                  // REPUTATION_RANK_MIN
        case 30: r = pl && repRank((uint32_t)c.v[0]) <= (uint32_t)c.v[1]; break;                                 // ..._MAX
        case 6: r = pl && teamOf(pr.race) == (uint32_t)c.v[0]; break;                                           // TEAM
        case 7: r = pl && skillValue((uint16_t)c.v[0]) >= (uint32_t)std::max(1, c.v[1]); break;                 // SKILL
        case 29: {                                                                                               // SKILL_BELOW
            const uint32_t v = pl ? skillValue((uint16_t)c.v[0]) : 0;
            r = c.v[1] == 1 ? v == 0 : (v > 0 && v < (uint32_t)c.v[1]);
            break;
        }
        case 8: { const QuestDef* q = data_ ? data_->quest((uint32_t)c.v[0]) : nullptr;                          // QUESTREWARDED: GetQuestRewardStatus is
                  r = questDone((uint32_t)c.v[0]) && !(q && (q->flags & kQuestRepeatable)); break; }              // always false for a repeatable quest
        case 9: r = questInLog((uint32_t)c.v[0]) && !questFailed((uint32_t)c.v[0]) && (c.v[1] == 1 ? !questComplete((uint32_t)c.v[0]) : c.v[1] == 2 ? questComplete((uint32_t)c.v[0]) : true); break;   // QUESTTAKEN (value2: 1 incomplete, 2 complete - was inverted; IsCurrentQuest excludes failed)
        case 22: { const QuestDef* q = data_ ? data_->quest((uint32_t)c.v[0]) : nullptr;                         // QUEST_NONE
                   r = !questInLog((uint32_t)c.v[0]) && !(questDone((uint32_t)c.v[0]) && !(q && (q->flags & kQuestRepeatable))); break; }
        case 19: { const QuestDef* q = data_->quest((uint32_t)c.v[0]); r = q && questBlock(*q) == QuestOk; break; }   // QUESTAVAILABLE
        case 11: {   // SAVED_VARIABLE (index, value, 0 == / 1 >= / 2 <=; SET_SERVER_VARIABLE writes it)
            auto v = savedVariables_.find((uint32_t)c.v[0]);
            const int64_t have = v == savedVariables_.end() ? 0 : (int64_t)v->second;
            r = c.v[2] == 0 ? have == c.v[1] : c.v[2] == 1 ? have >= c.v[1] : c.v[2] == 2 ? have <= c.v[1] : false;
            break;
        }
        case 12: r = gameEventActive((uint16_t)c.v[0]); break;   // ACTIVE_GAME_EVENT (WoWVita: the holidays, offline_events.cpp)
        case 26: r = holidayActive((uint16_t)c.v[0]); break;     // ACTIVE_HOLIDAY
        case 14: r = pl && (!c.v[0] || ((1u << (pr.race - 1)) & (uint32_t)c.v[0])) && (!c.v[1] || ((1u << (pr.cls - 1)) & (uint32_t)c.v[1])); break;
        case 15: r = target && compare(target->level, c.v[0], c.v[1]); break;                                   // LEVEL
        case 16: r = source && (source->entry == (uint32_t)c.v[0] || (c.v[1] && source->entry == (uint32_t)c.v[1]) ||
                                (c.v[2] && source->entry == (uint32_t)c.v[2]) || (c.v[3] && source->entry == (uint32_t)c.v[3])); break;
        case 17: r = pl && (knowsSpell(*pl, (uint32_t)c.v[0]) == (c.v[1] == 0)); break;                           // SPELL
        case 20: case 21: {                                                                                      // NEARBY_CREATURE / _GAMEOBJECT
            r = false;
            const Entity* from = target ? target : source;
            if (!from) break;
            const float range = (float)std::max(1, c.v[1]);
            if (c.type == 20) {
                for (const Entity& o : pool_)
                    if (o.used && o.objType == 3 && o.entry == (uint32_t)c.v[0] && (c.v[2] ? true : o.alive()) && (!c.v[3] || &o != from) &&
                        d2(o.x, o.y, from->x, from->y) <= range) { r = true; break; }
            } else {
                for (const Entity& o : goPool_)
                    if (o.used && o.entry == (uint32_t)c.v[0] && d2(o.x, o.y, from->x, from->y) <= range) { r = true; break; }
            }
            break;
        }
        case 24: r = compare(10, c.v[0], c.v[1]); break;            // WOW_PATCH: 1.12 (10)
        case 25: {                                                  // ESCORT: a FAILURE condition - true when source/target dead or too far (was inverted)
            r = false;
            if ((c.v[0] & 1) && source && !source->alive()) r = true;
            if ((c.v[0] & 2) && target && !target->alive()) r = true;
            if (c.v[1] && source && target && d2(source->x, source->y, target->x, target->y) > (float)c.v[1]) r = true;
            break;
        }
        case 27: {   // GENDER: the TARGET's gender (Conditions.cpp), not the player's - the pack's rows
                     // carry SWAP_TARGETS, so the target is the NPC being talked to. A player/companions
                     // profile carries theirs; a creature's is female exactly when FGEN names its entry
                     // (creature_display_info_addon gender 1; a gender-2 "none" model reads male here,
                     // as the pack carries no third value).
            r = false;
            if (target) {
                uint32_t gender = data_->femaleCreatures.count(target->entry) ? 1u : 0u;
                if (target->self || target->bot) gender = profileOf(*target).gender;
                r = gender == (uint32_t)c.v[0];
            }
            break;
        }
        case 28: r = target && (target->self || target->bot || target->playerLike || (c.v[0] && target->petOwner)); break;   // IS_PLAYER (value1: player-owned counts too)
        case 33: r = currentMap() == (uint32_t)c.v[0]; break;       // MAP_ID
        case 37: r = source && target && lineOfSight(*source, *target); break;
        case 38: r = source && target && compare((int64_t)distance(*source, *target), c.v[0], c.v[1]); break;
        case 39: r = target && target->moving; break;
        case 41: r = target && target->maxHp && compare((int64_t)target->hp * 100 / (int64_t)target->maxHp, c.v[0], c.v[1]); break;
        case 42: {   // MANA_PERCENT: mana only - a rage/energy unit has 0 % mana, not its rage percent
            const int64_t pct = target && target->powerType == 0 && target->maxPower
                ? (int64_t)target->power * 100 / (int64_t)target->maxPower : 0;
            r = target && compare(pct, c.v[0], c.v[1]);
            break;
        }
        case 43: r = target && inCombatWith(*target); break;   // IS_IN_COMBAT: the threat lists, not just the swing target
        case 45: r = pl && botCount() > 0; break;                   // IS_IN_GROUP (the companions)
        case 46: r = target && target->alive(); break;
        case 35: {                                                   // MAP_EVENT_DATA (event, index, value, 0 == / 1 >= / 2 <=)
            auto ev = mapEvents_.find((uint32_t)c.v[0]);
            if (ev == mapEvents_.end()) { r = false; break; }
            auto d = ev->second.data.find((uint32_t)c.v[1]);
            const int64_t have = d == ev->second.data.end() ? 0 : (int64_t)d->second;
            r = c.v[3] == 0 ? have == c.v[2] : c.v[3] == 1 ? have >= c.v[2] : c.v[3] == 2 ? have <= c.v[2] : false;
            break;
        }
        case 36: r = mapEvents_.count((uint32_t)c.v[0]) != 0; break;   // MAP_EVENT_ACTIVE
        case 47: {                                                   // MAP_EVENT_TARGETS: every extra target (still around) meets the condition
            auto ev = mapEvents_.find((uint32_t)c.v[0]);
            r = true;
            if (ev != mapEvents_.end())
                for (const MapEventTarget& t : ev->second.targets) {
                    const Entity* o = entity(t.guid);
                    if (o && !conditionMet((uint32_t)c.v[1], o, source, depth + 1)) { r = false; break; }
                }
            break;
        }
        case 52: {                                                   // DB_GUID
            r = false;
            if (source && source->objType == 5 && source->goSpawn >= 0 && (size_t)source->goSpawn < data_->goSpawnGuid.size()) {
                const uint32_t g = data_->goSpawnGuid[(size_t)source->goSpawn];
                for (int k = 0; k < 4; ++k) r = r || (c.v[k] && g == (uint32_t)c.v[k]);
            } else if (source && source->objType == 3 && !source->summoned) {
                const uint32_t idx = (uint32_t)(source->guid & 0xFFFFFF);
                if (idx >= 1 && idx <= data_->spawnExtra.size()) {
                    const uint32_t g = data_->spawnExtra[idx - 1].guid;
                    for (int k = 0; k < 4; ++k) r = r || (c.v[k] && g == (uint32_t)c.v[k]);
                }
            }
            break;
        }
        case 10: {   // AD_COMMISSION_AURA: an aura with the Argent Dawn commission visual (3580)
            r = false;
            if (target) if (const UnitSpellState* st = spellStateIf(*target))
                for (int i = 0; i < st->auraCount && !r; ++i)
                    if (const SpellInfo* si = data_->spellInfo(st->auras[i].spell)) r = si->visual == 3580;
            break;
        }
        case 40:   // HAS_PET
            r = false;
            if (target) for (const Entity& o : pool_)
                if (o.used && o.alive() && o.petOwner && o.petOwner == target->guid) { r = true; break; }
            break;
        case 44: {   // REACTION: target's reaction to source (reputation rank; faction hostility otherwise)
            int rank = -1;
            if (source && source->objType == 3) rank = repReaction(*source);
            if (rank < 0 && source && target) rank = hostileTowards(*source, *target) ? 1 : factionFriendly(source->faction, target->faction) ? 4 : 3;
            r = rank >= 0 && compare(rank, c.v[0], c.v[1]);
            break;
        }
        case 53: {   // LOCAL_TIME: between value1:value2 and value3:value4
            const std::time_t raw = std::time(nullptr);
            const std::tm* lt = std::localtime(&raw);
            r = lt && lt->tm_hour >= c.v[0] && (lt->tm_hour > c.v[0] || lt->tm_min >= c.v[1]) &&
                lt->tm_hour <= c.v[2] && (lt->tm_hour < c.v[2] || lt->tm_min <= c.v[3]);
            break;
        }
        case 55: r = target && target->objType == 5 && (int32_t)target->goState == c.v[0]; break;   // GO_STATE
        case 56: {   // NEARBY_PLAYER: value1 0 any / 1 hostile / 2 friendly (to the target), within value2
            r = false;
            const Entity* from = target ? target : source;
            if (from && player_ && d2(player_->x, player_->y, from->x, from->y) <= (float)std::max(1, c.v[1]))
                r = c.v[0] == 0 || (c.v[0] == 1 ? hostileTowards(*from, *player_)
                                                : c.v[0] == 2 && factionFriendly(from->faction, player_->faction));
            break;
        }
        case 59: {   // AREA_EXPLORED: the area's explore bit in PLAYER_EXPLORED_ZONES
            if (data_->areas.empty()) { r = true; break; }   // (an old pack without area data: no gate)
            const WorldData::AreaInfo* a = data_->areaInfo((uint32_t)c.v[0]);
            r = pl && a && a->exploreBit < 64 * 32 &&
                (pr.explored[a->exploreBit / 32] & (1u << (a->exploreBit % 32))) != 0;
            break;
        }
        case 48: r = target && target->objType == 5 && target->used && (!target->hidden || target->goType == 8); break;   // OBJECT_IS_SPAWNED (a hidden spell focus is there)
        case 49:   // OBJECT_LOOT_STATE: vMaNGOS GO_READY 1 / GO_ACTIVATED 2 / GO_JUST_DEACTIVATED 3;
                   // the pack-side state is one less (0 ready / 1 activated / 2 restocking)
            r = target && target->objType == 5 && (int32_t)target->goLootState + 1 == c.v[0];
            break;
        case 50: {   // OBJECT_FIT_CONDITION: the gameobject with this database guid meets a condition
            r = false;
            for (const Entity& go : goPool_)
                if (go.used && go.goSpawn >= 0 && (size_t)go.goSpawn < data_->goSpawnGuid.size() &&
                    data_->goSpawnGuid[(size_t)go.goSpawn] == (uint32_t)c.v[0]) {
                    r = conditionMet((uint32_t)c.v[1], &go, source, depth + 1);
                    break;
                }
            break;
        }
        case 51: r = pl && compare(0, c.v[0], c.v[1]); break;   // PVP_RANK: no honor ranks offline, rank 0 is the truth
        case 31: {   // HAS_FLAG: the source's update field carries the flag (Conditions.cpp: any field
                     // past OBJECT_FIELD_ENTRY, so field <= 3 is always false). Every field the sim
                     // keeps is answered from that state, as the create block writes it; a field the
                     // sim does not keep (aura slots, item fields...) reads false, never a guess.
            r = false;
            if (source && c.v[0] > 3) {
                const Entity& e = *source;
                uint32_t field = 0;
                bool known = true;
                if (e.objType == 5) {   // a gameobject's fields
                    switch (c.v[0]) {
                        case 9: field = e.goFlags; break;             // GAMEOBJECT_FLAGS
                        case 14: field = e.goState; break;            // GAMEOBJECT_STATE
                        case 19: field = goDynFlags(e); break;        // GAMEOBJECT_DYN_FLAGS
                        case 21: field = e.goType; break;             // GAMEOBJECT_TYPE_ID
                        default: known = false; break;
                    }
                } else {
                    const CharacterProfile* prof = (e.self || e.bot) ? &profileOf(e) : nullptr;
                    switch (c.v[0]) {
                        case 6: case 7: case 8: case 9: {   // UNIT_FIELD_CHARM / UNIT_FIELD_SUMMON: the held creature / pet
                            uint64_t held = 0;
                            for (const Entity& o : pool_)
                                if (o.used && o.alive() && ((c.v[0] < 8 && o.charmedBy == e.guid) ||
                                    (c.v[0] >= 8 && o.petOwner == e.guid && o.petKind == 1))) { held = o.guid; break; }
                            field = (uint32_t)(c.v[0] % 2 ? held >> 32 : held);
                            break;
                        }
                        case 10: field = (uint32_t)e.charmedBy; break; // UNIT_FIELD_CHARMEDBY (low)
                        case 11: field = (uint32_t)(e.charmedBy >> 32); break;
                        case 12: field = (uint32_t)e.petOwner; break;  // UNIT_FIELD_SUMMONEDBY (low)
                        case 13: field = (uint32_t)(e.petOwner >> 32); break;
                        case 14: field = (uint32_t)e.petOwner; break;  // UNIT_FIELD_CREATEDBY (low)
                        case 15: field = (uint32_t)(e.petOwner >> 32); break;
                        case 16: field = (uint32_t)e.target; break;    // UNIT_FIELD_TARGET (low)
                        case 17: field = (uint32_t)(e.target >> 32); break;
                        case 20: field = (uint32_t)e.castTarget; break;   // UNIT_FIELD_CHANNEL_OBJECT (low)
                        case 21: field = (uint32_t)(e.castTarget >> 32); break;
                        case 22: field = (uint32_t)std::max<int32_t>(0, e.hp); break;   // UNIT_FIELD_HEALTH
                        case 28: field = e.maxHp; break;               // UNIT_FIELD_MAXHEALTH
                        case 34: field = e.level; break;               // UNIT_FIELD_LEVEL
                        case 35: field = e.faction; break;             // UNIT_FIELD_FACTIONTEMPLATE
                        case 36:   // UNIT_FIELD_BYTES_0: race | class | gender | power type
                            field = prof ? (uint32_t)prof->race | ((uint32_t)prof->cls << 8) |
                                               ((uint32_t)prof->gender << 16) | ((uint32_t)e.powerType << 24)
                                         : ((uint32_t)e.unitClass << 8) |
                                               ((data_->femaleCreatures.count(e.entry) ? 1u : 0u) << 16) |
                                               ((uint32_t)e.powerType << 24);
                            break;
                        case 37: case 38: case 39: field = e.virtDisplay[c.v[0] - 37]; break;
                        case 40: case 41: case 42: case 43: case 44: case 45:
                            field = e.virtInfo[(c.v[0] - 40) / 2][(c.v[0] - 40) % 2]; break;
                        case 46:   // UNIT_FIELD_FLAGS (+ skinnable / player-controlled / pet-rename, as sent)
                            field = e.unitFlags | (e.skinState == 1 ? 0x04000000u : 0u) |
                                    (e.petOwner && e.petKind == 1 ? 0x8u | (e.petHunter && !e.petRenamed ? 0x10u : 0u) : 0u);
                            break;
                        case 131: case 132: field = (uint32_t)e.displayId; break;   // DISPLAYID / NATIVEDISPLAYID
                        case 133: field = e.mountDisplay; break;       // UNIT_FIELD_MOUNTDISPLAYID
                        case 138:   // UNIT_FIELD_BYTES_1: stand state | pet loyalty | form | veil
                            field = (uint32_t)e.standState |
                                    (e.petHunter && e.petOwner ? (uint32_t)e.petLoyalty << 8 : 0u) |
                                    ((uint32_t)formOf(e) << 16) | (veilByte(e) << 24);
                            break;
                        case 139: field = e.petNumber; break;          // UNIT_FIELD_PETNUMBER
                        case 140: field = e.petNameTimestamp; break;   // UNIT_FIELD_PET_NAME_TIMESTAMP
                        case 143: {   // UNIT_DYNAMIC_FLAGS: lootable while loot is left on the corpse
                            bool any = e.lootMoney != 0;
                            for (int i = 0; i < e.lootCount; ++i) any = any || !e.loot[(size_t)i].taken;
                            field = e.dead && any ? 1u : 0u;
                            break;
                        }
                        case 125: { const UnitSpellState* st = spellStateIf(e); field = st ? st->auraStateBits : 0; break; }
                        case 126: field = e.attackMs; break;           // UNIT_FIELD_BASEATTACKTIME
                        case 127: { const UnitSpellState* st = spellStateIf(e); field = st ? st->offAttackMs : 0; break; }
                        case 128: { const UnitSpellState* st = spellStateIf(e); field = st ? st->rangedAttackMs : 0; break; }
                        case 141: field = e.petXp; break;              // UNIT_FIELD_PETEXPERIENCE
                        case 142: field = e.petHunter && e.petOwner ? petNextXp(e.level) : 0; break;
                        case 149: field = e.petHunter && e.petOwner ? petTrainingPointsField(e) : 0; break;
                        case 144: field = e.castSpell; break;          // UNIT_CHANNEL_SPELL
                        case 146: field = e.petSummonSpell; break;     // UNIT_CREATED_BY_SPELL
                        case 147: field = e.npcFlags; break;           // UNIT_NPC_FLAGS
                        case 148: field = e.emoteState; break;         // UNIT_NPC_EMOTESTATE
                        case 164: field = e.sheathState; break;        // UNIT_FIELD_BYTES_2 (sheath)
                        case 190:   // PLAYER_FLAGS: resting, and the player's own ghost state
                            if (!prof) { known = false; break; }
                            field = (prof->restType ? 0x20u : 0u) | (e.self && playerGhost ? 0x10u : 0u);
                            break;
                        case 193:   // PLAYER_BYTES: skin | face | hair style | hair colour
                            if (!prof) { known = false; break; }
                            field = (uint32_t)prof->skin | ((uint32_t)prof->face << 8) |
                                    ((uint32_t)prof->hairStyle << 16) | ((uint32_t)prof->hairColor << 24);
                            break;
                        case 194:   // PLAYER_BYTES_2: facial hair | bank bags bought
                            if (!prof) { known = false; break; }
                            field = (uint32_t)prof->facialHair | ((uint32_t)prof->bankBagsBought << 16) |
                                    ((prof->restBonus > 10.0f ? 1u : 2u) << 24);   // rest state, as sent
                            break;
                        case 195:   // PLAYER_BYTES_3: gender | inebriation
                            if (!prof) { known = false; break; }
                            field = (uint32_t)prof->gender | ((uint32_t)prof->drunk & 0xFFFEu);
                            break;
                        default:
                            if (c.v[0] >= 23 && c.v[0] <= 27) {   // UNIT_FIELD_POWER1..: only its own power's slot is filled
                                const int32_t slot = c.v[0] - 23;
                                field = slot == e.powerType ? (uint32_t)std::max<int32_t>(0, e.powerType == 1 ? e.power * 10 : e.power)
                                      : slot == 4 && e.petHunter && e.petOwner ? e.petHappiness : 0;
                            } else if (c.v[0] >= 29 && c.v[0] <= 33) {
                                const int32_t slot = c.v[0] - 29;
                                field = slot == e.powerType ? (e.powerType == 1 ? e.maxPower * 10 : e.maxPower)
                                      : slot == 4 && e.petHunter && e.petOwner ? 1050000u : 0;
                            }
                            else known = false;
                            break;
                    }
                }
                r = known && (field & (uint32_t)c.v[1]) != 0;
            }
            break;
        }
        case 57: case 58: {   // CREATURE_GROUP_MEMBER / _DEAD (creature_groups + script-joined groups)
            auto spawnGuid = [&](const Entity& e) -> uint32_t {
                const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
                return (!e.summoned && e.objType == 3 && idx >= 1 && idx <= data_->spawnExtra.size())
                    ? data_->spawnExtra[idx - 1].guid : 0;
            };
            // the source's group: a database leader guid, or a script leader's entity guid
            uint32_t dbLeader = 0;
            uint64_t scriptLeader = 0;
            if (source && !groupLeft_.count(source->guid)) {
                if (auto j = groupJoined_.find(source->guid); j != groupJoined_.end()) scriptLeader = j->second.leader;
                else if (const uint32_t sg = spawnGuid(*source)) {
                    if (auto gm = data_->groups.find(sg); gm != data_->groups.end()) dbLeader = gm->second.leader;
                }
                if (!scriptLeader && !dbLeader)
                    for (const auto& kv : groupJoined_) if (kv.second.leader == source->guid) { scriptLeader = source->guid; break; }
            }
            if (c.type == 57) {
                r = (dbLeader || scriptLeader) && (!c.v[0] || dbLeader == (uint32_t)c.v[0]);
            } else if (!dbLeader && !scriptLeader) {
                r = true;   // no group: the group is dead (vMaNGOS)
            } else {
                r = true;
                for (const Entity& o : pool_) {
                    if (!o.used || o.objType != 3 || !o.alive() || &o == source || groupLeft_.count(o.guid)) continue;
                    bool member = false;
                    if (dbLeader) {
                        const uint32_t sg = spawnGuid(o);
                        auto gm = sg ? data_->groups.find(sg) : data_->groups.end();
                        member = gm != data_->groups.end() && gm->second.leader == dbLeader;
                    } else {
                        auto j = groupJoined_.find(o.guid);
                        member = o.guid == scriptLeader || (j != groupJoined_.end() && j->second.leader == scriptLeader);
                    }
                    if (member) { r = false; break; }
                }
            }
            break;
        }
        case 54: r = target && std::sqrt((target->x - (float)c.v[0]) * (target->x - (float)c.v[0]) + (target->y - (float)c.v[1]) * (target->y - (float)c.v[1]) +
                                         (target->z - (float)c.v[2]) * (target->z - (float)c.v[2])) <= (float)c.v[3]; break;
        case 34:   // INSTANCE_DATA (value1 the type, value2 the value, value3: 0 equal, 1 at least, 2 at most) - the Kalimdor dungeons' scripts
            r = false;
            if (scriptedMap(currentMap())) { const uint32_t v = instData((uint32_t)c.v[0]); r = c.v[2] == 1 ? v >= (uint32_t)c.v[1] : c.v[2] == 2 ? v <= (uint32_t)c.v[1] : v == (uint32_t)c.v[1]; }
            break;
        case 13: {   // CANT_PATH_TO_VICTIM (parity r12): chasing a victim it cannot reach. Upstream asks the chase
                     // generator's path; offline the proxy is the unreachable clock (offline_creature_ai.cpp, N6) -
                     // it runs only while a chase makes no progress away from the victim. No victim: false, as upstream.
            r = false;
            if (source && source->victim) {
                const auto bit = brains_.find(source->guid);
                r = bit != brains_.end() && bit->second.unreachableMs > 0;
            }
            break;
        }
        case 32: {   // LAST_WAYPOINT (parity r12): the source creature's last reached waypoint. Upstream compares
                     // value1 against it (0: ==, 1: value1 >= last, 2: value1 <= last - Conditions.cpp, note the
                     // direction is upstream's own, not the header's). No brain / no path yet: last is 0, as upstream.
            int64_t last = 0;
            if (source) { const auto bit = brains_.find(source->guid); if (bit != brains_.end()) last = bit->second.lastWaypoint; }
            r = c.v[1] == 0 ? c.v[0] == last : c.v[1] == 1 ? c.v[0] >= last : c.v[1] == 2 ? c.v[0] <= last : false;
            break;
        }
        case 18: {   // INSTANCE_SCRIPT: the instance script's own check (CheckConditionCriteriaMeet). Upstream
                     // returns false when the map has no instance script or it does not implement the id - the
                     // old fail-open true let every unimplemented row pass. The pack carries seven rows:
                     // Blackwing Lair's scepter (55/56), Zul'Gurub's Thekal (14509/14510) and three Temple of
                     // Ahn'Qiraj encounter-DONE rows (717/718/15727: value2 4 Twins, 8 Ouro, 5 C'Thun).
            r = false;
            if (c.v[0] == 469 && (c.v[1] == 1 || c.v[1] == 2)) {
                const auto m = instData_.find(469);
                const uint32_t run = m != instData_.end() && m->second.count(9) ? m->second.at(9) : 0;
                const auto m64 = instData64_.find(469);
                const uint64_t champion = m64 != instData64_.end() && m64->second.count(24) ? m64->second.at(24) : 0;
                r = c.v[1] == 1 ? (run == 2 && champion != 0)                                   // CONDITION_SCEPTER_FAIL: the desk letter, for everyone
                                : (run == 3 && champion != 0 && player_ && champion == player_->guid);   // WIN: the shard, champion only
            } else if (c.v[0] == 309 && (c.v[1] == 1 || c.v[1] == 2) && currentMap() == 309) {
                // instance_zulgurub: 1 = a brother alive and standing can resurrect, 2 = one lies feigning
                // (stand state dead) needing it. Upstream also waits 10 s after
                // the feign and after the last resurrect start; the engine's hand port owns that timing
                // (zgThekalReviveAt) and conditionMet carries no clock, so the wait is not re-checked here.
                bool canRez = false, needsRez = false;
                for (const Entity& o : pool_) {
                    if (!o.used || o.objType != 3 || !o.alive() || o.summoned) continue;
                    if (o.entry != 14509 && o.entry != 11347 && o.entry != 11348) continue;
                    if (o.standState == 7) needsRez = true; else canRez = true;
                }
                r = c.v[1] == 1 ? canRez : needsRez;   // (no casting-spell state to check here: the hand port's timer prevents a double resurrect)
            } else if (currentMap() == 531 && c.v[1] >= 0 && c.v[1] < 10) {
                // instance_temple_of_ahnqiraj: encounter slot == DONE (3). The engine does not keep AQ40's
                // slots in instData_ for every boss, so a slot also counts done when its boss is recorded
                // beaten for this instance (instanceDone_) - Twins need both emperors.
                const auto m = instData_.find(531);
                r = m != instData_.end() && m->second.count((uint32_t)c.v[1]) && m->second.at((uint32_t)c.v[1]) == 3;
                if (!r) {
                    const auto done = instanceDone_.find(531);
                    auto beaten = [&](uint32_t entry) {
                        return done != instanceDone_.end() &&
                               std::find(done->second.begin(), done->second.end(), entry) != done->second.end();
                    };
                    if (c.v[1] == 4) r = beaten(15275) && beaten(15276);        // TYPE_TWINS
                    else if (c.v[1] == 5) r = beaten(15727);                   // TYPE_CTHUN
                    else if (c.v[1] == 8) r = beaten(15517) || (m != instData_.end() && m->second.count(15517) && m->second.at(15517) == 3);   // TYPE_OURO
                }
            }
            break;
        }
        default: r = true; break;   // (a type the pack does not carry: no gate offline)
    }
    if (c.flags & 0x1) r = !r;   // CONDITION_FLAG_REVERSE_RESULT
    return r;
}

// ---------------------------------------------------------------- the script queue (Map::ScriptsStart / ScriptsProcess)
void World::runDbScript(uint8_t kind, uint32_t id, Entity* source, Entity* target, uint32_t nowMs) {
    if (!data_ || !id) return;
    const std::vector<ScriptStep>* steps = kind == 1 ? nullptr : data_->dbScript(kind, id);
    if (kind == 1) { auto it = data_->genericScripts.find(id); if (it != data_->genericScripts.end()) steps = &it->second; }
    if (!steps) return;
    const uint32_t run = ++scriptRunCounter_;
    for (const ScriptStep& s : *steps)
        scriptQueue_.push_back({&s, nowMs + s.delay * 1000u, source ? source->guid : 0, target ? target->guid : 0, run});
    tickDbScripts(nowMs);   // (the delay-0 steps at once, as ScriptsStart does on the next map update)
}

void World::tickDbScripts(uint32_t nowMs) {
    tickMapEvents(nowMs);
    for (size_t i = 0; i < doorTimers_.size();)   // a door a script opened closes again (and the other way round)
        if (nowMs >= doorTimers_[i].atMs) {
            if (Entity* go = gameObject(doorTimers_[i].go)) setObjectState(*go, doorTimers_[i].state);
            doorTimers_.erase(doorTimers_.begin() + (long)i);
        } else ++i;
    if (scriptQueue_.empty() || scriptBusy_) return;
    scriptBusy_ = true;
    for (int pass = 0; pass < 4 && !scriptQueue_.empty(); ++pass) {
        std::vector<ScriptRun> due;
        for (size_t i = 0; i < scriptQueue_.size();)
            if (nowMs >= scriptQueue_[i].atMs) { due.push_back(scriptQueue_[i]); scriptQueue_.erase(scriptQueue_.begin() + (long)i); } else ++i;
        if (due.empty()) break;
        std::stable_sort(due.begin(), due.end(), [](const ScriptRun& a, const ScriptRun& b) { return a.atMs < b.atMs; });
        std::vector<uint32_t> terminated;
        for (const ScriptRun& r : due) {
            // parity audit N9: terminate/abort also stops same-time steps already pulled into this batch
            if (std::find(terminated.begin(), terminated.end(), r.run) != terminated.end()) continue;
            Entity* src = r.source ? entity(r.source) : nullptr;
            Entity* tgt = r.target ? entity(r.target) : nullptr;
            if ((r.source && !src) && (r.target && !tgt)) continue;   // both gone
            if ((r.step->dataFlags & 0x10) && ((r.source && !src) || (r.target && !tgt))) continue;   // SF_SKIP_MISSING: either side gone skips the step
            if (aiCommand(*r.step, src, tgt, nowMs)) {   // TERMINATE / abort on failure: the rest of that run goes
                terminated.push_back(r.run);
                scriptQueue_.erase(std::remove_if(scriptQueue_.begin(), scriptQueue_.end(), [&](const ScriptRun& q) { return q.run == r.run; }),
                                   scriptQueue_.end());
            }
        }
    }
    scriptBusy_ = false;
}

// ---------------------------------------------------------------- quests: start / end scripts, escorts, failure
void World::questAccepted(uint32_t id, uint64_t giver, uint32_t nowMs) {
    if (!data_ || !player_) return;
    // remainders 55 (QuestAccept_vaelastrasz): the first accepter of Nefarius's
    // Corruption owns the scepter run (SPECIAL + champion); later accepters while
    // SPECIAL get the quest but not the shard; accepting once the run is decided
    // or running fails the quest on the spot
    if (id == 8730) {
        uint32_t& run = instData_[469][9];
        if (run == 0) { run = 4; instData64_[469][24] = player_->guid; }
        else if (run != 4) failQuest(8730);
    }
    Entity* g = giver ? entity(giver) : nullptr;
    if (const QuestHooks* h = data_->hooksOf(id); h && h->start) runDbScript(kScriptQuestStart, h->start, g, player_, nowMs);
    if (g && g->objType == 3 && g->alive()) { heardQuest_ = id; aiEventsOf(*g, brain(*g, nowMs), 19, player_, nowMs); heardQuest_ = 0; }   // EventAI: QUEST_ACCEPT
    followerQuestAccepted(id, g, nowMs);   // (Kalimdor audit: a follower)
    ekQuestAccepted(id, g, nowMs);         // (the Eastern Kingdoms audit: Bartleby, Dashel Stonefist ...)
    aqQuestAccepted(id, giver, nowMs);     // (Silithus: the Crystalline Tear calls Anachronos)
    mobsQuestAccepted(id, g, nowMs);       // (parity scripts: the beached creatures' items)
    if (escortsQuestAccepted(id, g, nowMs)) return;   // (Shakes O'Breen's naga, Cork's caravan: their own start)
    if (g && g->objType == 3 && g->alive()) {
        auto it = data_->escorts.find(g->entry);
        if (it != data_->escorts.end())
            for (const EscortDef& d : it->second)
                if (d.quest == id) { startEscort(*g, d, nowMs); break; }
    }
}

void World::questRewarded(uint32_t id, uint64_t ender, uint32_t nowMs) {
    if (!data_ || !player_) return;
    Entity* g = ender ? entity(ender) : nullptr;
    if (const QuestHooks* h = data_->hooksOf(id); h && h->complete) runDbScript(kScriptQuestEnd, h->complete, g, player_, nowMs);
    if (g && g->objType == 3 && g->alive()) { heardQuest_ = id; aiEventsOf(*g, brain(*g, nowMs), 20, player_, nowMs); heardQuest_ = 0; }   // EventAI: QUEST_COMPLETE
    ekQuestRewarded(id, g, nowMs);   // (EK audit: Unbagwa's gorillas ...)
    kdQuestRewarded(id, g, nowMs);   // (remainders 52: Knot Thimblejack freed, the broken trap fixed)
    aqQuestRewarded(id, g, nowMs);   // (Silithus: Bang a Gong! opens the Ahn'Qiraj gate)
    mobsQuestRewarded(id, g, nowMs); // (parity scripts: the Dusty Rug, the corrupted plants)
    silQuestRewarded(id, g, nowMs);  // (parity scripts: Geologist Larksbane's story)
    // batch F: the quest's reward letter (Player::RewardQuest: RewMailTemplateId, its items, after RewMailDelaySecs)
    if (auto qm = data_->questMail.find(id); qm != data_->questMail.end()) {
        PendingMail m;
        m.mailTemplate = qm->second.mailTemplate;
        m.sender = g ? g->entry : 0;
        m.money = qm->second.money;
        m.delaySecs = qm->second.delaySecs;
        if (auto ml = data_->mailLoot.find(m.mailTemplate); ml != data_->mailLoot.end()) {
            const std::vector<uint8_t> drop = rollLootList(ml->second, false);   // parity audit N10: mail loot takes no drop rate
            for (size_t k = 0; k < ml->second.size(); ++k)
                if (drop[k]) m.items.push_back({ml->second[k].item, (uint32_t)rng_.range(ml->second[k].minCount, std::max(ml->second[k].minCount, ml->second[k].maxCount))});
        }
        pendingMail.push_back(std::move(m));
    }
}

void World::failQuest(uint32_t id) {
    for (int i = 0; i < (int)questLog_.size(); ++i) {
        QuestLogEntry& e = questLog_[(size_t)i];
        if (e.id != id || e.failed || e.complete) continue;   // Q5: a completed quest is not failed afterwards
        emit(SimEvent::QuestComplete, player_ ? player_->guid : 0, 0, id, 2);   // value 2: failed (SMSG_QUESTUPDATE_FAILED)
        // parity audit Q4: FailQuest removes a repeatable (non-timed) quest from the log entirely,
        // with abandon cleanup, instead of leaving a failed entry to abandon by hand
        const QuestDef* q = data_ ? data_->quest(id) : nullptr;
        if (q && (q->flags & kQuestRepeatable)) { abandonQuest(e.slot); return; }
        e.failed = true;
        e.complete = false;
        return;
    }
}

bool World::questFailed(uint32_t id) const {
    for (const QuestLogEntry& e : questLog_) if (e.id == id) return e.failed;
    return false;
}

// a spell landed on a creature / object: the quests that want that spell cast on it.
// remainders 12 (Q2): Player::RewardPlayerAndGroupAtCast - the credit goes to the caster's
// owner player (GetCharmerOrOwnerPlayerOrPlayerItself: a pet/totem cast is its owner's), and
// a companion's cast credits the player as a group member's cast. With companions out the
// player must be at group-reward distance from the target (74 yd, corpse position while
// dead-but-not-released, never as a ghost at the graveyard), as with kill credit; solo there
// is no distance check upstream. Upstream also requires QUEST_FLAGS_SHARABLE for a group
// member's cast to credit the others - QuestFlags is not in the pack (Q1/Q4 remainder, held
// converter bundle), so a companion's cast credits like kill credit already does.
void World::questSpellCast(const Entity& caster, uint32_t spell, const Entity& target) {
    if (!data_ || !spell || !player_) return;
    const Entity& side = sideOf(caster);
    if (!side.self && !side.bot) return;   // a wild creature's / script object's cast credits nobody
    if (botCount() > 0) {
        float px = player_->x, py = player_->y;
        if (!player_->alive()) {
            if (playerCorpseSet && std::hypot(player_->x - playerCorpse[0], player_->y - playerCorpse[1]) <= 40.0f) {
                px = playerCorpse[0]; py = playerCorpse[1];
            } else return;   // a ghost at the graveyard
        }
        if (std::hypot(px - target.x, py - target.y) > 74.0f) return;
    }
    const uint32_t key = target.objType == 5 ? (0x80000000u | target.entry) : target.entry;
    for (QuestLogEntry& e : questLog_) {
        const QuestHooks* h = data_->hooksOf(e.id);
        const QuestDef* q = data_->quest(e.id);
        if (!h || !q || e.complete || e.failed) continue;
        for (int k = 0; k < 4; ++k) {
            if (h->spellCast[k] != spell || q->killEntry[(size_t)k] != key || !q->killCount[(size_t)k]) continue;
            if (e.kills[k] >= q->killCount[(size_t)k]) continue;
            ++e.kills[k];
            emit(SimEvent::QuestProgress, player_ ? player_->guid : 0, target.guid, e.id, e.kills[k], 0, (uint8_t)k);
        }
        updateQuestComplete(e, *q);
    }
}

bool World::spellCastObjective(uint32_t quest, int k) const {
    const QuestHooks* h = data_ ? data_->hooksOf(quest) : nullptr;
    return h && k >= 0 && k < 4 && h->spellCast[k] != 0;
}

// ---------------------------------------------------------------- spells: SEND_EVENT, QUEST_COMPLETE, spell_scripts
bool World::dbSpellEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    if (!data_) return false;
    const uint32_t eff = s.effect[k];
    if (s.id == 12639 && caster.entry == 8440 && currentMap() == 109) {   // Summon Hakkar: the Shade becomes the Avatar
        ekUpdateEntry(caster, 8443);
        ek_.stAvatarGuid = caster.guid;
        ek_.stAvatarAt = ek_.stAvatarSuppressAt = ek_.stAvatarFailAt = 0;
        for (Entity& go : goPool_) if (go.used && go.entry == 148998) objectGone(go, nowMs);
        return true;
    }
    if (eff == 16) {   // QUEST_COMPLETE (Player::AreaExploredOrEventHappens for the caster, or the player it hit)
        if (caster.self || (t && t->self)) questEventHappens((uint32_t)s.miscValue[k]);
        return true;
    }
    if (eff == 61) {   // SEND_EVENT: event_scripts (source the caster, target the object / unit it was cast on)
        if (mobsEvent((uint32_t)s.miscValue[k], caster, t, nowMs)) return true;   // (parity scripts: King of the Foulweed)
        if (dreadsteedEvent((uint32_t)s.miscValue[k], nowMs)) return true;   // (scripted_event_id: the Dreadsteed ritual's two)
        if ((uint32_t)s.miscValue[k] == 8502) { sunkenTempleEvent(8502, nowMs); return true; }   // Eternal Flame: Avatar of Hakkar
        runDbScript(kScriptEvent, (uint32_t)s.miscValue[k], &caster, t ? t : &caster, nowMs);
        return true;
    }
    if ((eff == 3 || eff == 77) && data_->dbScript(kScriptSpell, s.id)) {   // DUMMY / SCRIPT_EFFECT with a spell_scripts entry
        bool first = true;
        for (int j = 0; j < k; ++j) if ((s.effect[j] == 3 || s.effect[j] == 77)) first = false;
        if (first) runDbScript(kScriptSpell, s.id, &caster, t, nowMs);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- objects: gameobject_scripts, their events
// batch G: an event quest a C++ script completes here (an area trigger, an object: HOOK)
void World::cppQuestHook(uint8_t kind, uint32_t id) {
    if (!data_) return;
    for (const WorldData::QuestHook& h : data_->cppQuestHooks)
        if (h.kind == kind && h.id == id && questInLog(h.quest) && !questComplete(h.quest)) questEventHappens(h.quest);
}

void World::objectScripts(Entity& go, uint32_t nowMs) {
    if (!data_ || !player_ || go.objType != 5) return;
    cppQuestHook(3, go.entry);
    if (go.goSpawn >= 0 && (size_t)go.goSpawn < data_->goSpawnGuid.size())
        runDbScript(kScriptObject, data_->goSpawnGuid[(size_t)go.goSpawn], player_, &go, nowMs);
    const GoTemplate* t = data_->gameObject(go.entry);
    if (!t) return;
    uint32_t ev = 0;
    if (go.goType == 10) ev = t->data[2];        // GOOBER: eventId (a chest's event fires when emptied: gameObjectLooted)
    if (ev) runDbScript(kScriptEvent, ev, player_, &go, nowMs);
}

Entity* World::objectBySpawnGuid(uint32_t dbGuid) {
    if (!data_) return nullptr;
    auto it = data_->goSpawnByGuid.find(dbGuid);
    if (it == data_->goSpawnByGuid.end()) return nullptr;
    for (Entity& e : goPool_) if (e.used && e.goSpawn == (int32_t)it->second) return &e;
    return nullptr;
}

// SUMMON_OBJECT: an object a script puts in the world for a while
Entity* World::summonObject(uint32_t entry, float x, float y, float z, float o, uint32_t lifeMs, uint32_t nowMs) {
    const GoTemplate* t = data_ ? data_->gameObject(entry) : nullptr;
    if (!t) return nullptr;
    int index = -1;
    for (int i = 0; i < kMaxGameObjects; ++i)
        if (!goPool_[i].used) { index = i; break; }
    if (index < 0) return nullptr;
    Entity& e = goPool_[index];
    e = Entity();
    e.used = true;
    e.objType = 5;
    e.guid = 0xF110000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(0x800000 + index);
    e.entry = t->entry;
    e.x = e.homeX = x; e.y = e.homeY = y; e.z = z; e.o = o;
    e.displayId = t->displayId;
    e.faction = t->faction;
    e.scale = t->size;
    e.goType = (uint8_t)t->type;
    e.goState = e.goHomeState = 1;
    e.goFlags = t->flags;
    if (t->type == 11) e.goFlags |= 0x08u | 0x20u;   // GO_FLAG_TRANSPORT | GO_FLAG_NODESPAWN (GameObject::Create)
    e.goSpawn = -1;
    e.dead = true;
    e.despawnMs = nowMs + (lifeMs ? lifeMs : 300000u);
    e.hidden = t->neverSeen();   // T5
    if (t->type == 6) {   // a trap a script or a spell put down (Elune's Blessing ...): armed after its start delay, then World::tickWorldTraps
        e.trapArmMs = nowMs + t->data[7] * 1000u;
        e.level = (uint8_t)std::min<uint32_t>(t->data[1] ? t->data[1] : 60, 63);   // GameObject::GetLevel: trap.level, else PLAYER_MAX_LEVEL
    }
    emit(SimEvent::Appear, e.guid, 0, 0, 0);
    return &e;
}

void World::setObjectState(Entity& go, uint8_t state) {
    go.goState = state;
    emit(SimEvent::UnitField, go.guid, 0, 14, state, 0, 0);   // GAMEOBJECT_STATE
}

// ---------------------------------------------------------------- escorts (npc_escortAI)
void World::startEscort(Entity& npc, const EscortDef& d, uint32_t nowMs) {
    // remainders 21 (npc_escortAI::Start): an escort does not start while its NPC is in combat,
    // nor twice - the script's Start simply fails and the quest waits for a fresh accept
    if (inCombatWith(npc)) return;
    for (const EscortRun& r : escorts_) if (r.npc == npc.guid) return;   // already on its way
    EscortRun r;
    r.npc = npc.guid;
    r.quest = d.quest;
    // parity r12 (the generic escort's missing Start hooks, named where the pack cannot carry them):
    // Keeper Remulos on "The Nightmare Manifests" (8736) sets SetMaxPlayerDistance(0) - the range check is
    // off, he walks whether or not you keep up; Therylune (945) and Daphne Stilwell (1651) start with
    // bInstantRespawn, so they are back at their spawn the moment the escort ends.
    r.maxPlayerDist = kEscortMaxPlayerDist;
    if (npc.entry == 11832 && d.quest == 8736) r.maxPlayerDist = 0;
    if ((npc.entry == 3584 && d.quest == 945) || (npc.entry == 6182 && d.quest == 1651)) r.instantRespawn = true;
    r.def = &d;
    r.faction = npc.faction;
    r.npcFlags = npc.npcFlags;
    r.homeX = npc.homeX; r.homeY = npc.homeY; r.homeZ = npc.homeZ; r.homeO = npc.homeO;
    escorts_.push_back(r);
    npc.keepFar = true;   // an escortee is an active object upstream: the world keeps it however far the player strays (Remulos walks on)
    npc.npcFlags = 0;   // (UNIT_NPC_FLAG_NONE while it walks)
    emit(SimEvent::UnitField, npc.guid, 0, 147, 0, 0, 0);
    // the escortee's faction: script_escort_data's FACTION_ESCORT_* template when the pack carries it
    // (neutral escorts stay neutral to both sides), else the player's own side
    npc.faction = currentMap() == 230 && (npc.entry == 9023 || npc.entry == 9682) && (d.quest == 4322 || d.quest == 0)
        ? 11 : npc.entry == 5391 && data_ && data_->factionTpl(495) ? 495   // Galen Goodward: SetFactionTemporary(495)
        : (d.faction && data_ && data_->factionTpl(d.faction) ? d.faction : player_->faction);
    emit(SimEvent::UnitField, npc.guid, 0, 35, npc.faction, 0, 0);   // UNIT_FIELD_FACTIONTEMPLATE
    Brain& b = brain(npc, nowMs);
    b.path = &d.path;
    b.wp = 0;
    b.pathOnce = true;
    b.wpWaitUntil = nowMs + 2500;   // remainders 21: m_uiDelayBeforeTheFirstWaypoint's default is 2500 ms, not 1000
    b.escortQuest = d.quest ? d.quest : 0xFFFFFFFFu;   // (Kalimdor dungeons: an escort no quest starts - the Disciple of Naralex)
    b.pathRun = d.run == 1;
    if (!d.startTexts.empty()) aiSay(npc, (int32_t)d.startTexts[0], -1, player_);   // (batch G: its first line)
    if (kdMap(currentMap())) kdEscortStarted(npc, nowMs);   // (Kalimdor dungeons: JustStartedEscort)
}

// batch G: the C++ escort script's actions at this waypoint (npc_escortAI::WaypointReached): its lines, the ambush it
// calls, the quest done here, a run, a spell
void World::escortPointReached(Entity& npc, int index, uint32_t nowMs) {
    if (npc.entry == 11625) { escortsPointReached(npc, (uint32_t)index, nowMs); return; }   // the Gizelton Caravan's walk: no quest run, its own script (offline_escorts.cpp)
    EscortRun* run = nullptr;
    for (EscortRun& r : escorts_) if (r.npc == npc.guid) run = &r;
    if (!run || !run->def) return;
    const EscortDef& d = *run->def;
    const uint32_t pid = index >= 0 && (size_t)index < d.pointIds.size() ? d.pointIds[(size_t)index] : (uint32_t)index;
    if (auto bit = brains_.find(npc.guid); bit != brains_.end()) bit->second.lastWaypoint = (int)pid;   // CONDITION_LAST_WAYPOINT
    const uint64_t self = npc.guid;
    escortsPointReached(npc, pid, nowMs);   // (Arko'narin's chest, her change, Trey; offline_escorts.cpp)
    if (!entity(self)) return;
    if (kdMap(currentMap()) && kdEscortPoint(npc, pid, nowMs)) return;   // (Kalimdor dungeons: the script's own events there)
    if ((!inst_.map || ekMap(inst_.map)) && ekEscortPoint(npc, pid, nowMs)) return; // (EK quest / dungeon escort scripts)
    for (const EscortAction& a : d.actions) {
        if (a.point != pid) continue;
        switch (a.kind) {
            case 1: aiSay(npc, (int32_t)a.a, -1, player_); break;
            case 2: {   // an ambush: it comes for the escortee
                if (escortsOwnsSummon(npc, a.a)) break;   // (Arko'narin's legionnaires and Trey: offline_escorts.cpp)
                Entity* m = summonCreature(a.a, a.x, a.y, a.z, a.o, 300000, nowMs);
                if (m) { m->victim = m->target = npc.guid; addThreat(*m, npc.guid, 10); }
                break;
            }
            case 3:   // the script completes the quest here (WaypointReached GroupEventHappens) - only here:
                      // passed too far away for credit, path end must not complete it after all
                if (a.a == run->quest) run->completionPointPassed = true;
                if (questInLog(a.a) && !run->completed && escortCreditNear(npc)) { questEventHappens(a.a); run->completed = true; }
                break;
            case 4: brain(npc, nowMs).pathRun = a.a != 0; break;
            case 5: if (data_ && data_->spellInfo(a.a)) castSpell(npc, a.a, npc.guid, nullptr, nowMs, true, 0); break;
            default: break;
        }
        if (!entity(self)) return;
    }
}

// GroupEventHappens: credit only a living, non-ghost player within MaxGroupXPDistance (74 yd) of the escortee
bool World::escortCreditNear(const Entity& npc) const {
    return player_ && player_->alive() && !playerGhost &&
           d2(npc.x, npc.y, player_->x, player_->y) <= 74.0f;
}

// Creature::DisappearAndDie + the database respawn timer (spawntimesecs): an escortee/follower whose
// walk is over is gone until its spawn comes back, not instantly reusable at full health. A summoned
// escortee (a script's own spawn, no database respawn) keeps the instant return - return false for it.
bool World::despawnUntilRespawn(Entity& e, uint32_t nowMs) {
    if (!data_ || e.summoned || e.bot || e.petOwner) return false;
    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
    if ((e.guid >> 48) != 0xF130 || idx < 1 || idx > data_->spawns.size()) return false;
    emit(SimEvent::Vanish, e.guid, 0, 0, 0);
    e.victim = e.target = 0;
    e.threatCount = 0;
    e.moving = false;
    e.dead = true;
    e.hp = 0;
    e.diedAtMs = nowMs;
    e.respawnDelayMs = (uint32_t)((float)data_->spawns[idx - 1].respawnMs * g_realm.respawn);
    e.respawnAtMs = nowMs + std::max(e.respawnDelayMs, 1000u);
    brains_.erase(e.guid);
    chase_.erase(e.guid);
    for (Entity& o : pool_) if (o.used) { if (o.victim == e.guid) o.victim = 0; if (o.target == e.guid) o.target = 0; }
    return true;
}

void World::endEscort(size_t i, bool success, uint32_t nowMs, bool stay) {
    if (i >= escorts_.size()) return;
    EscortRun r = escorts_[i];
    escorts_.erase(escorts_.begin() + (long)i);
    Entity* npc = entity(r.npc);
    if (!r.quest) {}   // (no quest to complete or fail)
    else if (success) { if (!r.completed && !r.completionPointPassed && npc && escortCreditNear(*npc)) questEventHappens(r.quest); }
    else if (!r.completed) failQuest(r.quest);   // (batch G: done midway, it isn't undone later)
    if (!npc) return;
    npc->keepFar = false;
    if (kdMap(currentMap())) kdEscortEnded(*npc, success, nowMs);
    auto bit = brains_.find(npc->guid);
    if (bit != brains_.end()) { bit->second.path = nullptr; bit->second.pathOnce = false; bit->second.escortQuest = 0; }
    npc->faction = r.faction;
    npc->npcFlags = r.npcFlags;
    npc->homeX = r.homeX; npc->homeY = r.homeY; npc->homeZ = r.homeZ; npc->homeO = r.homeO;
    if (stay) {   // Shakes O'Breen: the event is over, he stays where he stands and takes his quest in
        npc->victim = npc->target = 0;
        npc->threatCount = 0;
    } else if (npc->alive()) {   // DisappearAndDie: gone until its database respawn time, then back where it
                          // stood, a quest giver again (a summoned escortee returns at once, as before)
        npc->victim = npc->target = 0;
        npc->threatCount = 0;
        if (r.instantRespawn) {   // Start's bInstantRespawn: Respawn() at once, not the database timer
            respawn(*npc, nowMs);
            brains_.erase(npc->guid);
            chase_.erase(npc->guid);
        } else if (!despawnUntilRespawn(*npc, nowMs)) {
            respawn(*npc, nowMs);
            brains_.erase(npc->guid);
            chase_.erase(npc->guid);
        }
    }
    emit(SimEvent::UnitField, npc->guid, 0, 35, npc->faction, 0, 0);
    emit(SimEvent::UnitField, npc->guid, 0, 147, npc->npcFlags, 0, 0);
}

void World::escortReachedEnd(Entity& npc, uint32_t nowMs) {
    for (size_t i = 0; i < escorts_.size(); ++i)
        if (escorts_[i].npc == npc.guid) { endEscort(i, true, nowMs); return; }
}

void World::tickEscorts(uint32_t nowMs) {
    for (size_t i = 0; i < escorts_.size();) {
        EscortRun& r = escorts_[i];
        Entity* npc = entity(r.npc);
        if (!npc || !npc->alive() || !player_) { endEscort(i, false, nowMs); continue; }   // JustDied: GroupEventFailHappens
        // (abandoned / turned in: no escort hook in vMaNGOS - it keeps walking while the party stays
        // near, but the player-distance check below still resets it once they leave: UpdateAI calls
        // JustDied + ResetEscort whether or not the quest is still in the log)
        const bool fighting = npc->victim != 0;
        if (fighting && !r.fighting && npc->entry == 5391)   // Galen Goodward's Aggro: one of his two attacked lines, always
            aiSay(*npc, rng_.below(2) ? 1628 : 1629, -1, entity(npc->victim));
        else if (fighting && !r.fighting && r.def && !r.def->aggroTexts.empty() && rng_.below(3) == 0)   // (batch G: "not always")
            aiSay(*npc, (int32_t)r.def->aggroTexts[rng_.below((uint32_t)r.def->aggroTexts.size())], -1, entity(npc->victim));
        r.fighting = fighting;
        if (!fighting) {
            // the party too far away (m_MaxPlayerDistance): it fails. IsPlayerOrGroupInRange has no alive
            // check (a corpse/ghost beside it counts) and is suppressed in combat / STATE_ESCORT_RETURNING
            const auto bit = brains_.find(npc->guid);
            const bool returning = npc->threatCount > 0 || (bit != brains_.end() && bit->second.evading);
            // remainders 21: the range check runs on its own 1 s timer (m_uiPlayerCheckTimer), not
            // every tick - stepping out and back inside the second does not fail the escort
            if (!returning && r.maxPlayerDist > 0 && nowMs >= r.nextRangeCheckMs) {   // (maxPlayerDist 0: no range check, as upstream)
                r.nextRangeCheckMs = nowMs + 1000;
                bool near = escortWithin(*npc, *player_, r.maxPlayerDist);
                for (Entity* b : bots_) near = near || (b && escortWithin(*npc, *b, r.maxPlayerDist));
                // (the check is on the escorted player, not the quest: a questless escort - the Disciple
                // of Naralex - resets too; failQuest finds nothing after an abandon: no fail, just the reset)
                if (!near) { endEscort(i, false, nowMs); continue; }
            }
        }
        // AssistPlayerInCombat: what attacks the player (or a companion / the player's pet) within reach.
        // It runs busy or not (MoveInLineOfSight): with a victim of its own it still takes threat on the
        // player's attacker and switches once its target dies.
        if (player_->alive() && npc->stunnedUntilMs <= nowMs)
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || !o.victim || o.petOwner || &o == npc) continue;
                const Entity* vic = entity(o.victim);
                if (!vic || !(vic->self || vic->bot || vic->petOwner == player_->guid)) continue;
                if (!escortWithin(*npc, o, kEscortAssistDist) || factionFriendly(npc->faction, o.faction) ||
                    unitImmune(*npc, o) || o.hidden || !lineOfSight(*npc, o)) continue;   // never attack friendly
                if (!npc->victim) npc->victim = npc->target = o.guid;
                addThreat(*npc, o.guid, 1);
                break;
            }
        if (!fighting) {
            // UpdateEscortAI: the nearest nearby enemy takes on a passive escortee
            // (SelectNearestHostileUnitInAggroRange: aggressive, non-civilian attackers only)
            if (!npc->victim && npc->stunnedUntilMs <= nowMs && ((nowMs / 250) & 1)) {
                Entity* best = nullptr; float bestD = 1e9f;
                for (Entity& o : pool_) {
                    if (!o.used || o.objType != 3 || !o.alive() || o.victim || o.petOwner || &o == npc) continue;
                    if (o.reactState != 2 || !hostileTowards(o, *npc)) continue;
                    const CreatureTemplate* c = data_->creature(o.entry);
                    if (const CreatureAIInfo* ai = data_->creatureAIInfo(o.entry); ai && ai->civilian) continue;
                    const float range = c ? std::max(4.0f, c->aggroRange) : 10.0f;
                    const float dist = d2(o.x, o.y, npc->x, npc->y);
                    if (dist > range || dist >= bestD || std::fabs(o.z - npc->z) > 8.0f || !lineOfSight(o, *npc)) continue;
                    best = &o; bestD = dist;
                }
                if (best) {
                    best->victim = best->target = npc->guid;
                    addThreat(*best, npc->guid, 1);
                    npc->victim = npc->target = best->guid;
                    addThreat(*npc, best->guid, 1);
                }
            }
        }
        ++i;
    }
}

}  // namespace offline
}  // namespace w3n
