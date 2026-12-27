// offline_quests.cpp — WoWVita: quests in the offline world core. The quest log (20 slots), what may be taken
// (level, race / class, previous quests, done once), kill and item objectives, quest drops, the reward (mangos'
// Quest::XPValue for the experience) and the quests done. The packets are the server layer's (offline_server.cpp).
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr size_t kQuestLogMax = 20;
constexpr int kBackpackSlots = 16;
}  // namespace

bool World::questInLog(uint32_t id) const {
    for (const QuestLogEntry& e : questLog_)
        if (e.id == id) return true;
    return false;
}

bool World::questDone(uint32_t id) const { return std::binary_search(questsDone_.begin(), questsDone_.end(), id); }

int World::questKillProgress(uint32_t id) const {
    for (const QuestLogEntry& e : questLog_)
        if (e.id == id) return e.kills[0];
    return 0;
}

bool World::questComplete(uint32_t id) const {
    for (const QuestLogEntry& e : questLog_)
        if (e.id == id) {
            // parity audit Q2: money and reputation objectives are live values (CanCompleteQuest), and
            // plenty of money changes bypass refreshQuestItems (spending, direct grants) - the cached
            // flag alone left a paid-up quest incomplete at its giver (The Hero of the Day, 8763) and a
            // spent-down one still complete. e.complete stays as the transition/save cache.
            if (const QuestDef* q = data_ ? data_->quest(id) : nullptr) return canCompleteQuest(e, *q);
            return e.complete;
        }
    return false;
}

World::QuestBlock World::questBlock(const QuestDef& q) const {
    // parity audit Q1: vMaNGOS CanTakeQuest. No log-full check here (CanAddQuest refuses at accept, so a
    // full log still shows ! and lists the quest), and level is checked last so the grey-! mark (CanSeeStartQuest)
    // only appears when every other gate passes.
    if (!player_) return QuestPrev;
    // parity audit Q4: a failed quest is re-offered by its giver (SatisfyQuestStatus allows FAILED);
    // re-accepting resets it in its existing slot, so it is not "in log" for availability
    if (questInLog(q.id) && !questFailed(q.id)) return QuestInLog;
    if (questDone(q.id) && !(q.flags & kQuestRepeatable)) return QuestDone;
    if (!questEventOpen(q.id)) return QuestRaceClass;   // WoWVita: a holiday's quest (game_event_quest) while it does not run
    const CharacterProfile& p = profiles_[0];
    if (q.races && p.race && !(q.races & (1u << (p.race - 1)))) return QuestRace;
    if (q.classes && p.cls && !(q.classes & (1u << (p.cls - 1)))) return QuestRaceClass;
    if (!q.prev.empty()) {
        // SatisfyQuestPreviousQuest: any one prev done; a negative prev must be current (in the log, not
        // failed, not yet rewarded - the Green Hills chapters). A prev missing from the pack is dropped by
        // ObjectMgr, so it cannot gate: ten shipped quests were permanently dead behind one (Kirith, the
        // druid cure-poison chain...).
        bool any = false, anyKnown = false;
        for (int32_t pq : q.prev) {
            const uint32_t id = (uint32_t)std::abs(pq);
            if (!data_ || !data_->quest(id)) continue;
            anyKnown = true;
            any = any || (pq > 0 ? questDone(id) : (questInLog(id) && !questFailed(id)));
        }
        if (anyKnown && !any) return QuestPrev;
    }
    // SatisfyQuestPrevChain / SatisfyQuestNextChain: a chain quest is not offered alongside its
    // predecessor, and the predecessor not again while its successor is current (163 pack links have
    // no prev entry, so the chain link is the only gate - Orc 787 in the log hid 788 in vanilla).
    if (data_) if (auto it = data_->questPrevChain.find(q.id); it != data_->questPrevChain.end())
        for (uint32_t id : it->second)
            if (questInLog(id) && !questFailed(id)) return QuestPrev;
    if (q.nextInChain && questInLog(q.nextInChain) && !questFailed(q.nextInChain)) return QuestPrev;
    if (!repAllowsQuest(q.id)) return QuestRaceClass;   // WoWVita step 7: RequiredMin / MaxRep (not offered)
    if (auto sk = data_->questSkill.find(q.id); sk != data_->questSkill.end())   // SatisfyQuestSkill: GetSkillValue, bonuses included; value 0 never blocks
        if (skillValue(sk->second.first) < sk->second.second) return QuestRaceClass;
    if (player_->level < std::max<uint16_t>(1, q.minLevel)) return QuestLowLevel;
    return QuestOk;
}

uint32_t World::questDialogMark(const QuestDef& q) const {
    // parity audit Q1: WorldSession::GetDialogStatus for an offered quest. LowLevelHideDiff 4,
    // HighLevelHideDiff 7 (vMaNGOS defaults).
    if (!player_) return 0;
    const QuestBlock b = questBlock(q);
    if (b == QuestOk) {
        if ((q.flags & kQuestRepeatable) && questDone(q.id)) return 4;   // DIALOG_STATUS_REWARD_REP: the blue ?
        // a dynamic-level quest (QuestLevel <= 0) is packed as level 1; its min level gives it away, and
        // vMaNGOS levels it with the player, so it is never low-level hidden
        if (player_->level > (uint32_t)q.level + 4 && q.minLevel <= (uint32_t)q.level + 4) return 2;
        return 5;
    }
    if (b == QuestLowLevel && player_->level + 7 >= q.minLevel) return 1;   // the grey !
    return 0;
}

namespace {
bool givenBy(const QuestDef& q, uint32_t entry, bool innkeeper) {
    if (q.basics) return innkeeper;
    return std::find(q.givers.begin(), q.givers.end(), entry) != q.givers.end();
}
bool endedBy(const QuestDef& q, uint32_t entry, bool innkeeper) {
    if (q.basics) return innkeeper;
    return std::find(q.enders.begin(), q.enders.end(), entry) != q.enders.end();
}
}  // namespace

std::vector<uint32_t> World::questsOfferedBy(uint32_t entry, bool innkeeper) const {
    std::vector<uint32_t> out;
    if (!data_) return out;
    auto consider = [&](const QuestDef& q) {
        // remainders 55 (GossipHello_boss_vael): Nefarius's Corruption is only
        // offered while the scepter run has not started
        if (q.id == 8730 && entry == 13020) {
            const auto m = instData_.find(469);
            if (m != instData_.end() && m->second.count(9) && m->second.at(9) != 0) return;
        }
        if (givenBy(q, entry, innkeeper) && questBlock(q) == QuestOk) out.push_back(q.id);
    };
    auto it = data_->questsByGiver.find(entry);
    if (it != data_->questsByGiver.end())
        for (uint32_t id : it->second)
            if (const QuestDef* q = data_->quest(id)) consider(*q);
    if (innkeeper)
        for (uint32_t id = kBasicsQuest + 1; id <= kBasicsQuest + 4; ++id)
            if (const QuestDef* q = data_->quest(id)) consider(*q);
    return out;
}

std::vector<uint32_t> World::questsEndedBy(uint32_t entry, bool innkeeper) const {
    std::vector<uint32_t> out;
    if (!data_) return out;
    for (const QuestLogEntry& e : questLog_)
        if (!e.failed)   // parity audit Q4: a failed quest is offered again, not listed as an ender too
            if (const QuestDef* q = data_->quest(e.id))
                if (endedBy(*q, entry, innkeeper)) out.push_back(q->id);
    return out;
}

uint32_t World::questMarkFor(uint32_t entry, bool innkeeper) const {
    if (!data_ || !player_) return 0;
    if (entry == 620) return 0;   // the chicken: a quest giver only after the /chicken emote (npc_chicken_cluck)
    uint32_t best = 0;   // parity audit Q1: the marks rank by value, 7 > 5 > 4 > 3 > 2 > 1
    for (const QuestLogEntry& e : questLog_)
        if (!e.failed)
            if (const QuestDef* q = data_->quest(e.id))
                if (endedBy(*q, entry, innkeeper)) best = std::max(best, questComplete(q->id) ? 7u : 3u);
    auto consider = [&](const QuestDef& q) {
        if (givenBy(q, entry, innkeeper)) best = std::max(best, questDialogMark(q));
    };
    auto it = data_->questsByGiver.find(entry);
    if (it != data_->questsByGiver.end())
        for (uint32_t id : it->second)
            if (const QuestDef* q = data_->quest(id)) consider(*q);
    if (innkeeper)
        for (uint32_t id = kBasicsQuest + 1; id <= kBasicsQuest + 4; ++id)
            if (const QuestDef* q = data_->quest(id)) consider(*q);
    return best;
}

uint32_t World::questMarkForObject(uint32_t goEntry) const {
    if (!data_ || !player_) return 0;
    uint32_t best = 0;
    for (const QuestLogEntry& e : questLog_)
        if (!e.failed)
            if (const QuestDef* q = data_->quest(e.id))
                if (std::find(q->goEnders.begin(), q->goEnders.end(), goEntry) != q->goEnders.end())
                    best = std::max(best, questComplete(q->id) ? 7u : 3u);
    if (auto it = data_->questsByGoGiver.find(goEntry); it != data_->questsByGoGiver.end())
        for (uint32_t id : it->second)
            if (const QuestDef* q = data_->quest(id)) best = std::max(best, questDialogMark(*q));
    return best;
}

uint32_t World::countPlayerItem(uint32_t entry, bool withBank) const {
    const CharacterProfile& p = profiles_[0];
    uint32_t n = 0;
    for (uint8_t i = 0; i < p.bagCount; ++i)
        if (p.bag[i].entry == entry) n += p.bag[i].count ? p.bag[i].count : 1;
    if (withBank)
        for (int i = 0; i < p.bankCount; ++i)
            if (p.bank[(size_t)i].entry == entry) n += p.bank[(size_t)i].count ? p.bank[(size_t)i].count : 1;
    return n;
}

uint32_t World::countQuestItem(uint32_t entry) const {
    // parity audit Q2: GetItemCount(entry, false) counts bags and equipment, not the bank - a worn
    // required item still completes its objective (countPlayerItem stays bags-only for reagents)
    uint32_t n = countPlayerItem(entry);
    const CharacterProfile& p = profiles_[0];
    for (int i = 0; i < 19; ++i)
        if (p.equipment[(size_t)i] == entry) n += p.equipCount[(size_t)i] ? p.equipCount[(size_t)i] : 1;
    return n;
}

uint32_t World::removeItemsEverywhere(uint32_t entry, uint32_t count) {
    // parity audit Q4: RemoveQuestAtSlot destroys quest-bonded items in bags, bank and equipment alike
    CharacterProfile& p = profiles_[0];
    uint32_t removed = 0;
    auto fromBags = [&](BagItem* items, uint8_t& n) {
        for (int i = (int)n - 1; i >= 0 && removed < count; --i) {
            if (items[i].entry != entry) continue;
            const uint32_t have = items[i].count ? items[i].count : 1;
            const uint32_t take = std::min(have, count - removed);
            removed += take;
            if (take < have) { items[i].count = (uint16_t)(have - take); break; }
            for (int k = i; k + 1 < n; ++k) items[k] = items[k + 1];
            items[--n] = BagItem();
        }
    };
    fromBags(p.bag, p.bagCount);
    fromBags(p.bank.data(), p.bankCount);
    bool gearChanged = false;
    for (int i = 0; i < 19 && removed < count; ++i) {
        if (p.equipment[(size_t)i] != entry) continue;
        const uint32_t have = p.equipCount[(size_t)i] ? p.equipCount[(size_t)i] : 1;
        const uint32_t take = std::min(have, count - removed);
        removed += take;
        gearChanged = true;
        if (take < have) { p.equipCount[(size_t)i] = (uint16_t)(have - take); break; }
        p.equipment[(size_t)i] = 0;
        p.equipCount[(size_t)i] = 1;
        p.durLost[(size_t)i] = 0;
        p.equipEnch[(size_t)i] = ItemEnchants();
        p.equipBound &= ~(1u << i);
        p.equipCrafted &= ~(1u << i);
    }
    if (gearChanged) recomputeGear();
    return removed;
}

uint32_t World::freeBagSlots() const {
    int used = 0;   // (the keyring is its own place)
    for (int i = 0; i < profiles_[0].bagCount; ++i) if (profiles_[0].bag[i].slot < kKeyringV) ++used;
    const int cap = bagCapacity();
    return used >= cap ? 0u : (uint32_t)(cap - used);
}

bool World::removePlayerItems(uint32_t entry, uint32_t count) {
    CharacterProfile& p = profiles_[0];
    if (countPlayerItem(entry) < count) return false;
    for (int i = p.bagCount - 1; i >= 0 && count; --i) {
        BagItem& b = p.bag[i];
        if (b.entry != entry) continue;
        const uint32_t have = b.count ? b.count : 1;
        if (have > count) { b.count = (uint16_t)(have - count); count = 0; break; }
        count -= have;
        for (int k = i; k + 1 < p.bagCount; ++k) { p.bag[k] = p.bag[k + 1] ; }
        --p.bagCount;
        p.bag[p.bagCount] = BagItem();
    }
    refreshQuestItems();   // parity audit Q2: a reagent/script removal can un-complete an objective
    return true;
}

bool World::questWantsItem(uint32_t item) const {
    if (!data_) return false;
    for (const QuestLogEntry& e : questLog_) {
        if (e.complete) continue;   // parity audit N10: HasQuestForItem requires QUEST_STATUS_INCOMPLETE
        const QuestDef* q = data_->quest(e.id);
        if (!q) continue;
        for (int k = 0; k < 4; ++k)
            if (q->reqItem[(size_t)k] == item && countQuestItem(item) < q->reqItemCount[(size_t)k]) return true;
    }
    return false;
}

bool World::canCompleteQuest(const QuestLogEntry& e, const QuestDef& q) const {
    // parity audit Q2: Player::CanCompleteQuest, silent so loading a save can use it without emitting
    // a completion event per already-complete quest. The load path used to recompute from kills/items
    // only, so an exploration/event quest saved incomplete loaded complete and could be handed in.
    if (e.failed) return false;   // (batch B: a failed escort)
    for (int k = 0; k < 4; ++k) {
        if (q.killEntry[(size_t)k] && q.killCount[(size_t)k] && e.kills[k] < q.killCount[(size_t)k]) return false;
        if (q.reqItem[(size_t)k] && q.reqItemCount[(size_t)k] && e.items[k] < q.reqItemCount[(size_t)k]) return false;
    }
    if (!e.explored && (questNeedsExplore(q.id) || (q.flags & kQuestEvent))) return false;   // an exploration / event quest
    if (q.money < 0 && player_ && player_->money < (uint32_t)(-q.money)) return false;        // a money objective
    if (auto rq = data_->questRep.find(q.id); rq != data_->questRep.end() && rq->second.objFaction &&   // Kalimdor audit:
        reputationOf(rq->second.objFaction) < rq->second.objValue) return false;                     // RepObjective
    return true;
}

void World::updateQuestComplete(QuestLogEntry& e, const QuestDef& q) {
    const bool done = canCompleteQuest(e, q);
    if (done != e.complete) {
        e.complete = done;
        // value 1 = complete now, 0 = not any more (an item was sold / used)
        emit(SimEvent::QuestComplete, player_ ? player_->guid : 0, 0, e.id, done ? 1 : 0);
    }
}

void World::refreshQuestItems() {
    if (!data_ || questRefreshSuppress_) return;
    for (QuestLogEntry& e : questLog_) {
        const QuestDef* q = data_->quest(e.id);
        if (!q) continue;
        for (int k = 0; k < 4; ++k)
            if (q->reqItem[(size_t)k])
                e.items[k] = (uint16_t)std::min<uint32_t>(countQuestItem(q->reqItem[(size_t)k]), 65535u);
        updateQuestComplete(e, *q);
    }
}

void World::setQuestCounter(uint32_t id, int k, uint16_t value) {
    if (!data_ || k < 0 || k >= 4) return;
    for (QuestLogEntry& e : questLog_) {
        if (e.id != id) continue;
        const QuestDef* q = data_->quest(id);
        if (!q) return;
        value = std::min<uint16_t>(value, q->killCount[(size_t)k]);
        if (e.kills[k] == value) return;
        e.kills[k] = value;
        emit(SimEvent::QuestProgress, player_ ? player_->guid : 0, 0, id, value, 0, (uint8_t)k);
        updateQuestComplete(e, *q);
        return;
    }
}

void World::questKill(const Entity& victim) { questCredit(victim.entry, victim.guid); }

void World::questEventHappens(uint32_t quest) {
    if (!data_) return;
    for (QuestLogEntry& e : questLog_)
        if (e.id == quest && !e.explored && !e.failed) {   // parity audit Q2: AreaExploredOrEventHappens refuses a failed quest
            e.explored = true;
            if (const QuestDef* d = data_->quest(quest)) updateQuestComplete(e, *d);
        }
}

void World::questCredit(uint32_t entry, uint64_t guid) {
    if (!data_) return;
    struct { uint32_t entry; uint64_t guid; } victim{entry, guid};
    for (QuestLogEntry& e : questLog_) {
        const QuestDef* q = data_->quest(e.id);
        if (!q || e.complete || e.failed) continue;   // parity audit Q2: KilledMonsterCredit needs QUEST_STATUS_INCOMPLETE
        for (int k = 0; k < 4; ++k) {
            if (q->killEntry[(size_t)k] != victim.entry || !q->killCount[(size_t)k]) continue;
            if (spellCastObjective(e.id, k)) continue;   // (batch B: a spell cast on it counts, not the kill)
            if (e.kills[k] >= q->killCount[(size_t)k]) continue;
            ++e.kills[k];
            // QuestProgress: spell = quest, value = the new count, flags = the objective, b = the creature
            emit(SimEvent::QuestProgress, player_ ? player_->guid : 0, victim.guid, e.id, e.kills[k], 0, (uint8_t)k);
        }
        updateQuestComplete(e, *q);
    }
}

bool World::acceptQuest(uint32_t id, uint32_t nowMs, uint8_t* reason, bool force) {
    if (reason) *reason = 0;
    const QuestDef* q = data_ ? data_->quest(id) : nullptr;
    if (!q || !player_) { if (reason) *reason = 2; return false; }
    const QuestBlock b = force ? QuestOk : questBlock(*q);
    int failedSlot = -1;   // parity audit Q4: re-taking a failed quest resets it in its existing slot
    for (int i = 0; i < (int)questLog_.size(); ++i)
        if (questLog_[(size_t)i].id == id && questLog_[(size_t)i].failed) failedSlot = i;
    if (force && failedSlot < 0)
        for (const QuestLogEntry& le : questLog_) if (le.id == id) { if (reason) *reason = 13; return false; }
    if (b == QuestInLog) { if (reason) *reason = 13; return false; }
    // parity audit Q1: vMaNGOS sends INVALIDREASON_DONT_HAVE_REQ (0) for level/class/skill/rep/prev and
    // the race text (6) only for race; the log-full refusal is CanAddQuest's, at accept time only
    if (b == QuestRace) { if (reason) *reason = 6; return false; }
    if (b != QuestOk) { if (reason) *reason = 0; return false; }
    if (!force && failedSlot < 0 && questLog_.size() >= kQuestLogMax) { if (reason) *reason = 255; return false; }
    // parity audit Q4: GiveQuestSourceItemIfNeed tops up only the missing source items, counting the
    // bank and what is worn; already stocked needs no bag space (banking the src item and re-accepting
    // used to duplicate it)
    const uint32_t srcNeed = q->srcItem ? (q->srcCount ? q->srcCount : 1) : 0;
    const uint32_t srcHeld = q->srcItem ? countPlayerItem(q->srcItem, true) + (countQuestItem(q->srcItem) - countPlayerItem(q->srcItem)) : 0;
    // I6: CanStoreNewItem simulation for the missing copies - stack room and bag family count, not raw slots
    if (srcNeed > srcHeld && !canStoreAfter({}, {{q->srcItem, srcNeed - srcHeld}})) { if (reason) *reason = 4; return false; }
    if (failedSlot >= 0) {
        const uint8_t keepSlot = questLog_[(size_t)failedSlot].slot;   // re-taken in its existing slot
        questLog_[(size_t)failedSlot] = QuestLogEntry{id};
        questLog_[(size_t)failedSlot].slot = keepSlot;
    } else {
        // remainders 23 (Q4): AddQuest takes FindQuestSlot(0), the first empty log slot -
        // the log is sparse, abandoning/turning in leaves a hole the next quest fills,
        // the others keep their slots (they used to compact up)
        bool used[kQuestLogMax] = {};
        for (const QuestLogEntry& le : questLog_) if (le.slot < kQuestLogMax) used[le.slot] = true;
        QuestLogEntry e; e.id = id;
        e.slot = 0; while (e.slot < kQuestLogMax && used[e.slot]) ++e.slot;
        questLog_.push_back(e);
        std::sort(questLog_.begin(), questLog_.end(),
                  [](const QuestLogEntry& a, const QuestLogEntry& b) { return a.slot < b.slot; });
    }
    // parity audit Q4: AddQuest destroys the quest-starting item unless it is also a required or
    // source item (abandon hands it back); a dead "This Item Begins a Quest" item no longer lingers
    if (data_) if (auto it = data_->questStartItem.find(id); it != data_->questStartItem.end() && it->second != q->srcItem) {
        bool required = false;
        for (int k = 0; k < 4; ++k) required = required || q->reqItem[(size_t)k] == it->second;
        if (!required) removeItemsEverywhere(it->second, 1);
    }
    if (srcNeed > srcHeld) addItemToPlayer(q->srcItem, (uint16_t)(srcNeed - srcHeld), nowMs);
    emit(SimEvent::QuestProgress, player_->guid, 0, id, 0, 0, 0xFF);   // flags 0xFF: accepted (the log changed)
    refreshQuestItems();   // items it wants may be in the bags already; a delivery/talk-to quest completes
                           // through canCompleteQuest there (parity audit Q2: the old force-set overrode
                           // the reputation and money objectives refresh had just checked)
    return true;
}

bool World::abandonQuest(int slot) {
    // remainders 23 (Q4): the slot is a log slot (CMSG_QUESTLOG_REMOVE_QUEST), not a list
    // index - RemoveQuestAtSlot clears that slot and leaves the rest where they are
    int at = -1;
    for (int i = 0; i < (int)questLog_.size(); ++i) if (questLog_[(size_t)i].slot == slot) at = i;
    if (at < 0) return false;
    const uint32_t id = questLog_[(size_t)at].id;
    const QuestDef* q = data_ ? data_->quest(id) : nullptr;
    questLog_.erase(questLog_.begin() + at);
    if (q) {
        // parity audit Q4: RemoveQuestAtSlot destroys every copy (bags, bank, equipped) of a required
        // item bonded to the quest (BIND_QUEST_ITEM 4/5); abandon/re-accept no longer instantly
        // re-completes from kept quest items. Non-bonded requirements (cloth, ore) are kept.
        for (int k = 0; k < 4; ++k) {
            const uint32_t item = q->reqItem[(size_t)k];
            const ItemStats* is = item && data_ ? data_->itemStat(item) : nullptr;
            if (is && (is->bonding == 4 || is->bonding == 5)) removeItemsEverywhere(item, 0xFFFFFFFFu);
        }
        const uint32_t startItem = data_ ? (data_->questStartItem.count(id) ? data_->questStartItem.at(id) : 0) : 0;
        // TakeOrReplaceQuestStartItems: the source items go only when the full count is held (bank and
        // worn included); the quest-starting item itself stays, or is handed back if accept consumed it
        if (q->srcItem && q->srcItem != startItem) {
            const uint32_t need = q->srcCount ? q->srcCount : 1;
            const uint32_t held = countPlayerItem(q->srcItem, true) + (countQuestItem(q->srcItem) - countPlayerItem(q->srcItem));
            if (held >= need) removeItemsEverywhere(q->srcItem, need);
        }
        if (startItem && startItem != q->srcItem) {
            bool required = false;
            for (int k = 0; k < 4; ++k) required = required || q->reqItem[(size_t)k] == startItem;
            const uint32_t held = countPlayerItem(startItem, true) + (countQuestItem(startItem) - countPlayerItem(startItem));
            if (!required && !held) addItemToPlayer(startItem, 1, 0);
        }
    }
    refreshQuestItems();   // another quest may want an item this abandon destroyed
    return true;
}

uint32_t World::questXp(const QuestDef& q) const { return (uint32_t)((float)questXpBase(q) * g_realm.xpQuest); }   // (realm rule: Rate.XP.Quest)

uint32_t World::questXpBase(const QuestDef& q) const {
    if (q.rewardXp) return q.rewardXp;   // the old packs' explicit XP, The Basics
    if (!player_) return 0;
    if (data_ && !data_->questRewXp.empty()) {
        // vMaNGOS Quest::XPValue: the database's RewXP, less when the player is 6+ levels above the quest (ceilf)
        const auto it = data_->questRewXp.find(q.id);
        const float full = it == data_->questRewXp.end() ? 0.0f : (float)it->second;
        if (full <= 0.0f) return 0;
        const int pl = (int)player_->level, ql = (int)q.level;
        if (pl <= ql + 5) return (uint32_t)std::ceil(full);
        if (pl == ql + 6) return (uint32_t)std::ceil(full * 0.8f);
        if (pl == ql + 7) return (uint32_t)std::ceil(full * 0.6f);
        if (pl == ql + 8) return (uint32_t)std::ceil(full * 0.4f);
        if (pl == ql + 9) return (uint32_t)std::ceil(full * 0.2f);
        return (uint32_t)std::ceil(full * 0.1f);
    }
    // (an older pack without QRXP: an approximation from RewMoneyMaxLevel)
    if (!q.moneyMaxLevel) return 0;
    // mangos (classic) Quest::XPValue: the full XP for a quest of level <= 60 is RewMoneyMaxLevel / 0.6, less
    // when the player is 6+ levels above the quest, rounded like the original
    double full = q.moneyMaxLevel / 0.6;
    const int diff = (int)player_->level - (int)q.level;
    if (diff == 6) full *= 0.8;
    else if (diff == 7) full *= 0.6;
    else if (diff == 8) full *= 0.4;
    else if (diff == 9) full *= 0.2;
    else if (diff > 9) full *= 0.1;
    uint32_t xp = (uint32_t)full;
    if (xp <= 100) xp = 5 * ((xp + 2) / 5);
    else if (xp <= 500) xp = 10 * ((xp + 5) / 10);
    else if (xp <= 1000) xp = 25 * ((xp + 12) / 25);
    else xp = 50 * ((xp + 25) / 50);
    return xp;
}

int World::turnInQuest(uint32_t id, uint32_t choice, uint32_t nowMs, uint32_t* xpOut, uint32_t* moneyOut) {
    if (xpOut) *xpOut = 0;
    if (moneyOut) *moneyOut = 0;
    const QuestDef* q = data_ ? data_->quest(id) : nullptr;
    if (!q || !player_) return 2;
    size_t at = questLog_.size();
    for (size_t i = 0; i < questLog_.size(); ++i)
        if (questLog_[i].id == id) at = i;
    if (at == questLog_.size()) return 2;
    if (questDone(id) && !(q->flags & kQuestRepeatable)) return 2;   // parity audit Q4: CanRewardQuest, no double reward
    refreshQuestItems();
    if (!questLog_[at].complete) return 20;
    if (q->money < 0 && player_->money < (uint32_t)(-q->money)) return 22;
    // room for the rewards (RewardQuest pre-checks CanStoreNewItem for each): simulate the whole
    // exchange - required/source items out, rewards in, stacking and bag families honoured - so a
    // reward that only fits a herb bag, or needs two slots, refuses the turn-in instead of vanishing,
    // and one that merges into an existing stack is not refused for want of a free slot
    bool anyChoice = false;
    for (int k = 0; k < 6; ++k) anyChoice = anyChoice || q->choiceItem[(size_t)k];
    if (anyChoice && (choice >= 6 || !q->choiceItem[choice])) {
        choice = 0;
        while (choice < 6 && !q->choiceItem[choice]) ++choice;
    }
    {
        std::vector<std::pair<uint32_t, uint32_t>> removes, adds;
        for (int k = 0; k < 4; ++k)
            if (q->reqItem[(size_t)k] && q->reqItemCount[(size_t)k]) removes.push_back({q->reqItem[(size_t)k], q->reqItemCount[(size_t)k]});
        if (q->srcItem) removes.push_back({q->srcItem, q->srcCount ? q->srcCount : 1});
        for (int k = 0; k < 4; ++k)
            if (q->rewItem[(size_t)k]) adds.push_back({q->rewItem[(size_t)k], q->rewCount[(size_t)k] ? q->rewCount[(size_t)k] : 1});
        if (anyChoice && choice < 6) adds.push_back({q->choiceItem[choice], q->choiceCount[choice] ? q->choiceCount[choice] : 1});
        if (!canStoreAfter(removes, adds)) return 4;
    }
    questRefreshSuppress_ = true;   // parity audit Q2: removing the required items must not un-complete the quest being rewarded
    for (int k = 0; k < 4; ++k)
        if (q->reqItem[(size_t)k] && q->reqItemCount[(size_t)k]) {
            // parity audit Q2: the worn copy counted toward the objective, so it is taken too (the bank's is not)
            const uint32_t inBags = std::min<uint32_t>(countPlayerItem(q->reqItem[(size_t)k]), q->reqItemCount[(size_t)k]);
            if (inBags) removePlayerItems(q->reqItem[(size_t)k], inBags);
            if (inBags < q->reqItemCount[(size_t)k]) {
                CharacterProfile& p = profiles_[0];
                uint32_t left = q->reqItemCount[(size_t)k] - inBags;
                for (int i = 0; i < 19 && left; ++i) {
                    if (p.equipment[(size_t)i] != q->reqItem[(size_t)k]) continue;
                    const uint32_t have = p.equipCount[(size_t)i] ? p.equipCount[(size_t)i] : 1;
                    const uint32_t take = std::min(have, left);
                    left -= take;
                    if (take < have) { p.equipCount[(size_t)i] = (uint16_t)(have - take); break; }
                    p.equipment[(size_t)i] = 0; p.equipCount[(size_t)i] = 1; p.durLost[(size_t)i] = 0;
                    p.equipEnch[(size_t)i] = ItemEnchants();
                    p.equipBound &= ~(1u << i); p.equipCrafted &= ~(1u << i);
                }
                recomputeGear();
            }
        }
    if (q->srcItem)   // parity audit Q4: banked/worn copies escape no longer (vMaNGOS leaves a non-required
        removeItemsEverywhere(q->srcItem, q->srcCount ? q->srcCount : 1);   // src item; VitaWoW cleaning it is kept, consistently)
    questRefreshSuppress_ = false;
    questLog_.erase(questLog_.begin() + (long)at);
    if (!questDone(id)) questsDone_.insert(std::upper_bound(questsDone_.begin(), questsDone_.end(), id), id);
    // (parity sweep 4: at the last level the quest's XP is gold instead, RewMoneyMaxLevel x Rate.Drop.Money - patch 1.10)
    const bool maxLevel = player_->level >= 60;
    const uint32_t xp = maxLevel ? 0 : questXp(*q);
    if (xp) addXp(*player_, xp, nowMs);
    rewardQuestReputation(id, q->level);   // WoWVita step 7
    uint32_t money = 0;
    if (maxLevel && q->moneyMaxLevel > 0) {
        const uint32_t gold = (uint32_t)((float)q->moneyMaxLevel * g_realm.dropMoney);
        money += gold;
        addMoneyToPlayer(gold, nowMs);
    }
    if (q->money > 0) { money += (uint32_t)q->money; addMoneyToPlayer((uint32_t)q->money, nowMs); }
    else if (q->money < 0) { player_->money -= (uint32_t)(-q->money); profiles_[0].money = player_->money; }
    for (int k = 0; k < 4; ++k)
        if (q->rewItem[(size_t)k]) addItemToPlayer(q->rewItem[(size_t)k], q->rewCount[(size_t)k] ? q->rewCount[(size_t)k] : 1, nowMs);
    if (anyChoice && choice < 6)
        addItemToPlayer(q->choiceItem[choice], q->choiceCount[choice] ? q->choiceCount[choice] : 1, nowMs);
    // (parity sweep 4: the spell it teaches or casts - Defensive Stance, Tame Beast, Summon Voidwalker, Bear Form ...;
    // vMaNGOS RewardQuest: RewSpellCast, else RewSpell, cast on the player)
    if (auto qs = data_->questSpells.find(id); qs != data_->questSpells.end() && useSpellEngine()) {
        const uint32_t sp = qs->second.cast ? qs->second.cast : qs->second.learn;
        if (sp && data_->spellInfo(sp)) castSpell(*player_, sp, player_->guid, nullptr, nowMs, true, 0);
    }
    if (xpOut) *xpOut = xp;
    if (moneyOut) *moneyOut = money;
    refreshQuestItems();
    return 0;
}

void World::setQuestState(const std::vector<QuestLogEntry>& log, const std::vector<uint32_t>& done) {
    questLog_.clear();
    for (const QuestLogEntry& e : log)
        if (data_ && data_->quest(e.id) && questLog_.size() < kQuestLogMax) questLog_.push_back(e);
    {   // remainders 23 (Q4): slots are sparse and unique; an older save has none recorded
        // (all zero), so duplicates/out-of-range take the first free slot in log order
        bool used[kQuestLogMax] = {};
        for (QuestLogEntry& e : questLog_) {
            if (e.slot >= kQuestLogMax || used[e.slot]) {
                e.slot = 0; while (e.slot < kQuestLogMax && used[e.slot]) ++e.slot;
            }
            if (e.slot < kQuestLogMax) used[e.slot] = true;
        }
        std::sort(questLog_.begin(), questLog_.end(),
                  [](const QuestLogEntry& a, const QuestLogEntry& b) { return a.slot < b.slot; });
    }
    questsDone_ = done;
    std::sort(questsDone_.begin(), questsDone_.end());
    questsDone_.erase(std::unique(questsDone_.begin(), questsDone_.end()), questsDone_.end());
    // the counts as they are now (items may have been sold while the quest data changed)
    if (data_)
        for (QuestLogEntry& e : questLog_)
            if (const QuestDef* q = data_->quest(e.id)) {
                for (int k = 0; k < 4; ++k)
                    if (q->reqItem[(size_t)k]) e.items[k] = (uint16_t)std::min<uint32_t>(countQuestItem(q->reqItem[(size_t)k]), 65535u);
                e.complete = canCompleteQuest(e, *q);   // parity audit Q2: explored/event/rep/money count at load too
            }
}

}  // namespace offline
}  // namespace w3n
