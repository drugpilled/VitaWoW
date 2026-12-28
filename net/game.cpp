#include "game.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace w3n {

namespace {
enum : uint16_t {
    SMSG_NEW_WORLD = 0x03E, SMSG_TRANSFER_PENDING = 0x03F,
    SMSG_WEATHER = 0x2F4, SMSG_PLAY_SOUND = 722, SMSG_PLAY_OBJECT_SOUND = 632, SMSG_LOGIN_SETTIMESPEED = 0x042, SMSG_GAMETIME_UPDATE = 0x043, SMSG_GAMETIME_SET = 0x045, SMSG_GAMESPEED_SET = 0x047,
    SMSG_FORCE_RUN_SPEED_CHANGE = 0x0E2, CMSG_FORCE_RUN_SPEED_CHANGE_ACK = 0x0E3,
    SMSG_FORCE_RUN_BACK_SPEED_CHANGE = 0x0E4, CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK = 0x0E5,
    SMSG_FORCE_SWIM_SPEED_CHANGE = 0x0E6, CMSG_FORCE_SWIM_SPEED_CHANGE_ACK = 0x0E7,
    SMSG_FORCE_MOVE_ROOT = 0x0E8, CMSG_FORCE_MOVE_ROOT_ACK = 0x0E9,
    SMSG_FORCE_MOVE_UNROOT = 0x0EA, CMSG_FORCE_MOVE_UNROOT_ACK = 0x0EB,
    SMSG_FORCE_WALK_SPEED_CHANGE = 0x2DA, CMSG_FORCE_WALK_SPEED_CHANGE_ACK = 0x2DB,
    SMSG_FORCE_SWIM_BACK_SPEED_CHANGE = 0x2DC, CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK = 0x2DD,
    // The client names the unit it moves. vMaNGOS-family cores ignore every movement packet until it
    // arrives (Player::GetConfirmedMover: "no mover client side, is this a fake client?"); the real
    // client sends it on entering the world and after every map change (WoWee does the same).
    CMSG_SET_ACTIVE_MOVER = 0x26A,
    // 7.20: the ack the 1.12 server waits for after a spline it started on us (Charge, knockback). Until it arrives
    // vMaNGOS ignores every movement packet (Unit::HasPendingSplineDone), so the player stays where the spline began
    // server-side: no attack lands (out of range), no new objects come in, and a relog puts us back at that spot.
    CMSG_MOVE_SPLINE_DONE = 0x2C9,
};

// Forced-movement packets start with the player's GUID, packed on vMaNGOS/CMaNGOS
// and a full u64 in some cores; the packet size tells which (rest = 'tail' bytes).
uint64_t readGuidBySize(Reader& r, size_t tail) {
    if (r.left() == 8 + tail) return r.u64();
    return r.packedGuid();
}
}  // namespace

void GameSession::attach(WorldClient& wc, uint32_t nowMs) {
    wc_ = &wc;
    self_ = wc.playerGuid();
    selfName.clear();
    selfRace_ = 0;
    selfCls_ = 0;
    for (const auto& c : wc.characters())
        if (c.guid == self_) { selfName = c.name; selfRace_ = c.race; selfCls_ = c.cls; }
    // S4-B05: per-character export state never carries into the next character
    // of the same session (a same-name character on another realm included).
    for (uint32_t& m : knownTaxi) m = 0;
    knownTaxiSet = false;
    bindInfo = BindInfo();
    rewardedCache_.clear();
    rewardedLoaded_ = false;
    rewardedStem_.clear();
    map_ = wc.mapId();
    teleported_ = false;
    transferPending_ = false;
    transferMap_ = 0;
    transferTransportEntry_ = 0;   // 7.24
    transportSpawnPending_ = false;
    now_ = nowMs;
    objects.clear();
    objects.clearCreatureMetadata();
    objects.setSelf(self_);
    objects.turtle = wc.version().minor >= 13;   // 6.58: a Turtle WoW clone's server (1.18.1 login): its movement layouts
    askedNames_.clear();
    askedCreatures_.clear();
    askedGos_.clear();
    nameWanted_.clear();
    createdWanted_.clear();
    petNameWanted_.clear();
    // Server-fed template caches are realm-specific: another realm's first
    // answers must not stand here (and answers are first-wins within a session).
    items_.clear();
    quests_.clear();
    questTitles_.clear();
    pages_.clear();
    pagesAsked_.clear();
    mailTexts_.clear();
    guildNames_.clear();
    guildAskMs_.clear();
    guildScanMs_ = 0;
    spellCategory_.clear();
    cooldownLen_.clear();
    categoryEnd_.clear();
    categoryLen_.clear();
    tempEnchantEnd_.clear();
    chat.clear();
    hits.clear();
    target_ = 0;
    attackWanted_ = attackOn_ = faceRequest_ = false;
    attackError_ = 0;
    lootGuid_ = 0;
    lootWindow = LootWindow();
    lastLoot.clear();
    pet = PetState();     // 7.07: another character (or the same one again) - its pet comes with SMSG_PET_SPELLS
    stable = StableWindow();
    petCdEnd_.clear();
    petCdLen_.clear();
    petGoneMs_ = 0;
    petMoodSeen_ = 0;
    petMoodWarnMs_ = 0;
    gossip = GossipMenu();
    corpse = CorpseInfo();
    resurrectOffer = ResurrectOffer();
    spiritHealerConfirm = 0;
    reclaimAt_ = corpseAskedMs_ = invScanMs_ = 0;
    lastLife_ = Life::Alive;
    lifeSeen_ = false;
    uiErrors.clear();
    xpGains.clear();
    channels_.clear();    // the server dropped us from every channel at logout
    autoZone_ = 0;
    autoJoined_.clear();
    autoLfg_ = false;
    itemAsked_.clear();
    itemWanted_.clear();
    itemEnchantTimers_.clear();   // 7.16: enchant countdowns belong to the old session
    spells.clear();
    actionBar = {};
    actionBarSeen = false;
    cast = CastState();
    cooldownEnd_.clear();
    unitCasts_.clear();
    auraTime_ = {};
    gcdEnd_ = 0;
    lastCastFail = 0xFFFFFFFFu;
    rep = ReputationState();   // the faction table (factions.txt) stays: static data
    vendor = VendorWindow();
    questDialog = QuestDialog();
    questStatus_.clear();
    statusAskedMs_.clear();
    questAsked_.clear();
    questWanted_.clear();
    questLogIds_.clear();
    questLogSeen_ = false;
    questLogHash_ = questLevel_ = statusRefreshMs_ = 0;
    pendingItemLines_.clear();
    pendingSells_.clear();
    pendingRepair_ = PendingRepair();
    trainer = TrainerWindow();
    binderConfirm = 0;
    party = Party();
    groupInviteFrom.clear();
    bindPending_ = false;
    bindSeen_ = false;
    pendingRequests_.clear();   // G10: no request of the last character solicits this one's windows
    friends.clear();
    ignored.clear();
    friendsSeen = false;
    guild = GuildState();
    guildInviteFrom.clear();
    guildInviteName.clear();
    bank = BankWindow();
    taxi = TaxiWindow();
    mail = MailWindow();
    newMail = false;
    auction = AuctionWindow();
    trade = TradeState();
    wardrobe = WardrobeView();
    mailTextAsked_.clear();
    for (MirrorTimer& m : mirror) m = MirrorTimer();
    envDamageTaken = lastEnvDamageMs = 0;
    fishBiteMs = 0;
    fishBiteGuid = 0;
    const float* p = wc.position();
    mover = Mover();   // a new session: default speeds, no water walking / walk mode from the last one
    mover.reset(p[0], p[1], p[2], wc.orientation(), nowMs);
    wc.onPacket = [this](const Packet& pk) { handle(pk.opcode, pk.data, now_); };
    sendActiveMover(nowMs);
}

const WorldObject* GameSession::selfObject() const {
    if (self_) return objects.find(self_);
    for (auto& [g, o] : objects.all())
        if (o.self) return &o;
    return nullptr;
}

void GameSession::detach() {
    if (wc_) wc_->onPacket = nullptr;
    wc_ = nullptr;
}

void GameSession::sendActiveMover(uint32_t nowMs) {
    Writer w;
    w.u64(self_);
    send(CMSG_SET_ACTIVE_MOVER, w.b, nowMs);
}

void GameSession::sendActiveMoverFor(uint64_t guid, uint32_t nowMs) {
    Writer w;
    w.u64(guid ? guid : self_);
    send(CMSG_SET_ACTIVE_MOVER, w.b, nowMs);
}

bool GameSession::wrathSystem(ProtoSystem s) const {
    using gamever::SystemProtocol;
    switch (s) {
        case ProtoSystem::Loot: return systems_.loot == SystemProtocol::Wrath;
        case ProtoSystem::Trade: return systems_.trade == SystemProtocol::Wrath;
        case ProtoSystem::Gossip: return systems_.gossip == SystemProtocol::Wrath;
        case ProtoSystem::Quest: return systems_.quest == SystemProtocol::Wrath;
        case ProtoSystem::Item: return systems_.item == SystemProtocol::Wrath;
        default: return false;
    }
}

// ------------------------------------------------------------------ Tier0 G10 solicitation
void GameSession::noteRequest(RequestKind kind, uint64_t guid, uint32_t id, uint32_t nowMs) {
    // Bounded and self-pruning: a note is only useful for a minute or so.
    pendingRequests_.erase(std::remove_if(pendingRequests_.begin(), pendingRequests_.end(),
                                          [&](const PendingRequest& p) { return nowMs - p.ms > 120000; }),
                           pendingRequests_.end());
    for (PendingRequest& p : pendingRequests_)
        if (p.kind == kind && p.guid == guid && p.id == id) { p.ms = nowMs; return; }
    if (pendingRequests_.size() >= 64) pendingRequests_.erase(pendingRequests_.begin());
    pendingRequests_.push_back(PendingRequest{kind, guid, id, nowMs});
}

bool GameSession::hasRequest(RequestKind kind, uint64_t guid, uint32_t id, uint32_t nowMs, uint32_t maxAgeMs) {
    // The internal offline server is this same binary, not a hostile remote
    // one: its scripted windows/results (a trainer list after a purchase, a
    // mined vein's loot) legitimately arrive without a client packet noting
    // itself first. Solicitation guards are for real connections.
    if (offlineOnly()) return true;
    for (const PendingRequest& p : pendingRequests_) {
        if (p.kind != kind || nowMs - p.ms > maxAgeMs) continue;
        if (guid && p.guid && p.guid != guid) continue;
        if (guid && !p.guid && kind != RequestKind::CastOrItem) continue;
        if (id && p.id && p.id != id) continue;
        return true;
    }
    return false;
}

bool GameSession::takeRequest(RequestKind kind, uint64_t guid, uint32_t id, uint32_t nowMs, uint32_t maxAgeMs) {
    for (size_t i = 0; i < pendingRequests_.size(); ++i) {
        const PendingRequest& p = pendingRequests_[i];
        if (p.kind != kind || nowMs - p.ms > maxAgeMs) continue;
        if (guid && p.guid && p.guid != guid) continue;
        if (guid && !p.guid && kind != RequestKind::CastOrItem) continue;
        if (id && p.id && p.id != id) continue;
        pendingRequests_.erase(pendingRequests_.begin() + (long)i);
        return true;
    }
    return offlineOnly();   // trusted internal server, as in hasRequest
}

bool GameSession::nearObject(uint64_t guid, float range, uint32_t nowMs) const {
    const WorldObject* o = guid ? objects.find(guid) : nullptr;
    if (!o || !o->hasPos) return false;
    float p[3];
    o->positionAt(nowMs, p);
    const MovementInfo& m = mover.info();
    const float dx = p[0] - m.x, dy = p[1] - m.y, dz = p[2] - m.z;
    return dx * dx + dy * dy + dz * dz <= range * range;
}

bool GameSession::solicitedWindow(uint64_t guid, uint32_t nowMs, float range) {
    if (!guid) return false;
    if (offlineOnly()) return true;   // scripted offline windows open unasked
    if (!hasRequest(RequestKind::Interact, guid, 0, nowMs, 60000)) return false;
    const WorldObject* o = objects.find(guid);
    if (o && o->hasPos && !nearObject(guid, range, nowMs)) return false;   // asked, then walked away
    return true;
}

// Every outgoing packet that legitimately expects a window, an action
// result or a persisted record notes itself here, at the one send() seam,
// so no sender can forget. Payloads below start with the NPC/object guid
// unless noted.
void GameSession::noteOutgoing(uint16_t op, const Bytes& data, uint32_t nowMs) {
    auto guid0 = [&]() -> uint64_t {
        if (data.size() < 8) return 0;
        uint64_t g;
        std::memcpy(&g, data.data(), 8);
        return g;
    };
    auto id8 = [&]() -> uint32_t {
        if (data.size() < 12) return 0;
        uint32_t v;
        std::memcpy(&v, data.data() + 8, 4);
        return v;
    };
    switch (op) {
        // NPC/object interaction: gossip, quest giver, vendor, trainer,
        // banker, flight master, auctioneer, stable master, mailbox,
        // game-object use, and the actions inside those windows (they
        // refresh the note while the player is still there).
        case 0x17B: case 0x17C:   // gossip hello / select option
        case 0x184: case 0x186: case 0x189: case 0x18A: case 0x18C:   // quest hello/query/accept/complete/request-reward
        case 0x19E: case 0x1A0: case 0x1A2: case 0x290: case 0x2A8:   // vendor list/sell/buy/buyback/repair
        case 0x1B0:               // trainer list
        case 0x1B7: case 0x1B9:   // banker activate / buy bank slot
        case 0x1AC:               // taxi query
        case 0x255: case 0x256: case 0x257: case 0x258: case 0x259: case 0x25A:   // auction hello + actions
        case 0x26F:               // list stabled pets
        case 0x23A:               // get mail list (mailbox guid)
        case 0x0B1:               // game-object use (chest loot, quest object, readable text)
        case 0x1B5: case 0x21C: case 0x2AA:   // binder activate / spirit-healer activate / talent-wipe confirm
            noteRequest(RequestKind::Interact, guid0(), 0, nowMs);
            break;
        case 0x18E:   // quest-giver choose reward: u64 npc, u32 quest
            noteRequest(RequestKind::Interact, guid0(), 0, nowMs);
            noteRequest(RequestKind::QuestComplete, guid0(), id8(), nowMs);
            break;
        case 0x15D:   // loot this corpse/chest
            noteRequest(RequestKind::Loot, guid0(), 0, nowMs);
            break;
        case 0x12E: {   // cast spell: u32 spell, u16 target flags, packed guid for unit/object/item targets
            uint64_t target = 0;
            if (data.size() >= 6) {
                Reader r(data);
                r.u32();
                const uint16_t flags = r.u16();
                if (flags & (0x0002 | 0x0010 | 0x0800)) target = r.packedGuid();
                if (r.bad) target = 0;
            }
            noteRequest(RequestKind::CastOrItem, target, 0, nowMs);
            break;
        }
        case 0x0AB: case 0x0AC:   // use item / open item (quest starter, container, readable)
            noteRequest(RequestKind::CastOrItem, 0, 0, nowMs);
            break;
        case 0x1B2:   // trainer buy spell: u64 npc, u32 spell
            noteRequest(RequestKind::Interact, guid0(), 0, nowMs);
            noteRequest(RequestKind::TrainerBuy, guid0(), id8(), nowMs);
            break;
        case 0x270: case 0x271: case 0x272: case 0x275:   // stable / unstable / buy slot / swap
            noteRequest(RequestKind::Interact, guid0(), 0, nowMs);
            noteRequest(RequestKind::StableAction, guid0(), 0, nowMs);
            break;
        case 0x089:   // guild roster
            noteRequest(RequestKind::GuildRoster, 0, 0, nowMs);
            break;
        case 0x1AD: case 0x312:   // activate taxi (express)
            noteRequest(RequestKind::Interact, guid0(), 0, nowMs);
            noteRequest(RequestKind::TaxiFly, guid0(), 0, nowMs);
            break;
        default:
            break;
    }
}

void GameSession::send(uint16_t op, const Bytes& data, uint32_t nowMs) {
    // Tap first, exactly as handle() does: a held-back packet is still recorded, so a packet
    // log shows what would have gone out (and the two directions stay symmetric).
    if (tap) tap(nowMs, 1, op, data);
    // G10 (7.60/S6-A16): the custom companion-gear, wardrobe and indoor-state
    // opcodes exist only between this client and its internal offline
    // server. On a real connection they are never sent, whoever asked: a
    // strict core logs or kicks for unknown opcodes.
    if ((op == 0x7FF0 || op == 0x7FF2 || op == 0x7FF4) && !offlineOnly()) { ++stats.offlineOnlyDropped; return; }
    noteOutgoing(op, data, nowMs);
    // A system declared Wrath must not go out in the classic layout: hold the packet back
    // (counted, so the gap is visible) until that system's Wrath sender lands behind this
    // seam. Classic sessions — including offline — never take this branch.
    if (wrathSystem(protoSystemOf(op))) { ++stats.wrathSystemPackets; return; }
    ++stats.packetsOut;
    if (wc_) wc_->send(op, data);
}

void GameSession::update(uint32_t nowMs) {
    now_ = nowMs;
    if (wc_ && !wc_->packetSink) updateLocalWardrobe();   // online transmog is local and follows acquired items
    for (OutPacket& p : mover.queue()) send(p.opcode, p.data, nowMs);
    mover.queue().clear();
    sendQueries(nowMs);
    pruneCooldowns(nowMs);
    updateLife(nowMs);
    if (nowMs - invScanMs_ >= 1000 || !invScanMs_) {   // names for everything we carry (the bag page)
        invScanMs_ = nowMs ? nowMs : 1;
        for (const InvItem& it : inventory())
            if (it.entry) itemInfo(it.entry);
    }
    updateQuests(nowMs);
    updateVendor(nowMs);
    updateServices(nowMs);
    updatePet(nowMs);
    updateGuildNames(nowMs);
    sendItemQueries(nowMs);
    // 6.87: the fight is over when what we were hitting is dead or gone. vMaNGOS sends SMSG_ATTACKSTOP when the victim dies,
    // before the update that says it is dead: the check at ATTACKSTOP saw it alive and the wish to attack stayed on, which
    // kept the player in combat mode (ready stance, strafing camera) after every kill.
    if (attackWanted_ || attackOn_) {
        const WorldObject* t = target_ ? objects.find(target_) : nullptr;
        if (!t || (t->isUnitLike() && t->dead())) attackWanted_ = attackOn_ = false;
    }
    // 7.19: a charge landed (or we walked into reach): start the auto-attack it deferred, now the server will take it.
    // A target that died or is gone drops it; so does a cast whose answer never came (below).
    if (attackAfterCast_ && !cast.active) {
        const WorldObject* t = target_ ? objects.find(target_) : nullptr;
        const WorldObject* me = selfObject();
        if (!t || !me || me->dead() || (t->isUnitLike() && t->dead()) ||
            nowMs - attackAfterCastMs_ > 8000)   // it ran: a charge that never got us there starts nothing later
            attackAfterCast_ = 0;
        else if (!attackWanted_ && targetInMelee()) { attackAfterCast_ = 0; startAttack(nowMs); }
    }
    retryAttack(nowMs);   // 7.19: an attack the server refused from out of reach starts when we get there
    expireRolls(nowMs);   // 6.88
    // A cast whose SPELL_GO / failure never arrived must not block the bar for ever.
    if (cast.active && nowMs - cast.startMs > cast.durMs + 2000) { cast = CastState(); attackAfterCast_ = 0; }
}

bool GameSession::takeTransferPending(uint32_t* map) {
    if (!transferPending_) return false;
    transferPending_ = false;
    if (map) *map = transferMap_;
    return true;
}

bool GameSession::selfServerMove(uint32_t nowMs, float pos[3], float* yaw, bool* taxi) const {
    const WorldObject* me = selfObject();
    if (!me || !me->pathRunning(nowMs)) return false;
    me->positionAt(nowMs, pos, yaw);
    if (taxi) *taxi = me->taxiFlight();
    return true;
}

void GameSession::endSelfServerMove(const float pos[3], float yaw, uint32_t nowMs) {
    WorldObject* me = objects.find(self_);
    if (!me) me = objects.find(objects.self());
    const bool taxi = me && me->taxiFlight();
    const uint32_t splineId = me ? me->pathSplineId : 0;
    float end[3] = {pos[0], pos[1], pos[2]};
    float endYaw = yaw;
    if (me && me->pathActive) me->positionAt(nowMs, end, &endYaw);   // the exact end of the spline, not the last frame
    else if (me && me->hasPos) {                                    // a stop packet: the server's place
        end[0] = me->mv.x; end[1] = me->mv.y; end[2] = me->mv.z; endYaw = me->mv.o;
    }
    if (me) {
        me->mv.x = end[0]; me->mv.y = end[1]; me->mv.z = end[2];
        me->mv.o = normalizeAngle(endYaw);
        me->mv.flags &= ~(uint32_t)MoveFlag::MaskMoving;
        me->hasPos = true;
        me->posMs = nowMs;
        me->pathActive = false;
        me->pathSmooth = false;
        me->pathDurMs = 0;
        me->path.clear();
    }
    mover.reset(end[0], end[1], end[2], endYaw, nowMs);
    // 7.20: the server started the spline on us and waits for CMSG_MOVE_SPLINE_DONE. Until it arrives vMaNGOS drops
    // every movement packet (Unit::HasPendingSplineDone), so the player stays at the spline's start server-side: blows
    // cannot land there (out of range), the grid does not load, and a relog puts us back. Not for a taxi: that one the
    // server ends itself and the client had never confirmed it.
    if (me) me->pathSplineId = 0;
    if (!taxi && splineId) {
        Writer w;
        writeMovementInfo(w, mover.snapshot(nowMs));
        w.u32(splineId);
        w.f32(0.0f);   // the stock 1.12 client sends a float after the id; the server reads past it
        send(CMSG_MOVE_SPLINE_DONE, w.b, nowMs);
    }
}

bool GameSession::takeTeleport(float pos[3], float* orient) {
    if (!teleported_) return false;
    teleported_ = false;
    const MovementInfo& m = mover.info();
    pos[0] = m.x; pos[1] = m.y; pos[2] = m.z;
    if (orient) *orient = m.o;
    return true;
}

bool GameSession::takeTransportSpawn(TransportSpawn* out) {
    if (!transportSpawnPending_) return false;
    transportSpawnPending_ = false;
    if (out) *out = transportSpawn_;
    return true;
}

void GameSession::ackForced(uint16_t ackOp, uint64_t guid, uint32_t counter, uint32_t nowMs, const float* speed) {
    Writer w;
    w.u64(guid);
    w.u32(counter);
    writeMovementInfo(w, mover.snapshot(nowMs));
    if (speed) w.f32(*speed);
    send(ackOp, w.b, nowMs);
}

void GameSession::sendQueries(uint32_t nowMs) {
    // A few queries per update, never hundreds inside one handler: a channel
    // list (512), a friend list (255) or a create packet (4096) queues its
    // GUIDs and they drain over the next updates (8 names, 16 object
    // templates, 8 pet names per update — a frame's worth, not a flood).
    for (uint64_t g : objects.takePetNameAsks())
        if (petNameWanted_.size() < 1024) petNameWanted_.push_back(g);
    for (uint64_t g : objects.takeCreated())
        if (createdWanted_.size() < ObjectTable::kMaxObjects) createdWanted_.push_back(g);
    uint32_t petSent = 0;
    while (!petNameWanted_.empty() && petSent < 8) {
        const uint64_t g = petNameWanted_.front();
        petNameWanted_.pop_front();
        const WorldObject* o = objects.find(g);
        const uint32_t num = o ? o->field(UF::UNIT_FIELD_PETNUMBER) : 0;
        if (!num) continue;
        objects.notePetNameQuery(num);
        Writer w;
        w.u32(num);
        w.u64(g);
        send(0x052, w.b, nowMs);   // CMSG_PET_NAME_QUERY
        ++stats.queries;
        ++petSent;
    }
    uint32_t objSent = 0, scanned = 0;
    while (!createdWanted_.empty() && objSent < 16 && scanned < 512) {
        ++scanned;
        const uint64_t g = createdWanted_.front();
        createdWanted_.pop_front();
        const WorldObject* o = objects.find(g);
        if (!o || o->self) continue;
        Writer w;
        if (o->type == ObjType::Player) {
            if (objects.hasPlayerName(g) || !askedNames_.insert(g).second) continue;
            objects.noteNameQuery(g);
            w.u64(g);
            send(ObjOp::CMSG_NAME_QUERY, w.b, nowMs);
        } else if (o->type == ObjType::Unit && o->entry()) {
            if (objects.hasCreatureInfo(o->entry()) || !askedCreatures_.insert(o->entry()).second) continue;
            objects.noteCreatureQuery(o->entry());
            w.u32(o->entry());
            w.u64(g);
            send(ObjOp::CMSG_CREATURE_QUERY, w.b, nowMs);
        } else if (o->type == ObjType::GameObject && o->entry()) {
            if (objects.hasGameObjectInfo(o->entry()) || !askedGos_.insert(o->entry()).second) continue;
            objects.noteGameObjectQuery(o->entry());
            w.u32(o->entry());
            w.u64(g);
            send(ObjOp::CMSG_GAMEOBJECT_QUERY, w.b, nowMs);
        } else {
            continue;
        }
        ++stats.queries;
        ++objSent;
    }
    uint32_t nameSent = 0;
    while (!nameWanted_.empty() && nameSent < 8) {
        const uint64_t g = nameWanted_.front();
        nameWanted_.pop_front();
        if (!g || objects.hasPlayerName(g)) continue;
        objects.noteNameQuery(g);
        Writer w;
        w.u64(g);
        send(ObjOp::CMSG_NAME_QUERY, w.b, nowMs);
        ++stats.queries;
        ++nameSent;
    }
}

float GameSession::gameHour(uint32_t nowMs) const {
    if (!clock.set) return -1.0f;
    double m = (double)clock.baseMinutes + (double)(uint32_t)(nowMs - clock.atMs) / 1000.0 * (double)clock.minutesPerSec;
    m = std::fmod(m, 1440.0);
    if (m < 0) m += 1440.0;
    return (float)(m / 60.0);
}

namespace {
constexpr uint16_t CMSG_VITA_COMPANION_GEAR = 0x7FF0;
constexpr uint16_t SMSG_VITA_COMPANION_GEAR = 0x7FF1;
}

void GameSession::requestCompanionGear(uint64_t guid, uint32_t nowMs) {
    if (!guid) return;
    Writer w; w.u8(0); w.u64(guid);
    send(CMSG_VITA_COMPANION_GEAR, w.b, nowMs);
}

void GameSession::companionMenuState(bool open, uint32_t nowMs) {
    Writer w; w.u8(9); w.u64(0); w.u8(open ? 1 : 0);
    send(CMSG_VITA_COMPANION_GEAR, w.b, nowMs);
}

void GameSession::companionGearAction(uint8_t action, uint64_t guid, uint8_t slot, uint32_t nowMs) {
    if (!guid || action < 1 || (action > 3 && action != 8)) return;
    Writer w; w.u8(action); w.u64(guid); w.u8(slot);
    send(CMSG_VITA_COMPANION_GEAR, w.b, nowMs);
}

void GameSession::companionBagAction(uint8_t action, uint64_t guid, uint16_t index, uint32_t nowMs, uint16_t count, bool force) {
    if (!guid || action < 4 || (action > 6 && action != 10 && action != 11)) return;
    Writer w; w.u8(action); w.u64(guid);
    if (action == 4 || action == 10) { w.u8((uint8_t)(index >> 8)); w.u8((uint8_t)(index & 0xFF)); w.u16(count ? count : 1); w.u8(force ? 1 : 0); }   // (bag << 8 | slot)
    else w.u16(index);
    send(CMSG_VITA_COMPANION_GEAR, w.b, nowMs);
}

void GameSession::companionLootGive(uint64_t guid, uint8_t lootSlot, bool wear, uint32_t nowMs) {
    if (!guid) return;
    Writer w; w.u8(7); w.u64(guid); w.u8(lootSlot); w.u8(wear ? 1 : 0);
    send(CMSG_VITA_COMPANION_GEAR, w.b, nowMs);
}

namespace {
int clientTransmogSlot(uint32_t inv) {
    switch (inv) {
        case 1: return 0; case 3: return 2; case 4: return 3; case 5: case 20: return 4; case 6: return 5;
        case 7: return 6; case 8: return 7; case 9: return 8; case 10: return 9; case 16: return 14; case 19: return 18;
        case 13: case 17: case 21: return 15; case 14: case 22: case 23: return 16; case 15: case 25: case 26: return 17;
        default: return -1;
    }
}
bool clientSlotTakes(int slot, uint32_t inv) {
    const int s = clientTransmogSlot(inv);
    if (s == slot) return true;
    if (slot == 16 && (inv == 13 || inv == 17 || inv == 21)) return inv == 13;
    if (slot == 15 && inv == 13) return true;
    if (slot == 16 && inv == 14) return true;
    return false;
}
}
void GameSession::updateLocalWardrobe() {
    if (!wc_ || wc_->packetSink || !selfObject()) return;
    const WorldObject* me = selfObject();
    WardrobeView::Target* target = nullptr;
    for (auto& t : wardrobe.targets) if (t.guid == self_) { target = &t; break; }
    if (!target) {
        wardrobe.targets.push_back(WardrobeView::Target());
        target = &wardrobe.targets.back();
        target->guid = self_;
        target->name = selfName;
    }
    for (int slot = 0; slot < 19; ++slot) {
        const uint16_t field = (uint16_t)(UF::PLAYER_VISIBLE_ITEM_1_0 + UF::PLAYER_VISIBLE_ITEM_STRIDE * slot);
        const uint32_t entry = me->fields.size() > field ? me->field(field) : 0;
        target->real[(size_t)slot] = entry;
        if (!target->active) target->look[(size_t)slot] = entry;
        if (!entry) continue;
        const ItemInfo* info = itemInfoIfKnown(entry);
        if (!info) { itemInfo(entry); continue; }
        if ((info->cls != 2 && info->cls != 4) || clientTransmogSlot(info->inventoryType) < 0) continue;
        if (std::find(wardrobe.items.begin(), wardrobe.items.end(), entry) == wardrobe.items.end()) {
            wardrobe.items.insert(std::lower_bound(wardrobe.items.begin(), wardrobe.items.end(), entry), entry);
        }
    }
    for (const InvItem& it : inventory()) {
        if (!it.entry) continue;
        const ItemInfo* info = itemInfoIfKnown(it.entry);
        if (!info) { itemInfo(it.entry); continue; }
        if ((info->cls != 2 && info->cls != 4) || clientTransmogSlot(info->inventoryType) < 0) continue;
        if (std::find(wardrobe.items.begin(), wardrobe.items.end(), it.entry) == wardrobe.items.end())
            wardrobe.items.insert(std::lower_bound(wardrobe.items.begin(), wardrobe.items.end(), it.entry), it.entry);
    }
    wardrobe.loaded = true;
}
void GameSession::openLocalWardrobe(uint32_t nowMs) {
    if (wc_ && wc_->packetSink) { requestWardrobe(nowMs); return; }
    updateLocalWardrobe();
    wardrobe.status = 0;
    wardrobe.nearNpc = true;
    wardrobe.npc = self_;
    ++wardrobe.revision;
}
uint32_t GameSession::wardrobeCost(const std::array<uint32_t, 19>& items, bool save) const {
    if (wc_ && !wc_->packetSink) return 0;   // online appearance changes are entirely free
    uint64_t total = 0;
    for (uint32_t entry : items) {
        if (const ItemInfo* i = itemInfoIfKnown(entry)) total += i->buyPrice;
    }
    const uint64_t adjusted = save ? total * 75 / 100 : total + total / 10;
    return (uint32_t)std::min<uint64_t>(10000, adjusted);
}
void GameSession::requestWardrobe(uint32_t nowMs) {
    if (wc_ && !wc_->packetSink) { openLocalWardrobe(nowMs); return; }
    Writer w; w.u8(0); send(0x7FF2, w.b, nowMs);
}
void GameSession::wardrobeApply(uint8_t preset, uint64_t target, uint32_t nowMs) {
    if (!wc_ || !wc_->packetSink) {
        updateLocalWardrobe();
        WardrobeView::Target* t = nullptr;
        for (auto& x : wardrobe.targets) if (x.guid == target) { t = &x; break; }
        if (!t || preset >= 10 || !(wardrobe.used & (1u << preset))) { wardrobe.status = 4; return; }
        if (wardrobeCost(wardrobe.outfits[(size_t)preset], false) > money()) { wardrobe.status = 1; return; }
        t->active = true; t->look = wardrobe.outfits[(size_t)preset]; wardrobe.status = 0; return;
    }
    Writer w; w.u8(1); w.u8(preset); w.u64(target); send(0x7FF2, w.b, nowMs);
}
void GameSession::wardrobeSave(uint8_t preset, const std::array<uint32_t, 19>& items, uint32_t nowMs) {
    if (!wc_ || !wc_->packetSink) {
        updateLocalWardrobe();
        bool ok = preset < 10;
        for (int slot = 0; ok && slot < 19; ++slot) {
            const uint32_t entry = items[(size_t)slot];
            if (!entry) continue;
            const ItemInfo* info = itemInfoIfKnown(entry);
            if (!info || std::find(wardrobe.items.begin(), wardrobe.items.end(), entry) == wardrobe.items.end() ||
                !clientSlotTakes(slot, info->inventoryType)) ok = false;
        }
        if (!ok) { wardrobe.status = 3; return; }
        if (wardrobeCost(items, true) > money()) { wardrobe.status = 1; return; }
        wardrobe.outfits[(size_t)preset] = items;
        wardrobe.used |= (uint16_t)(1u << preset);
        wardrobe.status = 0;
        return;
    }
    Writer w; w.u8(2); w.u8(preset);
    for (uint32_t e : items) w.u32(e);
    send(0x7FF2, w.b, nowMs);
}
void GameSession::wardrobeClear(uint64_t target, uint32_t nowMs) {
    if (!wc_ || !wc_->packetSink) {
        for (auto& t : wardrobe.targets) if (t.guid == target) { t.active = false; t.look = t.real; wardrobe.status = 0; break; }
        return;
    }
    Writer w; w.u8(3); w.u64(target); send(0x7FF2, w.b, nowMs);
}

bool GameSession::handleWardrobe(uint16_t op, const Bytes& data, uint32_t nowMs) {
    // G10 (S6-A16): wardrobe state is offline-only; an online server sending
    // these opcodes opens no fake window and replaces no appearance state.
    if ((op == 0x7FF2 || op == 0x7FF3) && !offlineOnly()) { ++stats.offlineOnlyDropped; return true; }
    if (op == 0x7FF2) {
        Reader r(data);
        const uint64_t npc = r.u64();
        // The window opens only for the NPC the player just interacted with.
        if (!r.bad && npc && solicitedWindow(npc, nowMs) && life() == Life::Alive) {
            closeGossip(); wardrobe.npc = npc; ++wardrobe.revision;
        } else if (!r.bad && npc) ++stats.unsolicitedDropped;
        return true;
    }
    if (op != 0x7FF3) return false;
    Reader r(data);
    WardrobeView v;
    v.status = r.u8();
    v.nearNpc = r.u8() != 0;
    v.used = r.u16();
    for (auto& o : v.outfits) for (uint32_t& e : o) e = r.u32();
    const uint32_t n = r.u32();
    if (r.bad || n > 20000) return true;
    v.items.resize(n);
    for (uint32_t& e : v.items) e = r.u32();
    const uint8_t nt = r.u8();
    if (nt > 64) return true;   // G10: the player plus companions, never a crowd
    for (uint8_t i = 0; i < nt && !r.bad; ++i) {
        WardrobeView::Target t;
        t.guid = r.u64(); t.active = r.u8() != 0; t.name = capUtf8(r.cstr(), kMaxNameBytes);
        for (uint32_t& e : t.look) e = r.u32();
        for (uint32_t& e : t.real) e = r.u32();
        v.targets.push_back(std::move(t));
    }
    if (r.bad) return true;
    v.loaded = true;
    v.npc = wardrobe.npc;
    v.revision = wardrobe.revision;
    wardrobe = std::move(v);
    return true;
}

bool GameSession::handleCompanionGear(uint16_t op, const Bytes& data, uint32_t nowMs) {
    if (handleWardrobe(op, data, nowMs)) return true;
    if (op != SMSG_VITA_COMPANION_GEAR) return false;
    // G10 (S6-A16): companion gear is offline-only; online it must not grow
    // the cache by distinct GUIDs or replace the open view.
    if (!offlineOnly()) { ++stats.offlineOnlyDropped; return true; }
    Reader r(data);
    CompanionGearView view;
    view.status = r.u8();
    if (view.status == 0xFE) {
        const uint64_t guid = r.u64(); const uint8_t mode = r.u8(); const uint32_t cost = r.u32();
        if (!r.bad) {
            for (auto it = companionRepairQuotes.begin(); it != companionRepairQuotes.end(); ++it)
                if (it->first == guid) { companionRepairQuotes.erase(it); break; }
            if (mode == 1 && companionRepairQuotes.size() < 64) companionRepairQuotes.push_back({guid, cost});
        }
        return true;
    } view.guid = r.u64(); view.level = r.u16();
    view.cls = r.u8(); view.role = r.u8(); view.lockedSlots = r.u32(); view.name = capUtf8(r.cstr(), kMaxNameBytes);
    for (size_t i = 0; i < view.equipment.size(); ++i) {
        view.equipment[i] = r.u32(); view.durabilityLost[i] = r.u16();
    }
    if (r.left() >= 9) { view.autoGear = r.u8() != 0; view.heirloomMask = r.u32(); view.recruitMask = r.u32(); }
    if (r.left() >= 2) {
        view.bagCap = r.u8();
        const uint8_t n = r.u8();
        for (uint8_t i = 0; i < n && !r.bad; ++i) { const uint32_t e = r.u32(); const uint16_t c = r.u16(); view.bag.push_back({e, c}); }
    }
    if (!r.bad && r.left()) {
        for (const auto& pair : view.bag) {
            InvItem it; it.entry = pair.first; it.count = pair.second;
            it.durability = r.u32(); it.maxDurability = r.u32();
            it.randomProp = r.u32();
            for (int k = 0; k < 5; ++k) it.enchant[k].id = r.u32();
            it.enchant[1].leftMs = (int32_t)r.u32(); it.enchant[1].charges = r.u16();
            view.bagDetails.push_back(it);
        }
    }
    if (!r.bad && r.left()) {
        const uint8_t n = r.u8();
        if (n > 19) return true;
        for (uint8_t i = 0; i < n; ++i) view.heirloomReserve.push_back(r.u32());
    }
    if (!r.bad) {
        if (view.name.size() > 64) view.name.resize(64);
        bool found = false;
        for (CompanionGearView& c : companionGearCache) if (c.guid == view.guid) { c = view; found = true; }
        if (!found) {
            if (companionGearCache.size() >= 64) companionGearCache.erase(companionGearCache.begin());
            companionGearCache.push_back(view);
        }
        companionGear = std::move(view);
    }
    return true;
}

bool GameSession::handle(uint16_t op, const Bytes& data, uint32_t nowMs) {
    if (tap) tap(nowMs, 0, op, data);
    // Same seam on the way in: a Wrath-declared system's packets are consumed here, never fed
    // to the classic parsers, until its Wrath handler replaces this routing.
    if (wrathSystem(protoSystemOf(op))) { ++stats.wrathSystemPackets; return true; }
    if (objects.handle(op, data, nowMs)) {
        if (!self_ && !wc_)   // replays: take our GUID from the object the server flagged as SELF
            if (const WorldObject* me = selfObject()) { self_ = me->guid; objects.setSelf(self_); }
        // #331: our own create/movement block carries the speeds the server has for us right now - a hunter
        // aspect's run speed among them. Adopt them into the mover, as the stock client does: the server only
        // sends SMSG_FORCE_*_SPEED_CHANGE when a speed changes, so after a relog or a map change (the mover
        // reset to defaults, the aura still listed) nothing else ever restored the aspect's speed until it was
        // re-applied. Only a fresh block counts - the object's copy goes stale between blocks, and a forced
        // change in between must not be undone by it.
        if (WorldObject* me = self_ ? objects.find(self_) : nullptr; me && me->speedsFresh) {
            me->speedsFresh = false;
            auto sane = [](float v) { return v > 0.1f && v < 100.0f; };
            if (sane(me->speeds.walk)) mover.speeds.walk = me->speeds.walk;
            if (sane(me->speeds.run)) mover.speeds.run = me->speeds.run;
            if (sane(me->speeds.runBack)) mover.speeds.runBack = me->speeds.runBack;
            if (sane(me->speeds.swim)) mover.speeds.swim = me->speeds.swim;
            if (sane(me->speeds.swimBack)) mover.speeds.swimBack = me->speeds.swimBack;
            if (sane(me->speeds.turn)) mover.speeds.turn = me->speeds.turn;
        }
        return true;
    }
    Reader r(data);
    switch (op) {
        case MoveOp::TeleportAck: {   // server-initiated teleport within the map
            uint64_t g = r.packedGuid();
            uint32_t counter = r.u32();
            MovementInfo m;
            const size_t movementStart = r.pos;
            if (objects.turtle) {
                if (!readMovementInfo(r, m, true) || r.left() != 0) {
                    r.pos = movementStart; r.bad = false; m = MovementInfo{};
                    if (!readMovementInfo(r, m)) return true;
                }
            } else if (!readMovementInfo(r, m)) return true;
            if (g != self_) {
                if (WorldObject* o = objects.find(g)) { o->mv = m; o->posMs = nowMs; o->pathActive = false; }
                return true;
            }
            mover.reset(m.x, m.y, m.z, m.o, nowMs);
            Writer w;
            w.u64(self_);
            w.u32(counter);
            w.u32(nowMs);
            send(MoveOp::TeleportAck, w.b, nowMs);
            // The server set our position itself and ignores movement until this ACK;
            // anything still queued was measured from the old spot.
            mover.queue().clear();
            teleported_ = true;
            transferTransportEntry_ = 0;   // 7.24: a plain teleport is no transport transfer
            transportSpawnPending_ = false;
            triggerWatch.rearm();   // we stand where the server put us: no trigger fires until we walk into one
            ++stats.teleports;
            return true;
        }
        case SMSG_NEW_WORLD: {
            map_ = r.u32();
            float x = r.f32(), y = r.f32(), z = r.f32(), o = r.f32();
            if (r.bad || !validPose(x, y, z, o)) return true;   // never clear the world for a NaN/absurd spawn
            // vMaNGOS (Player::TeleportTo) puts the transport entry in SMSG_TRANSFER_PENDING only on some paths, but
            // SendNewWorld always sends the offset ON the transport while we ride one. A transfer pending without the
            // entry, while we stand on a ship / zeppelin, with a position that is plainly a deck offset: the same
            // transport carries us (Booty Bay -> Ratchet: the offset was taken for world coordinates - a fall from
            // the sky at the destination).
            if (!transferTransportEntry_ && mover.onTransport() && mover.info().transportGuid &&
                std::fabs(x) < 150.0f && std::fabs(y) < 150.0f && std::fabs(z) < 150.0f) {
                if (const WorldObject* t = objects.find(mover.info().transportGuid)) transferTransportEntry_ = t->entry();
                ++stats.transportTransfersInferred;
            }
            const bool byTransport = transferTransportEntry_ != 0;
            // The server has confirmed a passenger transfer. Keep that already-known ship even if the destination
            // map does not immediately re-announce it; discard the rest of the old world's objects as usual.
            ObjectTable::TransportMemory carriedShip;
            if (byTransport) {
                for (const auto& m : objects.transportMemory(nowMs)) {
                    if (m.entry == transferTransportEntry_ && m.guid == mover.info().transportGuid) { carriedShip = m; break; }
                }
            }
            objects.clear();
            objects.setSelf(self_);
            if (carriedShip.guid) objects.restoreTransport(carriedShip, nowMs);
            triggerWatch.rearm();
            mover.queue().clear();   // anything still queued was measured in the old world / on the old transport
            if (byTransport) {
                // 7.24: on a transport the server sends the offset on it, not a world position (vMaNGOS
                // Player::SendNewWorld: m_movementInfo.GetTransportPos()). main.cpp waits for the transport object in the
                // new map, puts the offset on it and only then has a world position to load the ground around.
                transportSpawn_ = TransportSpawn{transferTransportEntry_, x, y, z, o};
                transportSpawnPending_ = true;
                teleported_ = false;
            } else {
                mover.reset(x, y, z, o, nowMs);
                transportSpawnPending_ = false;
                teleported_ = true;
            }
            transferTransportEntry_ = 0;
            send(MoveOp::WorldportAck, {}, nowMs);
            sendActiveMover(nowMs);
            ++stats.newWorlds;
            return true;
        }
        // 6.60: the server's clock (the sky's time of day): a packed time (minute 0-5, hour 6-10, weekday 11-13, day 14-19, month 20-23,
        // year 24-28 - the realm's real time of day, vMaNGOS sends the wall clock) and, in two of them, the speed in game minutes per
        // second (1/60: the clock keeps realm time)
        case SMSG_PLAY_SOUND:      // u32 SoundEntries id (a script's / a text's sound, centred)
        case SMSG_PLAY_OBJECT_SOUND: {   // u32 sound, u64 source (positioned at it)
            WorldSound w;
            w.kind = WorldSound::DirectSound;
            w.spell = r.u32();
            if (op == SMSG_PLAY_OBJECT_SOUND) w.src = r.u64();
            if (!r.bad && w.spell) worldSound(w);
            return true;
        }
        case SMSG_WEATHER: {   // WoWVita: u32 type, f32 grade, u32 sound, u8 change
            const uint32_t type = r.u32();
            const float grade = r.f32();
            const uint32_t sound = r.u32();
            const uint8_t change = r.u8();
            if (r.bad || type > 3 || !(grade >= 0.0f) || grade > 1.5f) return true;
            weather.type = type;
            weather.grade = type ? std::min(grade, 1.0f) : 0.0f;
            weather.sound = sound;
            weather.instant = change != 0;
            ++weather.updates;
            return true;
        }
        case SMSG_LOGIN_SETTIMESPEED:
        case SMSG_GAMESPEED_SET:
        case SMSG_GAMETIME_UPDATE:
        case SMSG_GAMETIME_SET: {
            const uint32_t packed = r.u32();
            const bool hasSpeed = op == SMSG_LOGIN_SETTIMESPEED || op == SMSG_GAMESPEED_SET;
            const float speed = hasSpeed ? r.f32() : clock.minutesPerSec;
            if (r.bad) return true;
            const uint32_t minute = packed & 0x3F, hour = (packed >> 6) & 0x1F;
            if (minute > 59 || hour > 23) return true;
            clock.set = true;
            clock.baseMinutes = (float)(hour * 60 + minute);
            clock.atMs = nowMs;
            if (hasSpeed && speed > 0.0f && speed < 100.0f) clock.minutesPerSec = speed;
            ++clock.updates;
            return true;
        }
        case SMSG_TRANSFER_PENDING: {   // u32 map [, u32 transport entry, u32 old map id]: a new map is being loaded
            uint32_t m = r.u32();
            if (r.bad) return true;
            transferMap_ = m;
            transferPending_ = true;
            transportSpawnPending_ = false;
            transferTransportEntry_ = 0;
            if (r.left() >= 4) {
                transferTransportEntry_ = r.u32();   // 7.24: a ship / zeppelin carries us to the other continent
                if (r.left() >= 4) r.u32();          // the old map id (the new world's local position is enough)
            }
            return true;
        }
        case 0x159: {   // SMSG_CLIENT_CONTROL_UPDATE: packed guid, u8 allow (Unit::Possess / charm: whose movement the client sends)
            const uint64_t g = r.packedGuid();
            const bool allow = r.left() >= 1 && r.u8() != 0;
            if (g == self_) selfLocked_ = !allow;
            else if (allow) controlGuid_ = g;
            else if (controlGuid_ == g) controlGuid_ = 0;
            return true;
        }
        case SMSG_FORCE_RUN_SPEED_CHANGE:
        case SMSG_FORCE_RUN_BACK_SPEED_CHANGE:
        case SMSG_FORCE_SWIM_SPEED_CHANGE:
        case SMSG_FORCE_WALK_SPEED_CHANGE:
        case SMSG_FORCE_SWIM_BACK_SPEED_CHANGE: {
            uint64_t g = readGuidBySize(r, 8);
            uint32_t counter = r.u32();
            float speed = r.f32();
            if (r.bad || !(speed > 0.1f && speed < 100.0f)) return true;
            if (g != self_) return true;
            MoveSpeeds& s = mover.speeds;
            uint16_t ack = 0;
            switch (op) {
                case SMSG_FORCE_RUN_SPEED_CHANGE: s.run = speed; ack = CMSG_FORCE_RUN_SPEED_CHANGE_ACK; break;
                case SMSG_FORCE_RUN_BACK_SPEED_CHANGE: s.runBack = speed; ack = CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK; break;
                case SMSG_FORCE_SWIM_SPEED_CHANGE: s.swim = speed; ack = CMSG_FORCE_SWIM_SPEED_CHANGE_ACK; break;
                case SMSG_FORCE_WALK_SPEED_CHANGE: s.walk = speed; ack = CMSG_FORCE_WALK_SPEED_CHANGE_ACK; break;
                default: s.swimBack = speed; ack = CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK; break;
            }
            if (WorldObject* me = objects.find(self_)) {   // #331: the object's copy follows, so it never disagrees
                switch (op) {
                    case SMSG_FORCE_RUN_SPEED_CHANGE: me->speeds.run = speed; break;
                    case SMSG_FORCE_RUN_BACK_SPEED_CHANGE: me->speeds.runBack = speed; break;
                    case SMSG_FORCE_SWIM_SPEED_CHANGE: me->speeds.swim = speed; break;
                    case SMSG_FORCE_WALK_SPEED_CHANGE: me->speeds.walk = speed; break;
                    default: me->speeds.swimBack = speed; break;
                }
            }
            ackForced(ack, self_, counter, nowMs, &speed);
            ++stats.speedChanges;
            return true;
        }
        case SMSG_FORCE_MOVE_ROOT:
        case SMSG_FORCE_MOVE_UNROOT: {
            uint64_t g = readGuidBySize(r, 4);
            uint32_t counter = r.u32();
            if (r.bad || g != self_) return true;
            bool root = op == SMSG_FORCE_MOVE_ROOT;
            mover.setRooted(root);
            ackForced(root ? CMSG_FORCE_MOVE_ROOT_ACK : CMSG_FORCE_MOVE_UNROOT_ACK, self_, counter, nowMs, nullptr);
            ++stats.roots;
            return true;
        }
        default:
            return handleCompanionGear(op, data, nowMs) || handleSocial(op, data, nowMs) || handleSpells(op, data, nowMs) || handleItems(op, data, nowMs) ||
                   handleLife(op, data, nowMs) || handleFactions(op, data, nowMs) || handleVendor(op, data, nowMs) ||
                   handleQuests(op, data, nowMs) || handleGroup(op, data, nowMs) || handleFriends(op, data, nowMs) ||
                   handleServices(op, data, nowMs) || handleMail(op, data, nowMs) || handleAuction(op, data, nowMs) ||
                   handleTrade(op, data, nowMs) || handleWater(op, data, nowMs) || handlePet(op, data, nowMs);
    }
}

// ------------------------------------------------------------------ packet log
bool PacketLog::open(const char* path) {
    close();
    f_ = fopen(path, "wb");
    if (!f_) return false;
    setvbuf(f_, nullptr, _IOFBF, 64 * 1024);   // SD card: write in big chunks
    fwrite("W3DL", 1, 4, f_);
    return true;
}

void PacketLog::write(uint32_t ms, int dir, uint16_t op, const Bytes& data) {
    if (!f_) return;
    uint8_t h[11];
    uint32_t len = (uint32_t)data.size();
    memcpy(h, &ms, 4);
    h[4] = (uint8_t)dir;
    memcpy(h + 5, &op, 2);
    memcpy(h + 7, &len, 4);
    fwrite(h, 1, sizeof h, f_);
    if (len) fwrite(data.data(), 1, len, f_);
}

void PacketLog::close() {
    if (f_) fclose(f_);
    f_ = nullptr;
}

bool readPacketLog(const char* path, std::vector<LoggedPacket>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char magic[4];
    bool ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "W3DL", 4) == 0;
    uint8_t h[11];
    while (ok && fread(h, 1, sizeof h, f) == sizeof h) {
        LoggedPacket p;
        uint32_t len;
        memcpy(&p.ms, h, 4);
        p.dir = h[4];
        memcpy(&p.opcode, h + 5, 2);
        memcpy(&len, h + 7, 4);
        if (len > (16u << 20)) { ok = false; break; }
        p.data.resize(len);
        if (len && fread(p.data.data(), 1, len, f) != len) { ok = false; break; }
        out.push_back(std::move(p));
    }
    fclose(f);
    return ok;
}

}  // namespace w3n
