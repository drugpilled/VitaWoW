// offline_jobtest.cpp - `.dbg jobtest <profession>`: automatic audits of the professions in an isolated world. Each suite
// builds a throwaway character in its own World (heap allocated, never the live one), gives it skills, tools, reagents,
// trainers' spells and objects as it needs them, asserts what vMaNGOS (1.12) would do, and reports PASS / FAIL lines and a
// summary. Mining and Riding live in offline_debug.cpp (they came first); everything else is here. The live character, its
// bags, money, spells and save are never touched; a save round trip writes and deletes "<save>.jobtest".
#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "offline_server.hpp"

namespace w3n {
namespace offline {

// The isolated test world: one character, nothing else of the player's (a friend of World)
class JobTestWorld {
public:
    JobTestWorld(const WorldData* data, uint32_t nowMs) : t(nowMs + 1000), data_(data) {}
    World& w() { return *world_; }
    Entity* me = nullptr;
    uint32_t t;

    bool fresh(uint8_t race, uint8_t cls, uint16_t level, const char* name) {
        world_.reset();
        world_.reset(new World());
        std::unique_ptr<CharacterProfile> fp(new CharacterProfile());   // big: off the Vita's small stack
        fp->name = name; fp->race = race; fp->cls = cls; fp->level = level; fp->money = 0;
        world_->setData(data_);
        world_->reset(t, 12345, *fp, {}, false);
        me = world_->player();
        if (me) { world_->recalcStats(*me); me->hp = (int32_t)me->maxHp; }
        return me != nullptr;
    }
    void release() { world_.reset(); me = nullptr; }
    void step(uint32_t ms = 100) { world_->step(t += ms); }
    void settle() {
        for (int i = 0; i < 200 && (world_->spellState(*me).castSpell || world_->spellState(*me).channelSpell); ++i) step(100);
        step(100);
    }
    uint32_t countOf(uint32_t entry) const { return world_->countPlayerItem(entry); }
    void clearBags() {
        std::vector<std::pair<uint32_t, uint32_t>> left;
        const CharacterProfile& pr = world_->playerProfile();
        for (uint8_t i = 0; i < pr.bagCount; ++i) if (pr.bag[i].slot < kKeyringV) left.push_back({pr.bag[i].entry, pr.bag[i].count});
        for (auto& [e, c] : left) world_->removePlayerItems(e, c);
    }
    void fillBags(uint32_t filler) { while (world_->freeBagSlots()) { const uint32_t f = world_->freeBagSlots(); world_->addItemToPlayer(filler, 1, t); if (world_->freeBagSlots() == f) break; } }
    void setSkill(uint16_t skill, uint16_t value, uint16_t max) {
        auto& v = world_->skills_[skill];
        v.value = value; v.max = max;
        world_->skillsDirty = true;
    }
    uint16_t skill(uint16_t id) const { auto it = world_->skills().find(id); return it == world_->skills().end() ? 0 : it->second.value; }
    uint16_t skillMax(uint16_t id) const { auto it = world_->skills().find(id); return it == world_->skills().end() ? 0 : it->second.max; }
    Entity* object(uint32_t entry, float dx = 1.5f) { return world_->summonObject(entry, me->x + dx, me->y, me->z, 0.0f, 3600000, t); }
    Entity* creature(uint32_t entry, float dx = 2.0f) { return world_->summonCreature(entry, me->x + dx, me->y, me->z, 0.0f, 3600000, t); }
    void remove(Entity* e) { if (e && e->used) { e->despawnMs = t + 1; step(200); } }
    void removeGuid(uint64_t g) { if (Entity* e = world_->gameObject(g)) remove(e); else if (Entity* c = world_->entity(g)) remove(c); }
    // a cast to its end: 0 done, else the refusal at the start or the failure at the end
    uint8_t cast(uint32_t spell, uint64_t target = 0) {
        world_->spellState(*me).gcdEnd = 0;
        world_->spellState(*me).cooldownEnd.clear();
        world_->spellState(*me).categoryEnd.clear();
        world_->clearEvents();
        const uint8_t r = world_->castSpell(*me, spell, target ? target : me->guid, nullptr, t, false, 0);
        if (r) return r;
        uint8_t fail = 0;
        auto scan = [&]() {
            for (int e = 0; e < world_->eventCount(); ++e)
                if (world_->events()[e].type == SimEvent::CastFailed && world_->events()[e].spell == spell) fail = world_->events()[e].flags ? world_->events()[e].flags : 255;
        };
        scan();
        for (int i = 0; i < 200 && !fail && (world_->spellState(*me).castSpell || world_->spellState(*me).channelSpell); ++i) { step(100); scan(); }
        step(100); scan();
        return fail;
    }
    // a cast on a bag item (an enchantment, Disenchant): index into the bags, or 100 + slot for a worn item
    uint8_t castOnItem(uint32_t spell, int index) {
        world_->setSpellItemTarget(index, 0x40000000ull | (0x2000u + (uint32_t)std::max(0, index)));
        return cast(spell);
    }
    // use a bag item (on this unit, or on a bag item / worn item: index, 100 + slot), to the end of its cast
    uint8_t use(uint32_t entry, int onItem = -1, uint64_t target = 0) {
        world_->spellState(*me).gcdEnd = 0;
        if (onItem >= 0) world_->setSpellItemTarget(onItem, 0x40000000ull | (0x2000u + (uint32_t)onItem));
        world_->clearEvents();
        const uint8_t r = world_->useItem(bagIndex(entry), target ? target : me->guid, t);
        if (r) return r;
        settle();
        return 0;
    }
    int32_t healedBy(uint32_t spell) const {   // the heals of a spell among the events since the last cast or use
        int32_t v = 0;
        for (int e = 0; e < world_->eventCount(); ++e) if (world_->events()[e].type == SimEvent::Heal && world_->events()[e].spell == spell) v += world_->events()[e].value;
        return v;
    }
    // Fishing: cast, the fish bites at once (the timing is tested apart), click the bobber: 0 not hooked, 1 got away, 2 caught
    uint8_t fishOnce(bool waitForBite = true) {
        world_->spellState(*me).gcdEnd = 0;
        const uint8_t r = world_->castSpell(*me, 7620, me->guid, nullptr, t, false, 0);
        if (r) return 100 + r;
        step(100);
        Entity* b = world_->bobber_ ? world_->gameObject(world_->bobber_) : nullptr;
        if (!b) return 99;
        if (waitForBite) { world_->biteAtMs_ = 0; b->despawnMs = t + 4000; }
        const uint8_t got = world_->useBobber(*b, t);
        step(100);
        if (got == 2) { for (int i = 0; i < b->lootCount; ++i) world_->takeLoot(*b, i, t); b->despawnMs = t; step(100); }
        return got;
    }
    Entity* bobber() { return world_->bobber_ ? world_->gameObject(world_->bobber_) : nullptr; }
    uint32_t biteAt() const { return world_->biteAtMs_; }
    void setArea(uint32_t area) { world_->areaId = area; world_->zoneId = area; }
    // the end-of-cast checks of a spell on a bag item (a lockbox), without casting
    uint8_t finalCheckOnItem(uint32_t spell, int index) {
        const SpellInfo* s = data_->spellInfo(spell);
        if (!s) return 255;
        world_->curItemTarget_ = (int16_t)index;
        const uint8_t r = world_->tradeCastFinalCheck(*me, *s, me, nullptr);
        world_->curItemTarget_ = -1;
        return r;
    }
    int32_t lockReq(uint32_t item) const { return world_->itemLockSkillReq(item); }
    void levelTo(uint16_t level) { me->level = (uint8_t)level; world_->refreshSkills(); }
    void combatGain(Entity& foe, bool defence) { world_->combatSkillGain(*me, foe, defence); }
    void melee(Entity& foe, uint32_t spell) { world_->meleeHit(*me, foe, 1, spell ? data_->spellInfo(spell) : nullptr, 0, t); }
    void shoot(Entity& foe, uint32_t spell) { world_->rangedShot(*me, foe, spell, t); }
    void setForm(uint8_t form) { world_->spellState(*me).form = form; }
    bool aura(const Entity& e, uint32_t spell) const { return world_->hasAuraFrom(e, spell); }
    const UnitSpellState* spells() const { return world_->spellStateIf(*me); }
    int bagIndex(uint32_t entry) const {
        const CharacterProfile& pr = world_->playerProfile();
        for (uint8_t i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == entry) return i;
        return -1;
    }
    // a game object of this type and data0 (a forge, an anvil, a cooking fire ...) from the pack's templates
    uint32_t focusTemplate(uint32_t focus) const {
        for (const GoTemplate& g : data_->goTemplates) if (g.type == 8 && g.data[0] == focus) return g.entry;
        return 0;
    }
    // World's own (friend): the profession internals a suite drives directly
    void gatherGain(uint16_t skill, uint16_t req, uint32_t mult = 1) { world_->gatherSkillGain(skill, req, mult); }
    uint8_t finalCheck(uint32_t spell, Entity* target) { const SpellInfo* s = data_->spellInfo(spell); return s ? world_->tradeCastFinalCheck(*me, *s, target, nullptr) : 255; }
    // a dead creature of this level (and rank), its loot rolled as a kill rolls it
    Entity* corpse(uint32_t entry, uint16_t level, uint8_t rank = 0) {
        Entity* c = creature(entry, 2.0f);
        if (!c) return nullptr;
        c->level = (uint8_t)level; c->rank = rank;
        world_->engineDamageForTest(*me, *c, (int32_t)c->hp + 100000, 0, 0, t, 0, false);
        step(100);
        return c;
    }
    // loot it all (the corpse then becomes skinnable)
    void lootAll(Entity& c) {
        for (int i = 0; i < c.lootCount; ++i) world_->takeLoot(c, i, t);
        world_->takeLootMoney(c, t);
        if (!c.lootCount && !c.lootMoney && !c.looted) { c.looted = true; world_->markSkinnable(c); }
    }
    void craftGain(uint32_t spell) { world_->craftSkillGain(spell); }
    bool unlearn(uint16_t skill) { return world_->unlearnSkill(skill); }
    const WorldData* data_;

private:
    std::unique_ptr<World> world_;
};


namespace {

using Check = std::function<void(bool, const std::string&)>;
constexpr uint16_t kSkinning = 393, kFishing = 356, kEnchanting = 333, kLockpicking = 633;
std::string num(long long v) { return std::to_string(v); }

// One rank of a profession: the trainer's teaching spell (0 = not from a trainer), the rank spell it teaches, how
// else it is learned (a book item or a quest), and the skill a trainer asks for it
struct Rank { uint32_t teach, learned, book, quest; uint16_t reqSkill; };
struct Spec {
    const char* key;
    const char* name;
    uint16_t skill;
    bool primary;
    Rank ranks[4];
};

// The rank spells and how 1.12 teaches them (vMaNGOS npc_trainer / item_template / quest_template)
const Spec kSpecs[] = {
    {"herbalism", "Herbalism", 182, true, {{2372, 2366, 0, 0, 0}, {2373, 2368, 0, 0, 50}, {3571, 3570, 0, 0, 125}, {11994, 11993, 0, 0, 200}}},
    {"skinning", "Skinning", 393, true, {{8615, 8613, 0, 0, 0}, {8619, 8617, 0, 0, 50}, {8620, 8618, 0, 0, 125}, {10769, 10768, 0, 0, 200}}},
    {"blacksmithing", "Blacksmithing", 164, true, {{2020, 2018, 0, 0, 0}, {2021, 3100, 0, 0, 50}, {3539, 3538, 0, 0, 125}, {9786, 9785, 0, 0, 200}}},
    {"engineering", "Engineering", 202, true, {{4039, 4036, 0, 0, 0}, {4040, 4037, 0, 0, 50}, {4041, 4038, 0, 0, 125}, {12657, 12656, 0, 0, 200}}},
    {"alchemy", "Alchemy", 171, true, {{2275, 2259, 0, 0, 0}, {2280, 3101, 0, 0, 50}, {3465, 3464, 0, 0, 125}, {11612, 11611, 0, 0, 200}}},
    {"leatherworking", "Leatherworking", 165, true, {{2155, 2108, 0, 0, 0}, {2154, 3104, 0, 0, 50}, {3812, 3811, 0, 0, 125}, {10663, 10662, 0, 0, 200}}},
    {"tailoring", "Tailoring", 197, true, {{3911, 3908, 0, 0, 0}, {3912, 3909, 0, 0, 50}, {3913, 3910, 0, 0, 125}, {12181, 12180, 0, 0, 200}}},
    {"enchanting", "Enchanting", 333, true, {{7414, 7411, 0, 0, 0}, {7415, 7412, 0, 0, 50}, {7416, 7413, 0, 0, 125}, {13921, 13920, 0, 0, 200}}},
    // secondary skills: Apprentice and Journeyman from a trainer, Expert from a book, Artisan from a quest
    {"fishing", "Fishing", 356, false, {{7733, 7620, 0, 0, 0}, {7734, 7731, 0, 0, 50}, {0, 7732, 16083, 0, 125}, {0, 18248, 0, 6607, 200}}},
    {"cooking", "Cooking", 185, false, {{2551, 2550, 0, 0, 0}, {3412, 3102, 0, 0, 50}, {0, 3413, 16072, 0, 125}, {0, 18260, 0, 6610, 200}}},
    {"firstaid", "First Aid", 129, false, {{3279, 3273, 0, 0, 0}, {3280, 3274, 0, 0, 50}, {0, 7924, 16084, 0, 125}, {0, 10846, 0, 6622, 200}}},
};

const Spec* specOf(const std::string& key) {
    for (const Spec& s : kSpecs) if (key == s.key) return &s;
    return nullptr;
}

// The automatic abilities of a skill at a value, for this race and class (vMaNGOS UpdateSkillTrainedSpells)
std::vector<uint32_t> autoAbilities(const WorldData& d, uint16_t skill, uint16_t value, uint8_t race, uint8_t cls) {
    std::vector<uint32_t> out;
    for (const auto& kv : d.skillBySpell) {
        const SkillAbility& a = kv.second;
        if (a.skill != skill || !a.learnOnGet || a.reqSkillValue > value || !d.spellInfo(a.spell)) continue;
        if (a.raceMask && !(a.raceMask & (1u << (race - 1)))) continue;
        if (a.classMask && !(a.classMask & (1u << (cls - 1)))) continue;
        out.push_back(a.spell);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// ---------------------------------------------------------------- the shared parts
// Ranks: the data (trainer offers, books, quests), learning each in turn (skill and cap), the automatic abilities, the
// profession slot, the cap, unlearning and learning again, and the save round trip of skill, rank and a known spell.
void rankSuite(JobTestWorld& j, const Spec& sp, const Check& check, const std::string& savePath) {
    const WorldData& d = *j.data_;
    for (int i = 0; i < 4; ++i) {
        const Rank& r = sp.ranks[i];
        const std::string tag = std::string(sp.name) + " rank " + num(i + 1) + " (" + num(r.learned) + ")";
        const SpellInfo* ls = d.spellInfo(r.learned);
        bool step = false;
        if (ls) for (int k = 0; k < 3; ++k) if ((ls->effect[k] == 118 || ls->effect[k] == 44) && ls->miscValue[k] == sp.skill) step = true;
        check(ls && step, tag + " spell sets the skill");
        if (r.teach) {
            const TrainerLine* offer = nullptr;
            for (const auto& tr : d.trainers) for (const TrainerLine& l : tr.second.lines) if (l.spell == r.teach) offer = &l;
            const SpellInfo* ts = d.spellInfo(r.teach);
            bool teaches = false;
            if (ts) for (int k = 0; k < 3; ++k) if (ts->effect[k] == 36 && ts->triggerSpell[k] == r.learned) teaches = true;
            check(offer && teaches, tag + " is offered by a trainer (" + num(r.teach) + ")");
            if (offer) check(offer->reqSkillValue == r.reqSkill && (!r.reqSkill || offer->reqSkill == sp.skill),
                             tag + " trainer asks " + std::string(sp.name) + " " + num(r.reqSkill) + " (data: " + num(offer->reqSkillValue) + ")");
        }
        if (r.book) {
            const ItemStats* is = d.itemStat(r.book);
            bool teaches = false;
            if (is) for (const ItemSpell& s : is->spells) {
                const SpellInfo* bs = d.spellInfo(s.spell);
                if (bs) for (int k = 0; k < 3; ++k) if (bs->effect[k] == 36 && bs->triggerSpell[k] == r.learned) teaches = true;
            }
            check(d.item(r.book) && teaches && is->requiredSkill == sp.skill && is->requiredSkillRank == r.reqSkill,
                  tag + " is taught by the book " + num(r.book) + " at " + num(r.reqSkill));
        }
        if (r.quest) {
            auto q = d.questSpells.find(r.quest);
            check(q != d.questSpells.end() && q->second.learn == r.learned, tag + " is the reward of quest " + num(r.quest));
        }
    }
    if (!j.fresh(1, 1, 60, "JobTest")) { check(false, "isolated character created"); return; }
    World& w = j.w();
    check(!w.skills().count(sp.skill), "a fresh character has no " + std::string(sp.name));
    const uint32_t slots0 = w.professionPointsFree();
    for (int i = 0; i < 4; ++i) {
        const Rank& r = sp.ranks[i];
        if (i) j.setSkill(sp.skill, r.reqSkill, (uint16_t)(i * 75));
        w.learnSpell(r.learned, true);
        const std::string tag = std::string(sp.name) + " rank " + num(i + 1);
        check(j.skill(sp.skill) == (i ? r.reqSkill : 1) && j.skillMax(sp.skill) == (i + 1) * 75,
              tag + ": skill " + num(j.skill(sp.skill)) + "/" + num(j.skillMax(sp.skill)) + " (" + num(i ? r.reqSkill : 1) + "/" + num((i + 1) * 75) + " expected)");
        bool all = true;
        std::string missing;
        for (uint32_t a : autoAbilities(d, sp.skill, j.skill(sp.skill), 1, 1))
            if (!w.knowsWholeSpell(a)) { all = false; missing += " " + num(a); }
        check(all, tag + ": automatic abilities known" + (missing.empty() ? std::string() : " (missing" + missing + ")"));
    }
    check(w.professionPointsFree() == (sp.primary ? slots0 - 1 : slots0),
          std::string(sp.name) + (sp.primary ? " takes one primary profession slot" : " takes no primary profession slot"));
    // the cap
    j.setSkill(sp.skill, 300, 300);
    j.gatherGain(sp.skill, 300);
    check(j.skill(sp.skill) == 300, "no skill-up past 300");
    // the save round trip
    {
        j.setSkill(sp.skill, 212, 300);
        std::unique_ptr<OfflineSaveData> sdp(new OfflineSaveData()), backp(new OfflineSaveData());
        OfflineSaveData& sd = *sdp;
        sd.active = 0;
        sd.player = w.playerProfile();
        sd.roster[0] = sd.player;
        sd.rosterBook[0] = w.spellBook();
        sd.rosterSkills[0] = w.skillsBlob();
        const std::string tmp = savePath + ".jobtest";
        std::string err;
        const bool ok = saveOffline(tmp.c_str(), sd, err) && loadOffline(tmp.c_str(), *backp, err);
        std::remove(tmp.c_str());
        bool kept = false;
        if (ok) {
            const auto& book = backp->rosterBook[0];
            const bool hasRank = std::find(book.begin(), book.end(), sp.ranks[3].learned) != book.end();
            const auto& blob = backp->rosterSkills[0];
            for (size_t i = 0; i + 1 < blob.size(); i += 2)
                if ((blob[i] & 0xFFFF) == sp.skill && (blob[i + 1] & 0xFFFF) == 212 && (blob[i + 1] >> 16) == 300) kept = hasRank;
        }
        check(ok && kept, std::string(sp.name) + " 212/300 and its Artisan rank survive a save and reload");
    }
    // unlearning, and learning again
    {
        const std::vector<uint32_t> abilities = autoAbilities(d, sp.skill, 300, 1, 1);
        check(j.unlearn(sp.skill), std::string(sp.name) + " can be unlearned");
        bool left = false;
        for (int i = 0; i < 4; ++i) left = left || w.knowsWholeSpell(sp.ranks[i].learned);
        for (uint32_t a : abilities) left = left || w.knowsWholeSpell(a);
        check(!w.skills().count(sp.skill) && !left, "unlearning removes the skill, its ranks and its abilities");
        check(w.professionPointsFree() == slots0, "unlearning gives the profession slot back");
        w.learnSpell(sp.ranks[0].learned, true);
        check(j.skill(sp.skill) == 1 && j.skillMax(sp.skill) == 75 && !w.knowsWholeSpell(sp.ranks[1].learned),
              "learning Apprentice again starts at 1/75");
        j.unlearn(sp.skill);
    }
}

// A crafting recipe: tool, spell focus, reagents, the made item and its stack, a full pack, the skill-up only when an item
// was made, the cast interrupted by moving; then the difficulty colours (vMaNGOS UpdateCraftSkill: orange < yellow <
// green ((yellow + grey) / 2) < grey). The character must know the skill; the recipe is learned here.
struct Recipe {
    uint32_t spell;
    const char* name;
    uint32_t equipTool = 0;   // a tool that can be worn instead (the Blacksmith Hammer is a mace): checked in the hand too
};

void recipeSuite(JobTestWorld& j, uint16_t skill, const Recipe& rc, const Check& check) {
    World& w = j.w();
    const WorldData& d = *j.data_;
    const SpellInfo* s = d.spellInfo(rc.spell);
    const std::string n = rc.name;
    check(s != nullptr, n + ": recipe " + num(rc.spell) + " in the pack");
    if (!s) return;
    uint32_t made = 0;
    for (int k = 0; k < 3; ++k) if (s->effect[k] == 24) made = s->itemType[k];
    const ItemTemplate* mt = d.item(made);
    check(made && mt, n + ": makes item " + num(made));
    const SkillAbility* ab = nullptr;
    for (auto r = d.skillBySpell.equal_range(rc.spell); r.first != r.second; ++r.first) if (r.first->second.skill == skill) ab = &r.first->second;
    check(ab && ab->maxValue >= ab->minValue && ab->minValue > 0, n + ": has its difficulty (yellow " + num(ab ? ab->minValue : 0) + ", grey " + num(ab ? ab->maxValue : 0) + ")");
    w.learnSpell(rc.spell, false);
    const uint16_t low = ab && ab->minValue > 1 ? (uint16_t)(ab->minValue - 1) : 1;   // orange: a skill-up every time
    j.setSkill(skill, low, 300);
    j.clearBags();
    std::vector<std::pair<uint32_t, uint32_t>> reag;
    for (int r = 0; r < 8; ++r) if (s->reagent[r] && s->reagentCount[r]) reag.push_back({s->reagent[r], s->reagentCount[r]});
    auto giveReagents = [&](uint32_t times) { for (auto& [e, c] : reag) w.addItemToPlayer(e, (uint16_t)(c * times), j.t); };
    auto reagentsHeld = [&](uint32_t times) { for (auto& [e, c] : reag) if (j.countOf(e) != c * times) return false; return true; };
    // the tool(s)
    auto tt = d.spellTotems.find(rc.spell);
    std::vector<uint32_t> tools;
    if (tt != d.spellTotems.end()) { if (tt->second.first) tools.push_back(tt->second.first); if (tt->second.second) tools.push_back(tt->second.second); }
    // the focus
    Entity* focus = nullptr;
    if (s->requiresSpellFocus) {
        const uint32_t ft = j.focusTemplate(s->requiresSpellFocus);
        check(ft != 0, n + ": a spell focus object for focus " + num(s->requiresSpellFocus) + " exists");
        giveReagents(1);
        for (uint32_t tl : tools) w.addItemToPlayer(tl, 1, j.t);
        check(j.cast(rc.spell) == 94 && reagentsHeld(1), n + ": refused away from its spell focus, nothing used");
        if (ft) focus = j.object(ft, 1.0f);
        j.clearBags();
    }
    if (!tools.empty()) {
        giveReagents(1);
        check(j.cast(rc.spell) == 120 && reagentsHeld(1), n + ": refused without its tool, nothing used");
        j.clearBags();
    }
    // no reagents
    if (!reag.empty()) {
        for (uint32_t tl : tools) w.addItemToPlayer(tl, 1, j.t);
        const uint32_t before = made ? j.countOf(made) : 0;
        check(j.cast(rc.spell) == 92 && (!made || j.countOf(made) == before), n + ": refused without its reagents");
        j.clearBags();
    }
    // made: reagents used, the item in the bags, the tool kept, an orange recipe teaches
    {
        for (uint32_t tl : tools) w.addItemToPlayer(tl, 1, j.t);
        giveReagents(1);
        const uint16_t v0 = j.skill(skill);
        const uint8_t r = j.cast(rc.spell);
        bool toolsKept = true;
        for (uint32_t tl : tools) toolsKept = toolsKept && j.countOf(tl) == 1;
        check(r == 0 && reagentsHeld(0) && made && j.countOf(made) >= 1, n + ": made (cast " + num(r) + "), its reagents used");
        check(toolsKept, n + ": its tools are not used up");
        check(j.skill(skill) == v0 + 1, n + ": an orange recipe raises the skill (" + num(v0) + " -> " + num(j.skill(skill)) + ")");
        j.clearBags();
    }
    // the tool in the hand (a worn hammer counts)
    if (rc.equipTool) {
        giveReagents(1);
        CharacterProfile& pr = w.playerProfileMutable();
        const uint32_t was = pr.equipment[15];
        pr.equipment[15] = rc.equipTool;
        const uint8_t r = j.cast(rc.spell);
        check(r == 0 && j.countOf(made) >= 1, n + ": a worn " + std::string(d.item(rc.equipTool) ? d.item(rc.equipTool)->name : "tool") + " counts (cast " + num(r) + ")");
        pr.equipment[15] = was;
        j.clearBags();
    }
    // a full pack: refused before anything is used (vMaNGOS CheckItems -> CanStoreNewItem)
    if (made && mt) {
        for (uint32_t tl : tools) w.addItemToPlayer(tl, 1, j.t);
        giveReagents(1);
        const uint16_t v0 = j.skill(skill);
        j.fillBags(6256);   // (fishing poles: one per slot)
        const uint8_t r = j.cast(rc.spell);
        check(r == 23 && reagentsHeld(1) && !j.countOf(made) && j.skill(skill) == v0, n + ": a full pack refuses it, nothing used, no skill (cast " + num(r) + ")");
        j.clearBags();
    }
    // interrupted by moving: nothing used, nothing made
    if (made && d.castTimeMs(*s, 60) > 0) {
        for (uint32_t tl : tools) w.addItemToPlayer(tl, 1, j.t);
        giveReagents(1);
        w.spellState(*j.me).gcdEnd = 0;
        const uint8_t r = w.castSpell(*j.me, rc.spell, j.me->guid, nullptr, j.t, false, 0);
        j.step(200);
        w.playerMoved(*j.me, j.t);
        j.settle();
        check(r == 0 && reagentsHeld(1) && !j.countOf(made), n + ": moving interrupts it, nothing used or made");
        j.clearBags();
    }
    // the difficulty colours: grey never, green 25%, yellow 75% (vMaNGOS SkillChance defaults)
    if (ab && ab->maxValue > ab->minValue) {
        auto rate = [&](uint16_t value, int n2) {
            int ups = 0;
            for (int i = 0; i < n2; ++i) { j.setSkill(skill, value, 300); j.craftGain(rc.spell); if (j.skill(skill) > value) ++ups; }
            return ups;
        };
        const uint16_t green = (uint16_t)((ab->minValue + ab->maxValue) / 2);
        const int yellow = rate(ab->minValue, 1000), greenUps = rate(green, 1000), grey = rate(ab->maxValue, 300);
        check(yellow > 700 && yellow < 800, n + ": yellow at " + num(ab->minValue) + " raises the skill 75% of the time (" + num(yellow / 10) + "%)");
        check(greenUps > 200 && greenUps < 300, n + ": green at " + num(green) + " 25% (" + num(greenUps / 10) + "%)");
        check(grey == 0, n + ": grey at " + num(ab->maxValue) + " never");
    }
    if (focus) j.remove(focus);
}

// ---------------------------------------------------------------- the professions
// Herbalism: like Mining's nodes (offline_debug.cpp) - herbs open once (data4..5 = 1), no tool, Find Herbs.
void herbalismSuite(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    unsigned herbs = 0, known = 0, agree = 0, compared = 0, single = 0;
    for (const GoTemplate& g : d.goTemplates) {
        if (g.gather != 1) continue;
        ++herbs;
        if (gatherLockFallback(g.data[0]) >= 0) ++known;
        if (g.data[4] <= 1 && g.data[5] <= 1) ++single;
        auto loot = d.goLoot.find(g.data[1]);
        check(g.type == 3 && loot != d.goLoot.end() && !loot->second.items.empty(), "herb " + num(g.entry) + " " + g.name + " is a chest with loot");
        if (const auto* lk = d.locks.lock(g.data[0]))
            for (const LockCase& c : *lk) if (c.type == 2 && c.index == 2) { ++compared; if ((int32_t)c.skill == gatherLockFallback(g.data[0])) ++agree; }
    }
    check(herbs > 0, "herb templates exported (" + num(herbs) + ")");
    check(known == herbs, "every herb lock has a Herbalism requirement (" + num(known) + "/" + num(herbs) + ")");
    check(agree == compared, "locks.txt agrees with the 1.12 fallback (" + num(agree) + "/" + num(compared) + ")");
    check(single == herbs, "herbs are picked once (data4..5 at most 1: " + num(single) + "/" + num(herbs) + ")");
    {   // world spawns: herbs are placed, come back after a respawn time, and most stand in a spawn pool (a random member)
        std::set<uint32_t> herbEntries;
        for (const GoTemplate& g : d.goTemplates) if (g.gather == 1) herbEntries.insert(g.entry);
        unsigned spawns = 0, timed = 0, pooled = 0;
        for (const GoSpawn& gs : d.goSpawns) {
            if (!herbEntries.count(gs.entry)) continue;
            ++spawns;
            if (gs.respawnMs > 0) ++timed;
            if (gs.pool) ++pooled;
        }
        check(spawns > 0 && timed == spawns, "herb spawns exported with respawn times (" + num(timed) + "/" + num(spawns) + ", " + num(pooled) + " in pools)");
    }
    if (!j.fresh(1, 1, 60, "HerbTest")) { check(false, "isolated herbalist created"); return; }
    World& w = j.w();
    w.learnSpell(2366, true);
    check(w.knowsWholeSpell(2383), "Find Herbs comes with Apprentice Herbalism");
    // Peacebloom (lock 29, skill 0): never fails from 25, gives a herb, one skill-up, then it is gone
    const uint32_t peace = [&] { for (const GoTemplate& g : d.goTemplates) if (g.gather == 1 && g.data[0] == 29) return g.entry; return 0u; }();
    const uint32_t lotus = [&] { for (const GoTemplate& g : d.goTemplates) if (g.gather == 1 && g.data[0] == 1124) return g.entry; return 0u; }();
    const uint32_t kings = [&] { for (const GoTemplate& g : d.goTemplates) if (g.gather == 1 && g.data[0] == 45) return g.entry; return 0u; }();
    check(peace && lotus && kings, "Peacebloom, Kingsblood and Black Lotus templates");
    if (!peace || !lotus || !kings) return;
    {
        j.setSkill(182, 25, 75);
        Entity* h = j.object(peace);
        const uint64_t g = h ? h->guid : 0;
        const uint32_t bag0 = w.playerProfile().bagCount;
        const uint8_t r = h ? j.cast(2366, g) : 255;
        Entity* cur = w.gameObject(g);
        check(r == 0 && cur && cur->lootCount > 0, "Peacebloom opens at Herbalism 25 (cast " + num(r) + ")");
        if (cur) {
            for (int i = 0; i < cur->lootCount; ++i) w.takeLoot(*cur, i, j.t);
            w.gameObjectLooted(*cur, j.t);
        }
        check(w.playerProfile().bagCount > bag0, "the herb is in the bags");
        cur = w.gameObject(g);
        check(!cur || !cur->used, "a picked herb is gone (one gathering per herb)");
        if (cur) j.remove(cur);
    }
    // the requirement, with and without locks.txt
    {
        j.setSkill(182, 120, 150);
        Entity* h = j.object(kings);
        check(h && j.cast(2366, h->guid) == 44, "Kingsblood refused at Herbalism 120 (needs 125)");
        if (h) j.remove(h);
        j.setSkill(182, 299, 300);
        h = j.object(lotus);
        check(h && j.cast(2366, h->guid) == 44, "Black Lotus refused at Herbalism 299 (needs 300)");
        if (h) j.remove(h);
        j.setSkill(182, 300, 300);
        int fails = 0, ok = 0;
        for (int i = 0; i < 20; ++i) {
            h = j.object(lotus);
            if (!h) break;
            const uint64_t g = h->guid;
            const uint8_t r = j.cast(2366, g);
            if (r == 122) ++fails; else if (r == 0) ++ok;
            j.removeGuid(g);
        }
        check(ok == 20 && fails == 0, "Black Lotus at Herbalism 300 never fails (" + num(ok) + " picked, " + num(fails) + " failed)");
    }
    // failed attempts (orange, vMaNGOS CheckCast): Kingsblood at 125 fails often; a failure keeps the herb and gives nothing
    {
        int fails = 0, bad = 0;
        for (int i = 0; i < 60; ++i) {
            j.setSkill(182, 125, 150);
            Entity* h = j.object(kings);
            if (!h) break;
            const uint64_t g = h->guid;
            const uint32_t bag0 = w.playerProfile().bagCount;
            const uint8_t r = j.cast(2366, g);
            Entity* cur = w.gameObject(g);
            if (r == 122) { ++fails; if (!cur || !cur->used || cur->lootCount || j.skill(182) != 125 || w.playerProfile().bagCount != bag0) ++bad; }
            j.removeGuid(g);
        }
        check(fails > 10 && fails < 50, "Kingsblood at Herbalism 125 sometimes fails (" + num(fails) + " of 60; about 40% expected)");
        check(bad == 0, "a failed attempt keeps the herb and gives no herb or skill");
    }
    // skill-up chances: Herbalism has no 75-point steps (yellow 75% at any skill)
    {
        int ups = 0;
        for (int i = 0; i < 1000; ++i) { j.setSkill(182, 150, 225); j.gatherGain(182, 125); if (j.skill(182) > 150) ++ups; }
        check(ups > 700 && ups < 800, "Herbalism 150 on a yellow herb: " + num(ups / 10) + "% skill-ups (75% expected, no steps)");
        ups = 0;
        for (int i = 0; i < 1000; ++i) { j.setSkill(182, 175, 225); j.gatherGain(182, 125); if (j.skill(182) > 175) ++ups; }
        check(ups > 200 && ups < 300, "a green herb: " + num(ups / 10) + "% (25% expected)");
        ups = 0;
        for (int i = 0; i < 300; ++i) { j.setSkill(182, 225, 225); j.gatherGain(182, 125); if (j.skill(182) > 225) ++ups; }
        check(ups == 0, "a herb at its cap teaches nothing");
    }
    // tracking: Find Herbs and Find Minerals are one tracker at a time
    {
        w.learnSpell(2580, true);
        const uint8_t r1 = j.cast(2383);
        int herbsOn = 0, minOn = 0;
        for (int i = 0; i < w.spellState(*j.me).auraCount; ++i) { herbsOn += w.spellState(*j.me).auras[i].spell == 2383; minOn += w.spellState(*j.me).auras[i].spell == 2580; }
        check(r1 == 0 && herbsOn == 1, "Find Herbs is on");
        const uint8_t r2 = j.cast(2580);
        herbsOn = minOn = 0;
        for (int i = 0; i < w.spellState(*j.me).auraCount; ++i) { herbsOn += w.spellState(*j.me).auras[i].spell == 2383; minOn += w.spellState(*j.me).auras[i].spell == 2580; }
        check(r2 == 0 && minOn == 1 && herbsOn == 0, "Find Minerals replaces Find Herbs");
        j.unlearn(182);
        check(!w.knowsWholeSpell(2383), "unlearning Herbalism takes Find Herbs");
    }
    // interrupted: no herb, no skill
    {
        w.learnSpell(2366, true);
        j.setSkill(182, 25, 75);
        Entity* h = j.object(peace);
        const uint64_t g = h ? h->guid : 0;
        const uint8_t r = h ? w.castSpell(*j.me, 2366, g, nullptr, j.t, false, 0) : 255;
        j.step(500);
        w.playerMoved(*j.me, j.t);
        j.settle();
        Entity* cur = w.gameObject(g);
        check(r == 0 && cur && cur->used && !cur->lootCount && j.skill(182) == 25, "moving interrupts herb gathering: no herb, no skill");
        j.removeGuid(g);
    }
}


// Skinning: vMaNGOS Spell::CheckCast SKINNING + EffectSkinning + Player::UpdateGatherSkill (75-point steps, elites x2)
void skinningSuite(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    if (!j.fresh(4, 3, 60, "Jobtest")) { check(false, "a test hunter"); return; }
    World& w = j.w();
    w.learnSpell(8613, false);
    j.setSkill(kSkinning, 300, 300);
    // the data
    auto tt = d.spellTotems.find(8613);
    check(tt != d.spellTotems.end() && tt->second.first == 7005, "Skinning needs a Skinning Knife (tool 7005)");
    uint32_t skinnable = 0, withLoot = 0;
    for (auto& [e, si] : d.skinning) { if (d.creature(e)) ++skinnable; if (d.creature(e) && d.skinLoot.count(si.lootId)) ++withLoot; }
    check(skinnable > 200 && withLoot * 100 >= skinnable * 95, "skinnable creatures have skinning loot (" + num(withLoot) + "/" + num(skinnable) + ")");
    const uint32_t beast = 3466, elite = 5056;   // Zhevra Courser, Deviate Dreadfang (elite)
    check(d.skinning.count(beast) && d.skinning.count(elite) && d.creature(elite) && d.creature(elite)->rank == 1, "the test beasts are skinnable (3466, 5056 elite)");
    uint32_t notSkinnable = 0;
    for (const auto& c : d.creatures) if (c.entry && !d.skinning.count(c.entry) && c.entry != beast) { notSkinnable = c.entry; break; }
    j.clearBags();
    // a living beast: nothing to skin
    if (Entity* live = j.creature(beast)) {
        w.addItemToPlayer(7005, 1, j.t);
        const uint8_t r = j.cast(8613, live->guid);
        check(r == 10 || r == 116, "a living beast cannot be skinned (cast " + num(r) + ")");
        j.remove(live);
    }
    // not looted yet
    Entity* c = j.corpse(beast, 20);
    check(c && c->dead, "a beast killed for the test");
    if (!c) return;
    c->lootCount = 1; c->loot[0].item = 2934; c->loot[0].count = 1; c->loot[0].taken = false; c->looted = false; c->skinState = 0;
    uint8_t r = j.cast(8613, c->guid);
    check(r == 112, "an unlooted corpse: \"Not looted\" (cast " + num(r) + ")");
    j.lootAll(*c);
    check(c->skinState == 1, "looted, it becomes skinnable");
    j.clearBags();
    r = j.cast(8613, c->guid);
    check(r == 120 && c->skinState == 1, "without a Skinning Knife: refused, still skinnable (cast " + num(r) + ")");
    w.addItemToPlayer(7005, 1, j.t);
    // the level requirement: level 20 needs 100 (refused at 99), level 15 needs 50, below 10 anyone
    j.setSkill(kSkinning, 99, 300);
    r = j.cast(8613, c->guid);
    check(r == 44 && c->skinState == 1, "a level 20 beast at Skinning 99: \"Requires Skinning 100\" (cast " + num(r) + ")");
    j.setSkill(kSkinning, 100, 300);
    check(j.finalCheck(8613, c) != 44, "and allowed at 100");
    c->level = 15; j.setSkill(kSkinning, 49, 300);
    check(j.cast(8613, c->guid) == 44, "a level 15 beast needs 50 (refused at 49)");
    c->level = 9; j.setSkill(kSkinning, 1, 300);
    // (the requirement is 0, yet 0 > irand(-24, 38) still fails 24 times in 63: vMaNGOS Spell::CheckCast skinning)
    check(j.finalCheck(8613, c) != 44, "a level 9 beast: Skinning 1 is enough (no level refusal)");
    // failed attempts: req 100 at 100 fails when 100 > 75..137 (25 in 63: 40%); never at 125 and up
    c->level = 20;
    {
        int fails = 0;
        j.setSkill(kSkinning, 100, 300);
        for (int i = 0; i < 1000; ++i) if (j.finalCheck(8613, c) == 122) ++fails;
        check(fails > 340 && fails < 450, "level 20 at Skinning 100 fails 40% of the time (" + num(fails / 10) + "%)");
        j.setSkill(kSkinning, 125, 300);
        fails = 0;
        for (int i = 0; i < 300; ++i) if (j.finalCheck(8613, c) == 122) ++fails;
        check(fails == 0, "and never at 125");
        j.setSkill(kSkinning, 300, 300);
        c->level = 60;
        fails = 0;
        for (int i = 0; i < 300; ++i) if (j.finalCheck(8613, c) == 122) ++fails;
        check(fails == 0, "a level 60 beast at Skinning 300 never fails (no roll at the cap)");
        c->level = 20;
    }
    // moving interrupts it
    {
        j.setSkill(kSkinning, 150, 300);
        w.spellState(*j.me).gcdEnd = 0;
        const uint8_t r0 = w.castSpell(*j.me, 8613, c->guid, nullptr, j.t, false, 0);
        j.step(200);
        w.playerMoved(*j.me, j.t);
        j.settle();
        check(r0 == 0 && c->skinState == 1, "moving interrupts it, still skinnable (cast " + num(r0) + ", state " + num(c->skinState) + ")");
    }
    // skinned: the skin, the knife kept, once only
    if (c->skinState == 1) {
        j.setSkill(kSkinning, 150, 300);
        const uint16_t v0 = j.skill(kSkinning);
        r = j.cast(8613, c->guid);
        check(r == 0 && c->skinState == 2, "skinned (cast " + num(r) + ")");
        check(c->lootCount >= 1 || c->looted, "it leaves skinning loot (" + num(c->lootCount) + " items)");
        uint32_t skins = 0;
        for (int i = 0; i < c->lootCount; ++i) skins += c->loot[i].count;
        j.lootAll(*c);
        check(j.countOf(7005) == 1, "the knife is kept");
        check(j.skill(kSkinning) >= v0, "the skill does not fall");
        r = j.cast(8613, c->guid);
        check(r == 116, "skinned once: a second Skinning is refused (cast " + num(r) + ")");
        (void)skins;
    }
    j.remove(c);
    // a failed attempt leaves it skinnable (fresh corpses until one fails)
    {
        j.setSkill(kSkinning, 100, 300);
        uint8_t got = 0;
        Entity* f = nullptr;
        for (int i = 0; i < 40 && got != 122; ++i) {
            if (f) j.remove(f);
            f = j.corpse(beast, 20);
            if (!f) break;
            j.clearBags(); w.addItemToPlayer(7005, 1, j.t);
            j.lootAll(*f);
            got = j.cast(8613, f->guid);
        }
        check(got == 122 && f && f->skinState == 1, "a failed attempt (\"Failed attempt\"): the corpse is still skinnable");
        if (f) j.remove(f);
    }
    if (notSkinnable) {
        Entity* h = j.corpse(notSkinnable, 10);
        if (h) { j.lootAll(*h); r = j.cast(8613, h->guid); check(r == 116, "a creature with no skin (" + num(notSkinnable) + "): \"Unskinnable\" (cast " + num(r) + ")"); j.remove(h); }
    }
    // the skill-up chance: yellow 75%, green 25%, grey 0, halved every 75 points; elites count twice
    auto rate = [&](uint16_t value, uint16_t req, uint32_t mult, int n) {
        int ups = 0;
        for (int i = 0; i < n; ++i) { j.setSkill(kSkinning, value, 300); j.gatherGain(kSkinning, req, mult); if (j.skill(kSkinning) > value) ++ups; }
        return ups;
    };
    {
        const int y = rate(30, 0, 1, 1000), g = rate(60, 0, 1, 1000), gr = rate(100, 0, 1, 300), st = rate(150, 125, 1, 2000);
        check(y > 700 && y < 800, "yellow (30 for a requirement of 0): 75% (" + num(y / 10) + "%)");
        check(g > 200 && g < 300, "green (60 for 0): 25% (" + num(g / 10) + "%)");
        check(gr == 0, "grey (100 for 0): never");
        check(st > 300 && st < 450, "150 for 125: 75% halved once: 18.75% (" + num(st / 20) + "%)");
        const int ey = rate(30, 0, 2, 300), est = rate(150, 125, 2, 2000), eg = rate(100, 0, 2, 300);
        check(ey == 300, "an elite, yellow: always (75% x2)");
        check(est > 650 && est < 850, "an elite, 150 for 125: 37.5% (" + num(est / 20) + "%)");
        check(eg == 0, "an elite, grey: still never");
        j.setSkill(kSkinning, 75, 75);
        j.gatherGain(kSkinning, 0, 2);
        check(j.skill(kSkinning) == 75, "the cap (75/75) holds");
    }
    // the real thing counts an elite twice: Skinning 150, level 25 (req 125) -> ~37.5% vs ~18.75%
    {
        int bad = 0;
        auto realUps = [&](uint32_t entry, uint8_t rank, int n) {
            int ups = 0;
            for (int i = 0; i < n; ++i) {
                Entity* k = j.corpse(entry, 25, rank);
                if (!k) break;
                j.clearBags();
                w.addItemToPlayer(7005, 1, j.t);
                j.lootAll(*k);
                j.setSkill(kSkinning, 150, 300);
                const uint8_t rr = k->skinState == 1 ? j.cast(8613, k->guid) : 254;
                if (rr) ++bad;
                if (rr == 0 && j.skill(kSkinning) > 150) ++ups;
                j.remove(k);
            }
            return ups;
        };
        const int nb = realUps(beast, 0, 200), ne = realUps(elite, 1, 200);
        check(!bad && ne > nb && ne >= 50 && nb <= 55, "skinning an elite counts twice (" + num(ne) + " vs " + num(nb) + " skill-ups in 200; " + num(bad) + " casts not done)");
    }
    j.release();
}

// Enchanting: the rod, enchanting a bracer (in the bags and worn), disenchanting (vMaNGOS EffectEnchantItemPerm,
// EffectDisEnchant: both UpdateCraftSkill with their own colours)
void enchantingSuite(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    if (!j.fresh(1, 1, 60, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    w.learnSpell(7418, false);
    w.learnSpell(13262, false);
    const uint32_t bracer = 2853, sword = 25;   // Copper Bracers (mail wrist), Worn Shortsword
    check(d.item(bracer) && d.item(sword), "the test items (Copper Bracers, Worn Shortsword) are in the pack");
    auto give = [&](std::initializer_list<uint32_t> items) { j.clearBags(); for (uint32_t e : items) w.addItemToPlayer(e, 1, j.t); };
    // Enchant Bracer - Minor Health (7418): Strange Dust, the Runed Copper Rod, a wrist item
    give({bracer, 10940});
    uint8_t r = j.castOnItem(7418, j.bagIndex(bracer));
    check(r == 120 && j.countOf(10940) == 1, "Enchant Bracer without a Runed Copper Rod: refused, the dust kept (cast " + num(r) + ")");
    give({sword, 10940, 6218});
    r = j.castOnItem(7418, j.bagIndex(sword));
    check(r == 25 && j.countOf(10940) == 1, "Enchant Bracer on a sword: \"must be a bracer\" (cast " + num(r) + ")");
    give({bracer, 6218});
    r = j.castOnItem(7418, j.bagIndex(bracer));
    check(r == 92, "Enchant Bracer without Strange Dust: refused (cast " + num(r) + ")");
    give({bracer, 10940, 6218});
    j.setSkill(333, 69, 300);
    r = j.castOnItem(7418, j.bagIndex(bracer));
    {
        const int bi = j.bagIndex(bracer);
        const uint32_t perm = bi >= 0 ? w.playerProfile().bag[bi].ench.perm : 0;
        check(r == 0 && perm == 41, "Enchant Bracer - Minor Health on a bracer in the bags: enchantment 41 (cast " + num(r) + ", enchantment " + num(perm) + ")");
        check(!j.countOf(10940) && j.countOf(6218) == 1, "the dust used, the rod kept");
        check(j.skill(333) == 70, "an orange enchant raises Enchanting (69 -> " + num(j.skill(333)) + ") (vMaNGOS EffectEnchantItemPerm)");
    }
    // worn: its health counts at once
    {
        give({10940, 6218});
        CharacterProfile& pr = w.playerProfileMutable();
        pr.equipment[9] = bracer;
        pr.equipEnch[9] = ItemEnchants();
        w.recalcStats(*j.me);
        const uint32_t hp0 = j.me->maxHp;
        r = j.castOnItem(7418, 109);
        check(r == 0 && pr.equipEnch[9].perm == 41, "on worn bracers: enchanted in place (cast " + num(r) + ")");
        if (d.enchant(41)) check(j.me->maxHp == hp0 + 5, "worn: +5 health at once (" + num(hp0) + " -> " + num(j.me->maxHp) + ")");
        else check(true, "worn: health not checked (no enchantment table in this data pack; the Vita's has one)");
        pr.equipment[9] = 0; pr.equipEnch[9] = ItemEnchants();
        w.recalcStats(*j.me);
    }
    // the enchanting colours: yellow 70, green 90, grey 110 for this recipe
    {
        auto rate = [&](uint32_t spell, uint16_t value, int n) { int ups = 0; for (int i = 0; i < n; ++i) { j.setSkill(333, value, 300); j.craftGain(spell); if (j.skill(333) > value) ++ups; } return ups; };
        const int y = rate(7418, 70, 1000), g = rate(7418, 90, 1000), gr = rate(7418, 110, 300);
        check(y > 700 && y < 800 && g > 200 && g < 300 && gr == 0, "Enchant Bracer: yellow 75% (" + num(y / 10) + "%), green 25% (" + num(g / 10) + "%), grey never");
        const int dy = rate(13262, 20, 1000), dg = rate(13262, 40, 1000), dgr = rate(13262, 60, 300);
        check(dy > 700 && dy < 800 && dg > 200 && dg < 300 && dgr == 0, "Disenchant: yellow at 20 75% (" + num(dy / 10) + "%), green at 40 25% (" + num(dg / 10) + "%), grey at 60 never");
    }
    // Disenchant: a low green item gives dust or essence and is gone; white items and Enchanting too low are refused
    uint32_t green = 0, greenHigh = 0;
    for (const ItemTemplate& it : d.items) {
        if (it.quality != 2 || (it.cls != 2 && it.cls != 4)) continue;
        const ItemExtra* x = d.itemExtraOf(it.entry);
        if (!x || !x->disenchant || !d.disenchantLoot.count(x->disenchant)) continue;
        if (!green && it.itemLevel <= 20) green = it.entry;
        if (!greenHigh && it.itemLevel >= 36 && it.itemLevel <= 40) greenHigh = it.entry;
    }
    check(green && greenHigh, "disenchantable green items in the pack (" + num(green) + ", " + num(greenHigh) + ")");
    if (green) {
        give({sword});
        j.setSkill(333, 19, 300);
        r = j.castOnItem(13262, j.bagIndex(sword));
        check(r == 14, "a white item cannot be disenchanted (cast " + num(r) + ")");
        if (greenHigh) {
            give({greenHigh});
            r = j.castOnItem(13262, j.bagIndex(greenHigh));
            check(r == 44 && j.countOf(greenHigh) == 1, "a level 36-40 green needs Enchanting 100 (refused at 19, cast " + num(r) + ")");
        }
        give({green});
        r = j.castOnItem(13262, j.bagIndex(green));
        Entity* h = w.itemLootHolder(0x40000000ull | (0x2000u + (uint32_t)std::max(0, j.bagIndex(green))));
        uint32_t got = 0;
        if (h) for (int i = 0; i < h->lootCount; ++i) got += h->loot[i].count;
        check(r == 0 && h && got > 0, "disenchanted: " + num(got) + " enchanting materials (cast " + num(r) + ")");
        check(j.skill(333) == 20, "an orange Disenchant raises Enchanting (19 -> " + num(j.skill(333)) + ")");
        if (h) {
            for (int i = 0; i < h->lootCount; ++i) w.takeLoot(*h, i, j.t);
            w.itemLootReleased();
        }
        check(!j.countOf(green), "the item is gone once the loot is taken");
    }
    j.release();
}

// Fishing: the pole, the bobber and the bite, the zone's skill (vMaNGOS GameObject::Use FISHINGNODE), UpdateFishingSkill,
// schools of fish (they do not save a failed catch; they run out after minSuccessOpens..maxSuccessOpens)
void fishingSuite(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    if (!j.fresh(1, 1, 60, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    CharacterProfile& pr = w.playerProfileMutable();
    j.clearBags();
    pr.equipment[15] = 0;
    w.recalcStats(*j.me);
    uint8_t r = j.fishOnce();
    check(r > 100, "Fishing not known: refused (cast " + num(r - 100) + ")");
    w.learnSpell(7620, true);
    r = j.fishOnce();
    check(r == 100 + 25, "Fishing without a pole in the hands: \"requires a fishing pole\" (cast " + num(r - 100) + ")");
    pr.equipment[15] = 6256;   // Fishing Pole
    w.recalcStats(*j.me);
    // the zone: a 205 zone of the pack's own table
    uint32_t area = 0; int32_t zoneSkill = 0;
    for (auto& [a, v] : d.fishingSkill) if (v >= 100 && v <= 250 && d.fishLoot.count(a)) { area = a; zoneSkill = v; break; }
    check(area != 0, "a fishing zone in the pack (" + num(area) + ", skill " + num(zoneSkill) + ")");
    if (!area) { j.release(); return; }
    j.setArea(area);
    // the bite: clicked before it, nothing ("Your fish got away" is for a fail); the channel ends with the bobber
    {
        j.setSkill(kFishing, 300, 300);
        w.spellState(*j.me).gcdEnd = 0;
        r = w.castSpell(*j.me, 7620, j.me->guid, nullptr, j.t, false, 0);
        j.step(100);
        Entity* b = j.bobber();
        check(r == 0 && b && w.spellState(*j.me).channelSpell == 7620, "the bobber is out, the channel runs");
        const uint32_t bite = j.biteAt();
        check(b && bite > j.t && b->despawnMs > bite && b->despawnMs - bite == 5000, "the fish bites before the end, 5 seconds to catch it");
        if (b) {
            const uint8_t early = w.useBobber(*b, j.t);
            j.step(100);
            check(early == 0 && !w.spellState(*j.me).channelSpell && !j.bobber(), "clicked before the bite: nothing hooked, the channel and bobber end");
        }
        w.spellState(*j.me).gcdEnd = 0;
        r = w.castSpell(*j.me, 7620, j.me->guid, nullptr, j.t, false, 0);
        j.step(100);
        b = j.bobber();
        if (b) {
            const uint32_t end = b->despawnMs;
            while (j.t < end + 200 && j.bobber()) j.step(100);
            check(!j.bobber() && !w.spellState(*j.me).channelSpell, "not clicked: the bobber goes and the channel ends");
        }
    }
    // the zone's skill: below it never, at it 5%, 95 above it always
    auto catches = [&](uint16_t skill, int n) {
        int c = 0;
        for (int i = 0; i < n; ++i) { j.clearBags(); j.setSkill(kFishing, skill, 300); if (j.fishOnce() == 2) ++c; }
        return c;
    };
    {
        const int below = catches((uint16_t)(zoneSkill - 1), 200), at = catches((uint16_t)zoneSkill, 400), well = catches((uint16_t)std::min(300, zoneSkill + 95), 200);
        check(below == 0, "Fishing " + num(zoneSkill - 1) + " in a " + num(zoneSkill) + " zone: never a catch");
        check(at >= 6 && at <= 40, "Fishing " + num(zoneSkill) + " there: 5% (" + num(at) + " in 400)");
        check(zoneSkill + 95 > 300 || well == 200, "Fishing " + num(zoneSkill + 95) + " there: every time");
    }
    // the catch is the zone's fish, and the skill rises only with a catch
    {
        j.clearBags();
        j.setSkill(kFishing, 300, 300);
        r = j.fishOnce();
        uint32_t got = 0;
        for (const LootItem& li : d.fishLoot.at(area)) got += j.countOf(li.item);
        check(r == 2 && got >= 1, "a catch from the zone's fishing loot (" + num(got) + ")");
        j.setArea(area);
        int ups = 0, tries = 0;
        for (int i = 0; i < 400; ++i) { j.clearBags(); j.setSkill(kFishing, (uint16_t)(zoneSkill - 1), 300); if (j.fishOnce() != 2) ++tries; if (j.skill(kFishing) >= zoneSkill) ++ups; }
        check(ups == 0, "no catch, no skill-up (" + num(tries) + " misses)");
    }
    // UpdateFishingSkill: below 75 every catch, then 2500 / (skill - 50) percent
    {
        uint32_t easy = 0; int32_t easySkill = 999;
        for (auto& [a, v] : d.fishingSkill) if (v < easySkill && d.fishLoot.count(a)) { easySkill = v; easy = a; }
        j.setArea(easy);
        auto rate = [&](uint16_t value, int n) {
            int ups = 0, caught = 0;
            for (int i = 0; i < n; ++i) { j.clearBags(); j.setSkill(kFishing, value, 300); if (j.fishOnce() == 2) { ++caught; if (j.skill(kFishing) > value) ++ups; } }
            return std::make_pair(ups, caught);
        };
        if (easySkill <= -25) {
            auto [u1, c1] = rate(70, 200);
            check(c1 > 150 && u1 == c1, "Fishing 70 (zone " + num(easySkill) + "): every catch teaches (" + num(u1) + "/" + num(c1) + ")");
        }
        j.setArea(area);
        const int c2 = rate(299, 400).second;
        // 150: 25% of catches (where 150 catches at all)
        if (zoneSkill + 95 <= 150 || easySkill <= 55) {
            j.setArea(easySkill <= 55 ? easy : area);
            auto [u4, c4] = rate(150, 600);
            check(c4 > 400 && u4 * 100 > c4 * 18 && u4 * 100 < c4 * 32, "Fishing 150: a quarter of the catches teach (" + num(u4) + "/" + num(c4) + ")");
        }
        check(c2 > 0, "and it still catches at 299 (" + num(c2) + ")");
    }
    // schools of fish
    const GoTemplate* school = nullptr;
    for (const GoTemplate& g : d.goTemplates) if (g.type == 25 && d.goLoot.count(g.data[1])) { school = &g; break; }
    if (!school) check(true, "schools of fish: none in this data pack (the rules are checked where the pack has them)");
    else {
        j.setArea(area);
        // a school does not save a failed catch
        int saved = 0;
        for (int i = 0; i < 100; ++i) {
            Entity* sc = j.object(school->entry, 15.0f);
            j.setSkill(kFishing, (uint16_t)(zoneSkill - 1), 300);
            j.me->o = 0.0f;
            if (j.fishOnce() == 2) ++saved;
            if (sc && sc->used) j.remove(sc);
        }
        check(saved == 0, std::string("a school (") + school->name + ") does not save a failed catch (SkillFail.Possible.FishingPool)");
        // it runs out
        Entity* sc = j.object(school->entry, 15.0f);
        const uint32_t hi = std::max<uint32_t>(1, std::max(school->data[2], school->data[3]));
        int caught = 0;
        bool gone = false;
        for (uint32_t i = 0; i < hi + 2 && sc && !gone; ++i) {
            j.clearBags();
            j.setSkill(kFishing, 300, 300);
            j.me->o = 0.0f;
            if (j.fishOnce() == 2) ++caught;
            gone = !sc->used || sc->entry != school->entry;
        }
        check(gone && caught >= (int)std::max<uint32_t>(1, school->data[2]), "the school runs out after " + num(caught) + " catches (" + num(school->data[2]) + "-" + num(school->data[3]) + ")");
    }
    j.release();
}

// Lockpicking (a rogue's): Thieves' Tools, the lock's skill + Pick Lock's 5, failed attempts on lockboxes too, the
// skill-up, a lockbox opened once; the skill's maximum follows the level (vMaNGOS CanOpenLock, CheckCast, EffectOpenLock)
void lockpickingSuite(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    if (!j.fresh(1, 4, 20, "Jobtest")) { check(false, "a test rogue"); return; }
    World& w = j.w();
    w.learnSpell(1804, true);
    check(j.skill(kLockpicking) >= 1 && j.skillMax(kLockpicking) == 100, "Pick Lock brings Lockpicking, its maximum the level x 5 (" + num(j.skill(kLockpicking)) + "/" + num(j.skillMax(kLockpicking)) + " at 20)");
    j.levelTo(30);
    check(j.skillMax(kLockpicking) == 150, "level 30: Lockpicking maximum 150 (" + num(j.skillMax(kLockpicking)) + ")");
    auto tt = d.spellTotems.find(1804);
    check(tt != d.spellTotems.end() && tt->second.first == 5060, "Pick Lock needs Thieves' Tools (5060)");
    // the lockboxes: Lock.dbc where the pack has it, else the 1.12 table
    struct Box { uint32_t item; int32_t req; };
    const Box boxes[] = {{4632, 1}, {4633, 25}, {4634, 70}, {4636, 125}, {4637, 175}, {4638, 225}, {5758, 225}, {5759, 225}, {5760, 225},
                         {16882, 1}, {16883, 70}, {16884, 175}, {16885, 250}};
    int known = 0, agree = 0;
    for (const Box& b : boxes) {
        const int32_t r = j.lockReq(b.item);
        if (r >= 0) ++known;
        if (r == b.req) ++agree;
    }
    check(known == 13 && agree == 13, "lockbox requirements: " + num(agree) + "/13 as 1.12 (" + std::string(!d.locks.loaded() ? "1.12 table" : "the pack's Lock.dbc") + ")");
    const uint32_t box = 4633;   // Heavy Bronze Lockbox: 25
    j.clearBags();
    w.addItemToPlayer(box, 1, j.t);
    j.setSkill(kLockpicking, 100, 150);
    uint8_t r = j.castOnItem(1804, j.bagIndex(box));
    check(r == 120, "without Thieves' Tools: refused (cast " + num(r) + ")");
    w.addItemToPlayer(5060, 1, j.t);
    j.setSkill(kLockpicking, 19, 150);
    r = j.castOnItem(1804, j.bagIndex(box));
    check(r == 44, "a 25 lock at Lockpicking 19 (24 with Pick Lock's 5): \"Requires Lockpicking 25\" (cast " + num(r) + ")");
    j.setSkill(kLockpicking, 20, 150);
    {
        int fails = 0;
        for (int i = 0; i < 1000; ++i) if (j.finalCheckOnItem(1804, j.bagIndex(box)) == 122) ++fails;
        check(fails > 340 && fails < 450, "at 20 (+5 = the lock's 25) a lockbox fails 40% of the time (" + num(fails / 10) + "%)");
        j.setSkill(kLockpicking, 45, 150);
        fails = 0;
        for (int i = 0; i < 300; ++i) if (j.finalCheckOnItem(1804, j.bagIndex(box)) == 122) ++fails;
        check(fails == 0, "at 45 (+5 = 25 above the lock): never");
    }
    // picked: unlocked once, the skill up (orange: 20 for a 25 lock)
    {
        uint8_t got = 122;
        uint16_t v0 = 0;
        for (int i = 0; i < 30 && got == 122; ++i) { j.setSkill(kLockpicking, 20, 150); v0 = 20; got = j.castOnItem(1804, j.bagIndex(box)); }
        const int bi = j.bagIndex(box);
        check(got == 0 && bi >= 0 && (w.playerProfile().bag[bi].flags & kBagUnlocked), "picked: the lockbox is unlocked (cast " + num(got) + ")");
        check(j.skill(kLockpicking) == v0 + 1, "an orange lock raises Lockpicking (20 -> " + num(j.skill(kLockpicking)) + ")");
        check(j.countOf(5060) == 1, "Thieves' Tools are kept");
        r = j.castOnItem(1804, j.bagIndex(box));
        check(r == 10, "an unlocked box cannot be picked again (cast " + num(r) + ")");
    }
    // the gathering colours apply: 50 for a 25 lock is green (25%), 125 grey
    {
        auto rate = [&](uint16_t value, int n) { int ups = 0; for (int i = 0; i < n; ++i) { j.setSkill(kLockpicking, value, 300); j.gatherGain(kLockpicking, 25); if (j.skill(kLockpicking) > value) ++ups; } return ups; };
        const int y = rate(50, 1000), g = rate(75, 1000), gr = rate(125, 300);
        check(y > 700 && y < 800 && g > 200 && g < 300 && gr == 0, "a 25 lock: yellow at 50 (" + num(y / 10) + "%), green at 75 (" + num(g / 10) + "%), grey at 125");
    }
    j.release();
}

// weapon and defense skills: vMaNGOS Player::UpdateCombatSkills and ProcSkillsAndReactives
void weaponSkillsSuite(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 10, "Jobtest")) { check(false, "a test warrior"); return; }
    World& w = j.w();
    CharacterProfile& pr = w.playerProfileMutable();
    w.learnSpell(201, true);   // One-Handed Swords (a warrior's from the start)
    pr.equipment[15] = 25;   // Worn Shortsword: Swords (43)
    w.recalcStats(*j.me);
    check(j.skill(43) >= 1 && j.skillMax(43) == 50, "a level 10 warrior: Swords " + num(j.skill(43)) + "/" + num(j.skillMax(43)) + " (the maximum 5 x level)");
    Entity* mob = j.creature(299, 3.0f);
    check(mob != nullptr, "a beast to hit");
    if (!mob) { j.release(); return; }
    mob->level = 10;
    auto rate = [&](uint16_t skill, uint16_t value, bool defence, int n, Entity* foe) {
        int ups = 0;
        for (int i = 0; i < n; ++i) { j.setSkill(skill, value, 50); j.combatGain(*foe, defence); if (j.skill(skill) > value) ++ups; }
        return ups;
    };
    check(rate(43, 5, false, 200, mob) == 200, "Swords 5/50: every swing teaches (90% of the maximum: 100% chance)");
    const int high = rate(43, 49, false, 1000, mob);
    check(high > 0 && high < 300, "Swords 49/50: rarely (" + num(high / 10) + "%)");
    check(rate(43, 50, false, 200, mob) == 0, "Swords 50/50: never past the level's maximum");
    // defense: 3 x (mob level - grey level) x (max - value) / level
    {
        const int d = rate(95, 5, true, 1000, mob);   // grey for 10 is 4: 3 x 6 x 45 / 10 = 81%
        check(d > 760 && d < 860, "Defense 5/50 against a level 10 beast: 81% (" + num(d / 10) + "%)");
    }
    // not from players, their pets or companions
    {
        Entity* pet = j.creature(299, 4.0f);
        if (pet) { pet->petOwner = j.me->guid; check(rate(43, 5, false, 100, pet) == 0, "no weapon skill from a player's pet"); pet->petOwner = 0; j.remove(pet); }
    }
    // unarmed, a fishing pole, a form
    pr.equipment[15] = 0;
    w.recalcStats(*j.me);
    if (!w.skills().count(162)) j.setSkill(162, 5, 50);
    check(rate(162, 5, false, 50, mob) == 50, "no weapon: Unarmed rises");
    pr.equipment[15] = 6256;
    w.recalcStats(*j.me);
    {
        j.setSkill(43, 5, 50); j.setSkill(162, 5, 50);
        for (int i = 0; i < 50; ++i) j.combatGain(*mob, false);
        check(j.skill(43) == 5 && j.skill(162) == 5, "a fishing pole teaches no weapon skill");
    }
    pr.equipment[15] = 25;
    w.recalcStats(*j.me);
    j.setForm(1);
    check(rate(43, 5, false, 50, mob) == 0, "in cat form: no weapon skill");
    j.setForm(0);
    // a melee spell that needs no weapon (Bloodthirst 23881: EquippedItemClass -1) teaches nothing; Heroic Strike (78) does
    {
        const SpellInfo* bt = j.data_->spellInfo(23881);
        const SpellInfo* hs = j.data_->spellInfo(78);
        if (bt && hs) {
            int btUps = 0, hsUps = 0;
            for (int i = 0; i < 50; ++i) { j.setSkill(43, 5, 50); mob->hp = (int32_t)mob->maxHp; j.melee(*mob, 23881); if (j.skill(43) > 5) ++btUps; }
            for (int i = 0; i < 50; ++i) { j.setSkill(43, 5, 50); mob->hp = (int32_t)mob->maxHp; j.melee(*mob, 78); if (j.skill(43) > 5) ++hsUps; }
            check(btUps == 0 && hsUps > 0, "Bloodthirst teaches no weapon skill (" + num(btUps) + "), Heroic Strike does (" + num(hsUps) + "/50) (item class " + num(bt->equippedItemClass) + " / " + num(hs->equippedItemClass) + ")");
        }
    }
    j.remove(mob);
    // ranged weapons teach their own skill (Guns 46, Bows 45, Crossbows 226, Thrown 176, Wands 228), not the main
    // hand's: a dwarf hunter with a sword in hand shooting a beast, skill 5/50 so every shot teaches
    if (!j.fresh(3, 3, 10, "Jobtest")) { check(false, "a test hunter"); return; }
    World& hw = j.w();
    CharacterProfile& hpr = hw.playerProfileMutable();
    hpr.equipment[15] = 25;   // Worn Shortsword in the main hand throughout
    Entity* beast = j.creature(299, 20.0f);
    check(beast != nullptr, "a beast to shoot");
    if (!beast) { j.release(); return; }
    beast->level = 10;
    struct RangedCase { uint32_t weapon, ammo, spell; uint16_t skill; const char* name; };
    for (const RangedCase& c : {RangedCase{2508, 2516, 75, 46, "Guns"},       // Old Blunderbuss, Light Shot, Auto Shot
                                RangedCase{2504, 2512, 75, 45, "Bows"},       // Worn Shortbow, Rough Arrow
                                RangedCase{15807, 2512, 75, 226, "Crossbows"},// Light Crossbow, Rough Arrow
                                RangedCase{2947, 0, 2764, 176, "Thrown"},     // Small Throwing Knife, Throw
                                RangedCase{11287, 0, 5019, 228, "Wands"}}) {  // Lesser Magic Wand, Shoot
        j.setSkill(c.skill, 5, 50);
        j.setSkill(43, 5, 50);
        hpr.equipment[17] = c.weapon;
        hpr.equipCount[17] = c.ammo ? 1 : 200;
        if (c.ammo) { hw.addItemToPlayer(c.ammo, 200, j.t); hw.selectAmmo(c.ammo); }
        hw.recalcStats(*j.me);
        int ups = 0;
        for (int i = 0; i < 50; ++i) {
            j.setSkill(c.skill, 5, 50);
            beast->hp = (int32_t)beast->maxHp;
            j.shoot(*beast, c.spell);
            if (j.skill(c.skill) > 5) ++ups;
        }
        check(ups == 50 && j.skill(43) == 5,
              std::string(c.name) + " rises from shooting (" + num(ups) + "/50), Swords untouched (" + num(j.skill(43)) + ")");
    }
    // a ranged ability whose damage is school damage (Arcane Shot 14282) teaches Guns too, not Swords
    {
        j.setSkill(46, 5, 50);
        j.setSkill(43, 5, 50);
        hpr.equipment[17] = 2508;
        hpr.equipCount[17] = 1;
        hw.addItemToPlayer(2516, 200, j.t);
        hw.selectAmmo(2516);
        hw.learnSpell(14282, true);
        hw.recalcStats(*j.me);
        int ups = 0;
        uint8_t lastCast = 0;
        for (int i = 0; i < 50; ++i) {
            j.setSkill(46, 5, 50);
            beast->hp = (int32_t)beast->maxHp;
            hw.setPosition(*beast, j.me->x + 20.0f, j.me->y, j.me->z, 0);   // back in Arcane Shot's range
            j.me->power = (int32_t)j.me->maxPower;
            lastCast = j.cast(14282, beast->guid);
            if (j.skill(46) > 5) ++ups;
        }
        check(ups == 50 && j.skill(43) == 5,
              "Arcane Shot raises Guns (" + num(ups) + "/50, cast " + num(lastCast) + "), Swords untouched (" + num(j.skill(43)) + ")");
    }
    j.remove(beast);
    j.release();
}

// Poisons (a rogue's): the skill follows the level, poisons are made like recipes, and go on weapons for 30 minutes
void poisonsSuite(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 4, 30, "Jobtest")) { check(false, "a test rogue"); return; }
    World& w = j.w();
    w.learnSpell(2842, true);
    check(j.skill(40) >= 1 && j.skillMax(40) == 150, "Poisons: the skill, its maximum the level x 5 (" + num(j.skill(40)) + "/" + num(j.skillMax(40)) + " at 30)");
    recipeSuite(j, 40, {8681, "Instant Poison"}, check);
    CharacterProfile& pr = w.playerProfileMutable();
    j.clearBags();
    w.addItemToPlayer(6947, 2, j.t);
    pr.equipment[15] = 2092; pr.equipEnch[15] = ItemEnchants();   // Worn Dagger
    w.recalcStats(*j.me);
    uint8_t r = j.use(6947, 115);
    check(r == 0 && pr.equipEnch[15].temp == 323 && pr.equipEnch[15].tempMs == 1800u * 1000u && j.countOf(6947) == 1,
          "Instant Poison on a dagger: enchantment 323 for 30 minutes, one vial used (cast " + num(r) + ", " + num(pr.equipEnch[15].tempMs / 1000) + " s)");
    auto ch = j.data_->enchantCharges.find(8679);
    if (ch != j.data_->enchantCharges.end()) check(pr.equipEnch[15].charges == ch->second, "and its charges (" + num(pr.equipEnch[15].charges) + ")");
    pr.equipment[17] = 2504; pr.equipEnch[17] = ItemEnchants();   // Worn Shortbow
    r = j.use(6947, 117);
    check(r == 25 && j.countOf(6947) == 1, "not on a bow (cast " + num(r) + ")");
    j.release();
}

// Smelting (Mining's recipes): a forge, the Black Forge for Dark Iron
void smeltingSuite(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 60, "Jobtest")) { check(false, "a test character"); return; }
    recipeSuite(j, 186, {2657, "Smelt Copper"}, check);
    recipeSuite(j, 186, {3304, "Smelt Tin"}, check);
    recipeSuite(j, 186, {14891, "Smelt Dark Iron"}, check);
    j.release();
}

// ---------------------------------------------------------------- what the professions make, in use
void firstAidUse(JobTestWorld& j, const Check& check) {
    const WorldData& d = *j.data_;
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    const SpellInfo* fa = d.spellInfo(746);
    const SpellInfo* rb = d.spellInfo(11196);
    check(fa && fa->mechanic == 16 && rb, "First Aid (746) is a bandage (mechanic 16); Recently Bandaged (11196) is in the pack");
    if (!fa || !rb) { j.release(); return; }
    const uint32_t channelMs = (uint32_t)std::max(1000, d.durationMs(*fa, 30)), rbMs = (uint32_t)std::max(1000, d.durationMs(*rb, 30));
    auto waitMs = [&](uint32_t ms) { for (uint32_t m = 0; m < ms; m += 100) j.step(100); };
    j.clearBags();
    w.addItemToPlayer(1251, 3, j.t);
    j.me->hp = 100;
    uint8_t r = j.use(1251);
    check(r == 44 && j.countOf(1251) == 3, "a Linen Bandage needs First Aid (refused without it, cast " + num(r) + ")");
    w.learnSpell(3273, true);
    w.spellState(*j.me).gcdEnd = 0;
    r = w.useItem(j.bagIndex(1251), j.me->guid, j.t);
    j.step(100);
    check(r == 0 && w.spellState(*j.me).channelSpell == 746 && j.countOf(1251) == 2, "with First Aid: the bandage channels, one bandage used");
    check(j.aura(*j.me, 11196), "Recently Bandaged follows (vMaNGOS FirstAidScript)");
    w.playerMoved(*j.me, j.t);   // (moving stops it)
    j.step(100);
    check(!w.spellState(*j.me).channelSpell, "moving stops the bandage");
    // a second bandage while Recently Bandaged: it lands on an immune target, heals nothing, and the channel ends at once
    w.spellState(*j.me).gcdEnd = 0;
    r = w.useItem(j.bagIndex(1251), j.me->guid, j.t);
    j.step(200);
    check(r == 0 && !j.aura(*j.me, 746) && !w.spellState(*j.me).channelSpell, "Recently Bandaged: the next bandage does not take, its channel ends (vMaNGOS IsImmuneToSpell: mechanic) (cast " + num(r) + ")");
    waitMs(rbMs + 500);
    check(!j.aura(*j.me, 11196), "Recently Bandaged ends after its time (" + num(rbMs / 1000) + " s)");
    j.clearBags(); w.addItemToPlayer(1251, 2, j.t);
    j.me->hp = 100;
    w.spellState(*j.me).gcdEnd = 0;
    r = w.useItem(j.bagIndex(1251), j.me->guid, j.t);
    waitMs(channelMs + 500);
    check(r == 0 && j.me->hp >= 100 + 66, "then a Linen Bandage heals its 66 (100 -> " + num(j.me->hp) + ")");
    waitMs(rbMs + 500);
    // damage breaks the bandage (AURA_INTERRUPT_FLAG_DAMAGE) and its channel
    if (Entity* mob = j.creature(299)) {
        j.me->hp = 100;
        w.spellState(*j.me).gcdEnd = 0;
        r = w.useItem(j.bagIndex(1251), j.me->guid, j.t);
        j.step(1500);
        w.engineDamageForTest(*mob, *j.me, 5, 0, 0, j.t, 0, false);
        j.step(200);
        check(r == 0 && !j.aura(*j.me, 746) && !w.spellState(*j.me).channelSpell, "damage breaks the bandage and its channel");
        j.remove(mob);
    }
    j.release();
}

void alchemyUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    j.clearBags();
    w.addItemToPlayer(118, 2, j.t);
    j.me->hp = 50;
    uint8_t r = j.use(118);
    const int32_t healed = j.healedBy(439);
    // potions crit at a flat 10 % for +50 % (GetSpellCritChance, SPELLFAMILY_POTION), so the
    // same drink legitimately lands 105-135 on a crit roll - both exact ranges pass, nothing between
    check(r == 0 && ((healed >= 70 && healed <= 90) || (healed >= 105 && healed <= 135)) && j.countOf(118) == 1,
          "a Minor Healing Potion heals 70-90, or 105-135 on a potion crit (" + num(healed) + ")");
    w.spellState(*j.me).gcdEnd = 0;
    r = w.useItem(j.bagIndex(118), j.me->guid, j.t);
    check(r == 40 && j.countOf(118) == 1, "a second potion within two minutes: \"Item is not ready yet\" (cast " + num(r) + ")");
    // Transmute: Arcanite: 48 hours, and they last through a save
    w.learnSpell(17187, false);
    j.setSkill(171, 275, 300);
    w.addItemToPlayer(9149, 1, j.t);
    w.addItemToPlayer(12359, 2, j.t);
    w.addItemToPlayer(12363, 2, j.t);
    w.spellState(*j.me).gcdEnd = 0;
    r = w.castSpell(*j.me, 17187, j.me->guid, nullptr, j.t, false, 0);
    j.settle();
    check(r == 0 && j.countOf(12360) == 1, "Transmute: Arcanite made an Arcanite Bar (cast " + num(r) + ")");
    w.spellState(*j.me).gcdEnd = 0;
    r = w.castSpell(*j.me, 17187, j.me->guid, nullptr, j.t, false, 0);
    j.settle();
    check(r != 0 && j.countOf(12360) == 1 && j.countOf(12359) == 1, "a second transmute is refused while the cooldown runs (cast " + num(r) + ")");
    const int64_t now = 1700000000;
    uint32_t left = 0;
    for (const SavedCooldown& c : w.savedCooldowns(*j.me, now)) if (c.id == 17187 || (c.category && c.id == 310)) left = std::max<uint32_t>(left, (uint32_t)(c.endUnix - now));
    check(left > 47 * 3600 && left <= 48 * 3600, "the transmute cooldown is saved: " + num(left / 3600) + " hours left (48)");
    j.release();
}

void engineeringUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    j.clearBags();
    w.addItemToPlayer(4360, 2, j.t);
    w.learnSpell(4036, true);
    j.setSkill(202, 29, 75);
    uint8_t r = j.use(4360);
    check(r == 44 && j.countOf(4360) == 2, "a Rough Copper Bomb needs Engineering 30 (refused at 29, cast " + num(r) + ")");
    j.setSkill(202, 30, 75);
    check(w.itemUseRequirement(4360).empty(), "and usable at 30");
    j.release();
}

void blacksmithingUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    CharacterProfile& pr = w.playerProfileMutable();
    j.clearBags();
    w.addItemToPlayer(2862, 2, j.t);
    const ItemTemplate* mace = nullptr;
    for (const ItemTemplate& it : j.data_->items) if (it.cls == 2 && it.subclass == 4 && it.inventoryType == 13 && it.requiredLevel <= 5) { mace = &it; break; }
    if (mace) {
        pr.equipment[15] = mace->entry; pr.equipEnch[15] = ItemEnchants();
        const uint8_t r = j.use(2862, 115);
        check(r == 25 && j.countOf(2862) == 2, "a Rough Sharpening Stone does not go on a mace (cast " + num(r) + ")");
    }
    pr.equipment[15] = 25; pr.equipEnch[15] = ItemEnchants();   // Worn Shortsword
    w.recalcStats(*j.me);
    const uint8_t r = j.use(2862, 115);
    check(r == 0 && pr.equipEnch[15].temp == 40 && pr.equipEnch[15].tempMs >= 1795 * 1000 && j.countOf(2862) == 1,
          "a Rough Sharpening Stone on a sword: enchantment 40 for 30 minutes, the stone used (cast " + num(r) + ", " + num(pr.equipEnch[15].tempMs / 1000) + " s)");
    j.release();
}

void leatherworkingUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    CharacterProfile& pr = w.playerProfileMutable();
    j.clearBags();
    w.addItemToPlayer(2304, 1, j.t);
    const ItemTemplate* chest = nullptr;
    for (const ItemTemplate& it : j.data_->items) if (it.cls == 4 && it.subclass == 2 && it.inventoryType == 5 && it.requiredLevel <= 5) { chest = &it; break; }
    check(chest != nullptr, "a leather chest for the kit");
    if (chest) {
        pr.equipment[4] = chest->entry; pr.equipEnch[4] = ItemEnchants();
        const uint8_t r = j.use(2304, 104);
        check(r == 0 && pr.equipEnch[4].perm == 15 && !j.countOf(2304), "a Light Armor Kit on the chest: enchantment 15 (+8 armor), the kit used (cast " + num(r) + ")");
    }
    j.release();
}

void tailoringUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    CharacterProfile& pr = w.playerProfileMutable();
    const int cap0 = w.bagCapacity();
    int free = -1;
    for (int b = 0; b < 4; ++b) if (!pr.wornBag[b]) { free = b; break; }
    check(free >= 0, "a free bag slot");
    if (free >= 0) {
        pr.wornBag[free] = 4238;
        check(w.bagSlotsOf(free) == 6 && w.bagCapacity() == cap0 + 6, "a Linen Bag holds 6 (" + num(cap0) + " -> " + num(w.bagCapacity()) + " slots)");
        pr.wornBag[free] = 0;
    }
    j.release();
}

void cookingUse(JobTestWorld& j, const Check& check) {
    if (!j.fresh(1, 1, 30, "Jobtest")) { check(false, "a test character"); return; }
    World& w = j.w();
    w.learnSpell(2550, true);
    w.learnSpell(818, false);
    w.learnSpell(2539, false);
    j.setSkill(185, 90, 150);   // (grey for both: no skill-up to blur the checks)
    j.clearBags();
    w.addItemToPlayer(4470, 1, j.t);
    uint8_t r = j.cast(818);
    check(r == 120 && j.countOf(4470) == 1, "Basic Campfire needs Flint and Tinder (cast " + num(r) + ")");
    w.addItemToPlayer(4471, 1, j.t);
    w.addItemToPlayer(2672, 1, j.t);
    w.addItemToPlayer(2678, 1, j.t);
    r = j.cast(2539);
    check(r == 94, "Spiced Wolf Meat away from a fire: \"Requires a cooking fire\" (cast " + num(r) + ")");
    r = j.cast(818);
    check(r == 0 && !j.countOf(4470) && j.countOf(4471) == 1, "Basic Campfire lit: the wood burned, Flint and Tinder kept (cast " + num(r) + ")");
    const uint16_t v0 = j.skill(185);
    r = j.cast(2539);
    check(r == 0 && j.countOf(2680) == 1, "and Spiced Wolf Meat cooks by it (cast " + num(r) + ")");
    check(j.skill(185) == v0, "grey at 90: no skill-up from the fire or the meat");
    // eating: sitting, Food, then Well Fed
    j.me->hp = 50;
    r = j.use(2680);
    for (int i = 0; i < 160; ++i) j.step(100);
    check(r == 0 && !j.countOf(2680) && j.me->hp > 50, "Spiced Wolf Meat eaten (50 -> " + num(j.me->hp) + ")");
    check(j.aura(*j.me, 19705), "Well Fed after eating it (19705)");
    j.release();
}

// the crafting professions: each recipe through recipeSuite (a fresh character for the lot)
void craftSuite(JobTestWorld& j, uint16_t skill, std::initializer_list<Recipe> recipes, const Check& check) {
    if (!j.fresh(1, 1, 60, "Jobtest")) { check(false, "a test character"); return; }
    for (const Recipe& r : recipes) recipeSuite(j, skill, r, check);
}

}  // namespace

// `.dbg jobtest <job>` for the suites of this file; false: not one of them
namespace {
// the additional skills (not professions: no ranks to train)
struct Extra { const char* key; const char* name; void (*run)(JobTestWorld&, const Check&); };
const Extra kExtras[] = {
    {"lockpicking", "Lockpicking", lockpickingSuite},
    {"weaponskills", "Weapon and defense skills", weaponSkillsSuite},
    {"poisons", "Poisons", poisonsSuite},
    {"smelting", "Smelting", smeltingSuite},
};
const Extra* extraOf(const std::string& key) {
    for (const Extra& e : kExtras) if (key == e.key) return &e;
    return nullptr;
}
}  // namespace

bool OfflineSession::runJobSuite(const std::string& job, uint32_t nowMs, const std::function<void(bool, const std::string&)>& check) {
    if (!data_) return false;
    if (const Extra* x = extraOf(job)) {
        JobTestWorld j(data_, nowMs);
        x->run(j, check);
        j.release();
        return true;
    }
    const Spec* sp = specOf(job);
    if (!sp) return false;
    JobTestWorld j(data_, nowMs);
    rankSuite(j, *sp, check, savePath_);
    if (job == "herbalism") herbalismSuite(j, check);
    if (job == "skinning") skinningSuite(j, check);
    if (job == "fishing") fishingSuite(j, check);
    if (job == "blacksmithing") { craftSuite(j, 164, {{2660, "Rough Sharpening Stone"}, {2663, "Copper Bracers", 5956}}, check); blacksmithingUse(j, check); }
    if (job == "engineering") { craftSuite(j, 202, {{3918, "Rough Blasting Powder"}, {3922, "Handful of Copper Bolts", 5956}, {3923, "Rough Copper Bomb"}}, check); engineeringUse(j, check); }
    if (job == "alchemy") { craftSuite(j, 171, {{2330, "Minor Healing Potion"}, {17187, "Transmute: Arcanite"}}, check); alchemyUse(j, check); }
    if (job == "leatherworking") { craftSuite(j, 165, {{2152, "Light Armor Kit"}, {2149, "Handstitched Leather Boots"}}, check); leatherworkingUse(j, check); }
    if (job == "tailoring") { craftSuite(j, 197, {{2963, "Bolt of Linen Cloth"}, {3755, "Linen Bag"}}, check); tailoringUse(j, check); }
    if (job == "enchanting") { craftSuite(j, 333, {{7421, "Runed Copper Rod"}}, check); enchantingSuite(j, check); }
    if (job == "cooking") { craftSuite(j, 185, {{2538, "Charred Wolf Meat"}}, check); cookingUse(j, check); }
    if (job == "firstaid") { craftSuite(j, 129, {{3275, "Linen Bandage"}, {7934, "Anti-Venom"}}, check); firstAidUse(j, check); }
    j.release();
    return true;
}

std::vector<std::string> OfflineSession::jobSuiteNames() {
    std::vector<std::string> v{"mining", "riding"};
    for (const Spec& s : kSpecs) v.push_back(s.key);
    for (const Extra& e : kExtras) v.push_back(e.key);
    return v;
}

std::string OfflineSession::jobSuiteTitle(const std::string& job) {
    if (const Spec* s = specOf(job)) return s->name;
    if (const Extra* e = extraOf(job)) return e->name;
    return job;
}

}  // namespace offline
}  // namespace w3n
