// Authored recruit quest encounters. The written chains supply a compact set of
// interaction, combat, escort, and defense objectives without replacing stock
// world creatures or requiring a persistent simulated quest NPC session.
#include "offline_core.hpp"
#include "offline_quest_chains.hpp"

#include <algorithm>
#include <cmath>

namespace w3n {
namespace offline {

bool World::questChainTalk(uint32_t entry, uint64_t guid) {
    if (!data_ || !player_ || entry < 946000u || entry >= 946540u) return false;
    auto evidence = data_->questTalkItem.find(entry);
    if (evidence != data_->questTalkItem.end() && !countPlayerItem(evidence->second)) return false;
    bool needed = false;
    for (const QuestLogEntry& log : questLog_) {
        if (log.complete) continue;
        const QuestDef* q = data_->quest(log.id);
        if (!q) continue;
        for (int k = 0; k < 4; ++k)
            if (q->killEntry[(size_t)k] == entry && log.kills[k] < q->killCount[(size_t)k]) needed = true;
    }
    if (!needed) return false;
    questCredit(entry, guid);
    return true;
}

bool World::startQuestChainEvent(Entity& prop, uint32_t nowMs) {
    if (!data_ || !player_ || prop.entry < 930000u || prop.entry >= 930540u) return false;
    const uint32_t serial = prop.entry - 930000u;
    const QuestChainStage& stage = kQuestChainStages[serial / 5u];
    const uint32_t slot = serial % 5u;
    const uint32_t objective = stage.objectiveCount == 5 && slot > 0 ? slot + 1 : slot;
    if (objective >= stage.objectiveCount) return false;
    const QuestChainObjective& spec = stage.objectives[objective];
    if (spec.kind != 2 && spec.kind != 3) return false;
    const uint32_t questId = 82000u + 3u * stage.companionId + stage.stage - 1u;
    bool needed = false;
    for (const QuestLogEntry& q : questLog_)
        if (q.id == questId && !q.complete && q.kills[slot] == 0) needed = true;
    if (!needed) return false;
    for (const QuestChainRun& run : questChainRuns_)
        if (run.propEntry == prop.entry) return false;
    const QuestCompanionDef* recruit = nullptr;
    for (const QuestCompanionDef& q : data_->questCompanions)
        if (q.id == stage.companionId) { recruit = &q; break; }
    if (!recruit || recruit->mapId != currentMap()) return false;

    QuestChainRun run;
    run.questId = questId; run.propEntry = prop.entry; run.propGuid = prop.guid;
    run.kind = spec.kind; run.deadlineMs = nowMs + 20u * 60u * 1000u;
    run.endX = recruit->x; run.endY = recruit->y; run.endZ = recruit->z;
    const uint32_t allyEntry = 945000u + serial;
    const int allies = std::max<int>(1, std::min<int>(spec.count, 8));
    for (int i = 0; i < allies; ++i) {
        const float angle = (float)i * 2.39996f;
        Entity* ally = summonCreature(allyEntry, prop.x + std::cos(angle) * 2.5f,
                                      prop.y + std::sin(angle) * 2.5f, prop.z, 0.0f,
                                      20u * 60u * 1000u, nowMs);
        if (!ally) return false;
        ally->keepFar = true;
        run.allies.push_back(ally->guid);
    }
    if (spec.kind == 3) {
        const GoTemplate* t = data_->gameObject(prop.entry);
        const uint32_t foeEntry = t ? t->data[2] : 0;
        if (!data_->creature(foeEntry)) return false;
        for (int i = 0; i < 3; ++i) {
            const float angle = (float)i * 2.0944f;
            Entity* foe = summonCreature(foeEntry, prop.x + std::cos(angle) * 11.0f,
                                         prop.y + std::sin(angle) * 11.0f, prop.z, 0.0f,
                                         120000u, nowMs);
            if (foe) {
                run.enemies.push_back(foe->guid);
                startAttack(*foe, run.allies[(size_t)(i % allies)], nowMs);
            }
        }
        if (run.enemies.empty()) return false;
        run.wave = 1;
    }
    questChainRuns_.push_back(std::move(run));
    emitText(SimEvent::Message, player_->guid,
             spec.kind == 2 ? "Escort started. Guide the survivors to the recruit."
                            : "Defense started. Keep the survivors alive through the attack.");
    return true;
}

void World::tickQuestChainEvents(uint32_t nowMs) {
    for (size_t i = 0; i < questChainRuns_.size();) {
        QuestChainRun& run = questChainRuns_[i];
        bool active = false;
        for (const QuestLogEntry& q : questLog_)
            if (q.id == run.questId && !q.complete) active = true;
        bool failed = !active || !player_ || !player_->alive() ||
                      (int32_t)(nowMs - run.deadlineMs) >= 0;
        for (uint64_t guid : run.allies) {
            const Entity* ally = entity(guid);
            if (!ally || !ally->alive()) failed = true;
        }
        if (failed) {
            if (Entity* prop = gameObject(run.propGuid)) prop->goState = 1;
            for (uint64_t guid : run.allies) if (Entity* e = entity(guid)) e->despawnMs = nowMs + 1000;
            for (uint64_t guid : run.enemies) if (Entity* e = entity(guid)) e->despawnMs = nowMs + 1000;
            if (player_ && active) emitText(SimEvent::Message, player_->guid,
                                            "The quest encounter failed. Use the marker to try again.");
            questChainRuns_.erase(questChainRuns_.begin() + i);
            continue;
        }
        bool success = false;
        if (run.kind == 2) {
            int arrived = 0;
            for (uint64_t guid : run.allies) {
                Entity* ally = entity(guid);
                if (!ally) continue;
                const float d = std::hypot(ally->x - run.endX, ally->y - run.endY);
                if (d <= 12.0f) { ++arrived; ally->moving = false; }
                else if (std::hypot(ally->x - player_->x, ally->y - player_->y) <= 70.0f)
                    moveEntity(*ally, player_->x, player_->y, nowMs, 2.5f);
            }
            success = arrived == (int)run.allies.size() &&
                      std::hypot(player_->x - run.endX, player_->y - run.endY) <= 15.0f;
        } else if (run.kind == 3) {
            bool enemiesAlive = false;
            for (uint64_t guid : run.enemies)
                if (const Entity* foe = entity(guid); foe && foe->alive()) enemiesAlive = true;
            if (!enemiesAlive && run.wave < 2) {
                run.enemies.clear();
                const GoTemplate* t = data_->gameObject(run.propEntry);
                Entity* prop = gameObject(run.propGuid);
                const uint32_t foeEntry = t ? t->data[2] : 0;
                if (!prop || !data_->creature(foeEntry)) {
                    run.deadlineMs = nowMs;
                } else for (int j = 0; j < 3; ++j) {
                    const float angle = (float)j * 2.0944f + 0.9f;
                    Entity* foe = summonCreature(foeEntry, prop->x + std::cos(angle) * 11.0f,
                                                 prop->y + std::sin(angle) * 11.0f, prop->z,
                                                 0.0f, 120000u, nowMs);
                    if (foe) {
                        run.enemies.push_back(foe->guid);
                        startAttack(*foe, run.allies[(size_t)(j % run.allies.size())], nowMs);
                    }
                }
                ++run.wave;
            } else if (!enemiesAlive) success = true;
        }
        if (success) {
            questUseObject(run.propEntry);
            for (uint64_t guid : run.allies) if (Entity* e = entity(guid)) e->despawnMs = nowMs + 3000;
            emitText(SimEvent::Message, player_->guid, "Quest encounter complete.");
            questChainRuns_.erase(questChainRuns_.begin() + i);
        } else ++i;
    }
}

} // namespace offline
} // namespace w3n
