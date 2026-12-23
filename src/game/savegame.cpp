// Save games (see savegame.hpp for the file layout and the design).
//
// Every struct with mutable state has ONE io(ar, obj) visitor below that names each member in
// declaration order. The same visitor drives three archives:
//   OutAr   - writes the members (little-endian, fixed widths: int = 4 bytes, size_t = 8),
//   InAr    - reads them back,
//   CountAr - counts the visited members at compile time.
// Guards against forgetting a member when a struct grows:
//   - aggregates: static_assert(aggregateFields<T>() == visitedFields<T>()) - the real member
//     count (probed with brace initialisation) must equal the members io() visits;
//   - every saved type: static_assert(sizeof(T) == ...) on libc++ / 64-bit (the dev setup),
//     which also covers World and PathFinder (not aggregates). When one fires: add the new
//     member to io(), bump kSaveVersion if the format changed, then update the size.

#include "game/savegame.hpp"
#include "game/start_kit_io.hpp"
#include "formats/content_transfer.hpp"

#include "game/lockstep.hpp"

#include "game/world.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace d2k::game {

void SaveWriter::f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
void SaveWriter::bytes(const void* p, std::size_t n) {
    if (!n) return;
    const auto* b = static_cast<const std::uint8_t*>(p);
    buf_.insert(buf_.end(), b, b + n);
}
void SaveWriter::str(const std::string& s) {
    u32(static_cast<std::uint32_t>(s.size()));
    bytes(s.data(), s.size());
}

float SaveReader::f32() { return std::bit_cast<float>(u32()); }
void SaveReader::bytes(void* p, std::size_t n) {
    need(n);
    if (n) std::memcpy(p, d_.data() + pos_, n);
    pos_ += n;
}
std::string SaveReader::str() {
    const std::uint32_t n = u32();
    need(n);
    std::string s(reinterpret_cast<const char*>(d_.data() + pos_), n);
    pos_ += n;
    return s;
}
std::span<const std::uint8_t> SaveReader::take(std::size_t n) {
    need(n);
    auto s = d_.subspan(pos_, n);
    pos_ += n;
    return s;
}

std::uint64_t fnv1a64(std::span<const std::uint8_t> data) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::uint8_t b : data) {
        h ^= b;
        h *= 0x100000001b3ull;
    }
    return h;
}

namespace {

template <class T> struct IsStdArray : std::false_type {};
template <class T, std::size_t N> struct IsStdArray<std::array<T, N>> : std::true_type {};
template <class T> struct IsStdVector : std::false_type {};
template <class T, class A> struct IsStdVector<std::vector<T, A>> : std::true_type {};

// Upper bound for element counts read from a file (cells of a 128x128 map are 16384).
constexpr std::uint32_t kMaxElements = 1u << 20;
constexpr std::uint32_t kModernTailMagic = 0x4E444F4D;  // "MODN"
constexpr std::uint32_t kRulesTailMagic = 0x4C555352;   // "RSUL": optional rules (v13)
constexpr std::uint32_t kMpTailMagic = 0x4D4C5550;      // "PULM": several human sides (v11)
constexpr std::uint32_t kDifficultyTailMagic = 0x46464944;  // "DIFF": per-side AI difficulty (v17)
constexpr std::uint32_t kFactoryQueuesMagic = 0x53434146;  // "FACS" (v28)
constexpr std::uint32_t kConstructionMagic = 0x44524159;   // "YARD" (v28)
constexpr std::uint32_t kVeterancyMagic = 0x53544556;  // "VETS" (v27)
constexpr std::uint32_t kInfantryTurnsMagic = 0x4E525554;  // "TURN": on foot, move while turning (v26)
constexpr std::uint32_t kSlonRulesMagic = 0x4E4F4C53;      // "SLON": "Building decay: Off" / "Firing on the move: On"
// The save version that introduced the Slon rules tail and SaveMeta bits 16 / 32 of the second rules byte (v29).
constexpr std::uint32_t kSlonRulesVersion = 29;
// The 0.0.7 rules ("Build speed", "Multiplayer-only units: Off", "Idle harvesters: Back to work", "Starport order
// limit: 6 per starport", "Start positions: Shared"): an optional "R007" world tail, SaveMeta bit 64 of the second rules
// byte + a third rules byte, and the starport limit value 255. Nothing of it is written or read by a build whose
// kSaveVersion is below this, so saves stay byte-identical until the version is bumped.
// (kRules007Version is savegame.hpp kRules007SaveVersion.)
constexpr std::uint32_t kRules007Version = kRules007SaveVersion;
constexpr std::uint32_t kRules007Magic = 0x37303052;  // "R007"
constexpr std::uint32_t kYourHouseTailMagic = 0x45535548;  // "HUSE": "Your house" swapped sides (v19)
// Shift-queued orders (World::orderQueue_, order_queue.cpp): a marked tail after the Slon rules, written only when a
// unit has a list (else the same bytes as version 29).
constexpr std::uint32_t kOrderQueueMagic = 0x55514853;  // "SHQU"
constexpr std::uint32_t kOrderQueueVersion = 30;  // (v30: Shift-queued orders)
constexpr std::uint32_t kLargeMapMagic = 0x4547524C;  // "LRGE": high bytes of tile coordinates on maps above 255
constexpr std::uint32_t kLargeMapVersion = 31;  // (v31: the large-map tail)
constexpr std::uint32_t kImperialGuardMagic = 0x44524749;  // "IGRD": the additional Imperial heavy unit
constexpr std::uint32_t kAllyOrdersMagic = 0x594c4c41;  // "ALLY": active ally orders or a gift cooldown
constexpr std::uint32_t kHouseFiltersMagic = 0x544c4648;  // "HFLT": house pair for extended filters
constexpr std::uint32_t kPlayAsCommanderMagic = 0x59414c50;  // "PLAY": AI on the former player's side
constexpr std::uint32_t kSmarterHarvestersMagic = 0x45435053;  // "SPCE": choose spice after unloading
constexpr std::uint32_t kRepairAirliftMagic = 0x5446494c;  // "LIFT": repair return flights enabled
constexpr std::uint32_t kWallLinesMagic = 0x4C4C4157;     // "WALL": "Wall placement: Line" of test build 4 (v44): read and dropped
constexpr std::uint32_t kOnSiteMagic = 0x45544953;        // "SITE": "Construction: On site" + the sites of every side
constexpr std::uint32_t kOnSiteVersion = 45;
constexpr std::uint32_t kPushInfantryMagic = 0x48535550;  // "PUSH": "Building placement: Push infantry" + pending placements
// "AI: Modern" 0.0.7 (ModernAiArmy: flank attacks, fallbacks, home defence, allied waves, raids, scaling), in the
// armies the rules tail already holds when the rule is on; older saves load these fields as their defaults.
constexpr std::uint32_t kModernAi007Version = 32;  // (v32: AI: Modern 0.0.7)
// Modern movement on large maps: ModernMotion::wpX / wpY are 16 bits; the modern tail keeps their low bytes, the large-map
// tail their high bytes (only on maps above 255 in Modern games: every other save is unchanged).
constexpr std::uint32_t kLargeModernVersion = 33;  // (v33: Modern movement corners above 255)


struct CountAr {
    std::size_t n = 0;
    std::uint32_t version = kSaveVersion;
    template <class... T> constexpr void operator()(T&...) { n += sizeof...(T); }
    template <class T, class F> constexpr void slots(std::vector<T>&, F) { ++n; }
    constexpr void poolLinks(std::vector<ObjectLink>&) { ++n; }
    constexpr void poolLinksTail(std::vector<ObjectLink>&) {}
    template <class T> constexpr void optionalTail(std::vector<T>&, bool = false) {}
    template <class T> constexpr void skip(T&) { ++n; }  // a member saved elsewhere (Unit::mm)
    constexpr bool presentTail(bool) { return false; }
    constexpr bool markedTail(std::uint32_t, bool) { return false; }
    template <class T> constexpr void local(T&) { ++n; }
    template <class T> constexpr void modernUnits(std::vector<T>&) {}
    template <class T> constexpr void bornTicks(T&) {}
};

struct OutAr {
    SaveWriter& w;
    std::uint32_t version = kSaveVersion;
    template <class... T> void operator()(T&... v) { (one(v), ...); }
    template <class T> void one(T& v);
    // Pool slot arrays: most slots hold their freed/default contents; one byte marks those.
    template <class T, class F> void slots(std::vector<T>& v, F makeDefault);
    // Side::links: the first kObjectsPerSide entries without a count (the layout of the former
    // fixed array, so a 1000-slot game saves exactly as before) ...
    void poolLinks(std::vector<ObjectLink>& v) {
        for (std::size_t i = 0; i < std::size_t(kObjectsPerSide); ++i) {
            ObjectLink l = i < v.size() ? v[i] : ObjectLink{};
            one(l);
        }
    }
    // ... and the entries of a grown pool (v8, at the end of the world section).
    void poolLinksTail(std::vector<ObjectLink>& v) {
        const std::size_t n = v.size() > std::size_t(kObjectsPerSide) ? v.size() - kObjectsPerSide : 0;
        w.u32(static_cast<std::uint32_t>(n));
        for (std::size_t i = 0; i < n; ++i) one(v[kObjectsPerSide + i]);
    }
    // A list at the very end of the world section that is written only when it is not empty, so
    // a game that never used it saves (and hashes) exactly as before (v9: attack-moves).
    template <class T> void optionalTail(std::vector<T>& v, bool force = false) {
        if (force || !v.empty()) one(v);
    }
    template <class T> void skip(T&) {}
    // v10: the Modern movement tail (only in Modern games, after the attack-moves which are then
    // always written): a marker, then per side the modern state of every live unit.
    bool presentTail(bool on) { return markedTail(kModernTailMagic, on); }
    // A section after the modern tail, present only when `on`: its marker, then its fields.
    bool markedTail(std::uint32_t magic, bool on) {
        if (on) w.u32(magic);
        return on;
    }
    // Per-peer presentation state kept in model structs (selection, flicker, the unit
    // response, the message queue): saved as usual, but the multiplayer sync hash
    // (worldSyncHash) writes its default instead, so peers that differ only there agree.
    bool sync = false;
    // A snapshot shares ordinary bytes with the canonical sync stream. Copy runs
    // of identical bytes and re-encode only local fields (or their compressed slot).
    SaveWriter* snapshot = nullptr;
    std::size_t copied = 0;
    bool differentLocal = false;
    void copyShared() {
        if (snapshot && copied < w.data().size())
            snapshot->bytes(w.data().data() + copied, w.data().size() - copied);
        copied = w.data().size();
    }
    template <class T> void local(T& v) {
        if (snapshot) {
            copyShared();
            OutAr raw{*snapshot};
            raw.one(v);
            T z{};
            one(z);
            copied = w.data().size();
            return;
        }
        if constexpr (std::is_arithmetic_v<T>) differentLocal |= v != T{};
        if (sync) {
            T z{};
            one(z);
        } else {
            one(v);
        }
    }
    void modernUnits(std::vector<Unit>& v);
    // v12, in the multiplayer tail: Unit::bornTick of every live unit, in the side's unit list order.
    void bornTicks(Side& s) {
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) one(s.units[std::size_t(i)].bornTick);
    }
};

struct InAr {
    SaveReader& r;
    std::uint32_t version = kSaveVersion;
    template <class... T> void operator()(T&... v) { (one(v), ...); }
    template <class T> void one(T& v);
    template <class T, class F> void slots(std::vector<T>& v, F makeDefault);
    void poolLinks(std::vector<ObjectLink>& v) {
        v.assign(std::size_t(kObjectsPerSide), ObjectLink{});
        for (auto& l : v) one(l);
    }
    void poolLinksTail(std::vector<ObjectLink>& v) {
        const std::uint32_t n = r.u32();
        if (n > std::uint32_t(kMaxObjectsUnlimited - kObjectsPerSide)) throw SaveError("save game: bad pool size");
        v.resize(std::size_t(kObjectsPerSide) + n);
        for (std::uint32_t i = 0; i < n; ++i) one(v[kObjectsPerSide + i]);
    }
    template <class T> void optionalTail(std::vector<T>& v, bool = false) {
        v.clear();
        if (!r.atEnd()) one(v);
    }
    // Loading into a world can reuse its slot storage. A field in an absent
    // tail must not retain this slot's previous value (e.g. a v26 unit's XP).
    template <class T> void skip(T& value) { value = T{}; }
    bool presentTail(bool) { return markedTail(kModernTailMagic, false); }
    // (Tails are optional and ordered: a different marker is the next tail's, not consumed.)
    bool markedTail(std::uint32_t magic, bool) {
        if (r.atEnd() || r.peekU32() != magic) return false;
        r.u32();
        return true;
    }
    template <class T> void local(T& v) { one(v); }
    void modernUnits(std::vector<Unit>& v);
    void bornTicks(Side& s) {
        // Runs inside io(), before load() validated the pools: check every step (and stop a cycle).
        const std::size_t n = std::min(s.units.size(), s.links.size());
        std::size_t steps = 0;
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
            if (i < 0 || std::size_t(i) >= n || ++steps > n) throw SaveError("save game: bad unit list");
            one(s.units[std::size_t(i)].bornTick);
        }
    }
};

}  // namespace

// Friend of World and PathFinder: the per-struct field lists.
struct SaveAccess {
    using MisEvent = World::MisEvent;
    using MisCondition = World::MisCondition;
    using Order = World::Order;
    using MpState = World::MpState;

    // Large maps: a tile coordinate kept in 16 bits whose stream form is the original byte (the high byte goes to the
    // large-map tail), so no save of a map up to 255 changes. One field for the field count.
    template <class Ar, std::size_t N> static constexpr void lowBytes(Ar& ar, std::array<std::uint16_t, N>& a) {
        std::array<std::uint8_t, N> lo{};
        for (std::size_t i = 0; i < N; ++i) lo[i] = static_cast<std::uint8_t>(a[i]);
        ar(lo);
        if constexpr (std::is_same_v<Ar, InAr>)
            for (std::size_t i = 0; i < N; ++i) a[i] = lo[i];
    }
    template <class Ar> static constexpr void lowByte(Ar& ar, std::uint16_t& v) {
        std::uint8_t lo = static_cast<std::uint8_t>(v);
        ar(lo);
        if constexpr (std::is_same_v<Ar, InAr>) v = lo;
    }
    template <class Ar> static constexpr void io(Ar& ar, Unit& u) {
        ar(u.alive, u.index, u.side, u.type, u.speed, u.health, u.flags, u.enemyIndex, u.state, u.oldState);
        ar.local(u.selected);
        ar(u.turnDelay, u.turretTurnDelay, u.reloadDelay);
        ar.local(u.flicker);
        ar(u.animFrame, u.animType, u.lying, u.animDelay,
           u.enemySide, u.smokeTimer, u.groupId, u.byte29, u.lastAttacked, u.lastFired, u.lastMoved, u.deadStateTimer,
           u.attackerSide, u.stealthTimer, u.attackerIndex, u.posX, u.posY, u.posZ, u.stepTargetX, u.stepTargetY,
           u.targetX, u.targetY, u.blockFromX, u.blockFromY, u.blockToX, u.blockToY, u.posStepsMax, u.posSteps,
           u.rememberX, u.rememberY, u.cellspotTo, u.cellspotFrom, u.facing, u.facingTurret, u.facingTurretTarget,
           u.refineryIndex, u.repairPadIndex);
        lowBytes(ar, u.routeX);
        lowBytes(ar, u.routeY);
        ar(u.routeSteps, u.routeMode, u.routeTotalSteps,
           u.routeRetryDelay, u.routeBlocked, u.byte2E, u.oldSide, u.tag);
        ar.local(u.prevSelected);
        ar.skip(u.bornTick);  // multiplayer tail (v12): bornTicks
        ar.skip(u.mm);  // Modern movement: the world section's modern tail (v10), only in Modern games
        ar.skip(u.promotionTick);  // transient, no replay of the cue on load
        ar.skip(u.experience);  // optional v27 tail
    }
    template <class Ar> static constexpr void io(Ar& ar, ModernMotion& m) {
        ar(m.heading, m.speed, m.lastX, m.lastY, m.goalX, m.goalY, m.goalTileX, m.goalTileY);
        lowBytes(ar, m.wpX);  // (high bytes: the large-map tail, v33)
        lowBytes(ar, m.wpY);
        ar(m.wpCount, m.wpIndex, m.stall, m.repath, m.flags);
    }
    template <class Ar> static constexpr void io(Ar& ar, Building& b) {
        ar(b.alive, b.index, b.side, b.type, b.posX, b.posY, b.attackTileX, b.attackTileY, b.tileX, b.tileY, b.maxX,
           b.maxY, b.wallFrame, b.facing, b.health, b.flags, b.enemyIndex, b.state);
        ar.local(b.selected);
        ar(b.turretTurnDelay, b.reloadDelay);
        ar.local(b.flicker);
        ar(b.deadTimer, b.enemySide, b.smokeTimer, b.buildupCounter, b.animCounter, b.lastAttacked, b.buildupTick,
           b.timeAdded, b.smokeBits, b.attackerSide, b.attackerIndex, b.tag);
        ar.local(b.prevSelected);
        ar(b.specialPurpose);
    }
    template <class Ar> static constexpr void io(Ar& ar, Bullet& b) {
        ar(b.alive, b.index, b.side, b.moveSteps, b.flags, b.speedX, b.speedY, b.speed, b.firerIndex, b.homingIndex,
           b.type, b.homingSide, b.byte1B, b.targetX, b.targetY, b.delay, b.posX, b.posY, b.posZ, b.fallSpeed,
           b.animFrame, b.dir, b.prevDir, b.tag);
        ar.skip(b.damageBonus);
        ar.skip(b.rangeBonus);
    }
    template <class Ar> static constexpr void io(Ar& ar, Explosion& e) {
        ar(e.alive, e.index, e.side, e.type, e.frame, e.delay, e.flags, e.unitIndex, e.posX, e.posY, e.posZ, e.driftX,
           e.driftY, e.tag);
    }
    template <class Ar> static constexpr void io(Ar& ar, ProductionSlot& q) {
        ar(q.type, q.progress, q.prevProgress, q.costAccum, q.paid, q.onHold, q.placing);
    }
    template <class Ar> static constexpr void io(Ar& ar, FactoryQueue& q) { ar(q.factory, q.head, q.runs); }
    template <class Ar> static constexpr void io(Ar& ar, AutoBuildEntry& e) { ar(e.type, e.remaining); }
    template <class Ar> static constexpr void io(Ar& ar, PickupEntry& p) {
        ar(p.x, p.y, p.destX, p.destY, p.priority, p.state, p.unitIndex, p.carryallIndex, p.waitTicks, p.origState);
    }
    template <class Ar> static constexpr void io(Ar& ar, Delivery& d) {
        ar(d.x, d.y, d.started, d.active, d.time, d.units, d.type, d.deployAction, d.tag, d.entryEdge);  // entryEdge: v5
        ar.skip(d.veteranDrop);
    }
    template <class Ar> static constexpr void io(Ar& ar, ObjectLink& l) { ar(l.next, l.prev, l.kind); }
    template <class Ar> static constexpr void io(Ar& ar, Crate& c) {
        lowByte(ar, c.x);
        lowByte(ar, c.y);
        ar(c.type, c.active, c.image, c.respawns, c.timer);
    }
    template <class Ar> static constexpr void io(Ar& ar, Particle& p) {
        ar(p.x, p.y, p.vx, p.vy, p.life, p.tile, p.tilePx, p.tilePy, p.active);
    }
    template <class Ar> static constexpr void io(Ar& ar, Cell& c) {
        ar(c.tile, c.flags, c.shroud, c.damage, c.buildingSide, c.buildingIndex);
    }
    template <class Ar> static constexpr void io(Ar& ar, MissionMessage& m) { ar(m.textId, m.tick); }
    template <class Ar> static constexpr void io(Ar& ar, AiState& a) {
        ar(a.raw);
        ar.skip(a.hi);  // the large-map tail
    }
    template <class Ar> static constexpr void io(Ar& ar, ExtVariable& v) { ar(v.value, v.oldValue, v.ticks); }
    template <class Ar> static constexpr void io(Ar& ar, ExtMission& x) {
        ar.skip(x.housePair);  // HFLT after the optional world sections
        ar(x.active, x.events, x.conditions, x.next, x.elseIndex, x.vars, x.tickRandom, x.backupTile, x.tileAtr,
           x.exitCount, x.breakCount, x.continueCount);
    }
    template <class Ar> static constexpr void io(Ar& ar, MisEvent& e) {
        ar(e.x, e.y, e.value, e.numConditions, e.type, e.amount, e.side, e.arg2, e.arg3, e.arg4, e.conditionIndex,
           e.conditionNot, e.data);
    }
    template <class Ar> static constexpr void io(Ar& ar, MisCondition& c) {
        ar(c.val2, c.val1, c.value, c.coordX, c.coordY, c.floatVal, c.side, c.type, c.arg1, c.arg2);
    }
    template <class Ar> static constexpr void io(Ar& ar, Order& o) {
        ar(o.kind, o.side, o.unitIndex, o.x, o.y, o.targetSide, o.targetIndex, o.payload);  // payload: v5
    }
    template <class Ar> static constexpr void io(Ar& ar, PathPoint& p) { ar(p.x, p.y); }
    template <class Ar> static constexpr void io(Ar& ar, CheatState& c) {
        ar(c.buildingOverride, c.unitOverride, c.deliveryBacklog, c.instantBuild, c.used, c.reinforcements,
           c.nextReinforcementId);  // reinforcements: v5
    }
    template <class Ar> static constexpr void io(Ar& ar, ScheduledReinforcement& r) {
        ar(r.id, r.side, r.due, r.ordered, r.x, r.y, r.edge, r.units);
    }
    template <class Ar> static constexpr void io(Ar& ar, RallyPoint& p) { ar(p.side, p.building, p.timeAdded, p.x, p.y); }
    template <class Ar> static constexpr void io(Ar& ar, RallyPending& p) { ar(p.side, p.unit, p.since, p.x, p.y); }
    template <class Ar> static constexpr void io(Ar& ar, AttackMove& m) {
        ar(m.side, m.unit, m.type, m.destX, m.destY, m.phase, m.leashX, m.leashY);
    }
    template <class Ar> static constexpr void io(Ar& ar, QueuedOrder& q) {
        ar(q.side, q.unit, q.type, q.kind, q.x, q.y, q.targetSide, q.targetIndex);
    }
    template <class Ar> static constexpr void io(Ar& ar, Random& r) {
        std::uint32_t seed = r.seed();
        ar(seed);
        r.reseed(seed);
    }
    template <class Ar> static void io(Ar& ar, PathFinder& p) {
        // Scratch buffers of FindPath, kept so a loaded game is bit-identical even where the
        // original reads entries left over from an earlier search.
        ar(p.a_.p, p.a_.cnt, p.a_.st, p.b_.p, p.b_.cnt, p.b_.st, p.exits_, p.nExits_);
    }

    template <class Ar> static constexpr void io(Ar& ar, Side& s) {
        ar(s.id, s.house, s.cash, s.spice, s.maxStorage, s.cashDrip, s.spiceDrip, s.techLevel, s.startingCredits,
           s.participates);
        ar.slots(s.units, [](int i) { Unit u; u.index = i; return u; });
        ar.slots(s.buildings, [](int i) { Building b; b.index = i; return b; });
        ar.slots(s.bullets, [](int i) { Bullet b; b.index = i; return b; });
        ar.slots(s.explosions, [](int i) { Explosion e; e.index = i; return e; });
        ar.poolLinks(s.links);  // entries past 1000: World io (v8)
        ar(s.firstUnit, s.lastUnit, s.firstBuilding, s.lastBuilding, s.firstBullet, s.lastBullet,
           s.firstExplosion, s.lastExplosion, s.freeList);
        ar(s.unitsBuilt, s.buildingsBuilt, s.unitsLost, s.buildingsLost, s.unitsKilled, s.buildingsKilled,
           s.harvesterCount, s.carryallCount, s.unitsBuiltPerType, s.unitsExistPerType, s.unitsLostPerType,
           s.buildingsBuiltPerType, s.buildingsExistPerGroup, s.primaryBuilding);
        ar(s.powerOutput, s.powerDemand, s.powerPercent, s.powerPercentPrev, s.spiceHarvested);
        ar(s.buildable, s.upgrades, s.buildingIcons, s.unitIcons, s.prevBuildingIcons, s.prevUnitIcons, s.baseMinX,
           s.baseMinY, s.baseMaxX, s.baseMaxY);
        ar(s.buildingQueue, s.unitQueue, s.upgradeQueue, s.pickup, s.pickupCount, s.carryallsAlive, s.deliveries,
           s.autoQueue);
        ar(s.starportTypes, s.starportPrice, s.starportStock, s.starportOrdered, s.starportPriceTimer,
           s.starportStockTimer, s.starportSpent, s.starportPurchasePending, s.starportFrigateBusy, s.frigateSpeech,
           s.starportInitialised);
    }

    // World: everything except the static Rules pointers, defaultVars_ (constant) and the
    // presentation outputs (sound, shot, transfer and worm meal logs, cleared on load).
    template <class Ar> static void io(Ar& ar, World& w) {
        ar(w.width_, w.height_, w.cells_, w.sides_, w.diplomacy_, w.gameTicks_, w.rng_, w.mySide_, w.orders_,
           w.pathFinder_);
        ar(w.screenShakes_);
        ar.local(w.unitResponseType_);
        ar.local(w.unitResponseKind_);
        ar(w.difficulty, w.lowMoneyWarned_, w.radarOnline_, w.lowPowerWarned_, w.silosWarned_);
        ar(w.revealCounter_, w.screenShakeOffset_);
        ar(w.events_, w.conditions_);
        ar.local(w.messages_);
        ar(w.timerValue_, w.win_, w.lose_, w.gameOver_, w.endHandled_,
           w.buildingsExist_, w.unitsExist_, w.persideFlags_, w.defeatOrder_, w.defeatCount_, w.skirmish);
        ar(w.ai_, w.spawnLocations_, w.spawnUsed_, w.crates_);
        ar.slots(w.particles_, [](int) { return Particle{}; });
        ar(w.particleCount_, w.numCratesAllowed_, w.playerColors_);
        ar(w.cheats_);
        ar(w.ext_);  // v4
        ar(w.rallyPointsEnabled, w.rallyPoints_, w.rallyPending_);  // v5
        ar(w.scriptSide_, w.playAsHostiles_);                        // v6
        if (ar.version >= 8) {
            ar(w.unlimitedObjects_);
            for (Side& s : w.sides_) ar.poolLinksTail(s.links);
        } else {
            w.unlimitedObjects_ = false;  // older saves: the original 1000-slot pools
        }
        const bool pending = std::any_of(w.construction_.begin(), w.construction_.end(),
                                         [](const auto& queue) { return !queue.empty(); });
        // (Always written when a later tail follows, so the reader knows where it ends.)
        if (ar.version >= 9) ar.optionalTail(w.attackMoves_, w.modernMovement_ || w.mp_.active || w.starportRetry_ || w.buildTopRow_ || w.modernAi_ || w.wallRepair_ || w.starportOrderLimit_ != 6 || w.ignoreLastHarvesters_ || w.wormsEatThumpers_ || w.freeHarvester_ || w.infantryTurns_ || w.veterancy_ || w.factoryQueues_ || w.noBuildingDecay_ || w.fireOnTheMove_ || pending || w.hasSideDifficulties() || w.houseSwapped_ != 0 || !w.orderQueue_.empty() ||
                                                    (ar.version >= kRules007Version && (w.noMpOnlyUnits_ || w.idleHarvesters_ || w.buildSpeedPercent_ != 100)) ||
                                                    (ar.version >= kPushInfantrySaveVersion && w.pushInfantry_) ||
                                                    (ar.version >= kRules008SaveVersion && w.repairAirlift_) ||
                                                    (ar.version >= kRules008SaveVersion && w.smarterHarvesters_) ||
                                                    (ar.version >= kRules008SaveVersion && w.imperialGuardType() >= 0) ||
                                                    (ar.version >= kRules008SaveVersion && w.playAsCommander_) ||
                                                    (ar.version >= kOnSiteVersion && w.onSite_));  // absent when empty (Original)
        else w.attackMoves_.clear();
        // v10: Modern movement (not original): present only in Modern games, so an Original
        // game saves and hashes exactly as before.
        w.modernMovement_ = ar.version >= 10 && ar.presentTail(w.modernMovement_);
        if (w.modernMovement_)
            for (Side& s : w.sides_) ar.modernUnits(s.units);
        // v11: several human sides (docs/multiplayer.md): present only in multiplayer games.
        w.mp_.active = ar.version >= 11 && ar.markedTail(kMpTailMagic, w.mp_.active);
        if (w.mp_.active) {
            ar(w.mp_);
            w.mp_.active = true;
            // v12: the units' birth ticks (the players' own control groups follow units, not slots). Single-player
            // saves leave them out (nothing there reads them), so their world section is the same as version 11's.
            if (ar.version >= 12)
                for (Side& s : w.sides_) ar.bornTicks(s);
        } else {
            w.mp_ = World::MpState{};
        }
        // v13: the optional per-game rules (starport retry, top-row building): a marker and a bit mask, only
        // when one is on, so a game with both off saves and hashes exactly as before.
        // v15: "AI: Modern" (bit 4) and then its armies (World::modernArmies_), only when it is on.
        // v20: "Wall repair" (bit 8).
        // v21: "Starport order limit" (bit 16, then the limit as a byte: 10 / 15 / 20 / 0 = Unlimited), only when not 6.
        // v22: "Last enemy units: Ignore harvesters" (bit 32), only when it is on.
        // v23: "Worms eat thumpers" (bit 64), only when it is on.
        // v24: "Free harvester when none left" (bit 128, then the per-side wait ticks), only when it is on.
        std::uint8_t ruleBits = (w.starportRetry_ ? 1 : 0) | (w.buildTopRow_ ? 2 : 0) | (w.modernAi_ ? 4 : 0) | (w.wallRepair_ ? 8 : 0) |
                                (w.starportOrderLimit_ != 6 ? 16 : 0) | (w.ignoreLastHarvesters_ ? 32 : 0) | (w.wormsEatThumpers_ ? 64 : 0) |
                                (w.freeHarvester_ ? 128 : 0);
        if (ar.version >= 13 && ar.markedTail(kRulesTailMagic, ruleBits != 0)) ar(ruleBits);
        else ruleBits = 0;
        w.starportRetry_ = (ruleBits & 1) != 0;
        w.buildTopRow_ = (ruleBits & 2) != 0;
        w.modernAi_ = ar.version >= 15 && (ruleBits & 4) != 0;
        w.wallRepair_ = ar.version >= 20 && (ruleBits & 8) != 0;
        w.ignoreLastHarvesters_ = ar.version >= 22 && (ruleBits & 32) != 0;
        w.wormsEatThumpers_ = ar.version >= 23 && (ruleBits & 64) != 0;
        w.freeHarvester_ = ar.version >= 24 && (ruleBits & 128) != 0;
        if (ar.version >= 21 && (ruleBits & 16)) {
            auto limit = static_cast<std::uint8_t>(w.starportOrderLimit_);
            ar(limit);
            w.starportOrderLimit_ = World::validStarportLimit(limit);
        } else {
            w.starportOrderLimit_ = 6;
        }
        if (w.modernAi_) ar(w.modernArmies_);
        else if constexpr (std::is_same_v<Ar, InAr>) w.modernArmies_ = {};
        if (w.freeHarvester_) ar(w.freeHarvesterSince_);
        else w.freeHarvesterSince_.fill(0);
        // v17: the computer players' own difficulty levels (team skirmish lobbies), only when a side has one, so
        // every game with the one lobby-wide difficulty saves and hashes exactly as before.
        if (ar.version >= 17 && ar.markedTail(kDifficultyTailMagic, w.hasSideDifficulties())) ar(w.sideDifficulty_);
        else w.sideDifficulty_.fill(-1);
        // v19: "Your house" (not original): the sides whose house changed at the start, only when there are any, so
        // every game with the mission's own houses saves and hashes exactly as before (the houses are in Side).
        if (ar.version >= 19 && ar.markedTail(kYourHouseTailMagic, w.houseSwapped_ != 0)) ar(w.houseSwapped_);
        else w.houseSwapped_ = 0;
        // v26: no per-unit data. Keep the world byte-identical with the rule off.
        w.infantryTurns_ = ar.version >= 26 && ar.markedTail(kInfantryTurnsMagic, w.infantryTurns_);
        // The unit slots are already decoded. Iterate by slot, independent of
        // draw order and without walking object links before validation.
        w.veterancy_ = ar.version >= 27 && ar.markedTail(kVeterancyMagic, w.veterancy_);
        if (w.veterancy_) {
            for (auto& side : w.sides_) {
                for (auto& u : side.units)
                    if (u.alive) ar(u.experience);
                for (auto& b : side.bullets)
                    if (b.alive) ar(b.damageBonus, b.rangeBonus);
                for (auto& d : side.deliveries)
                    if (d.active) ar(d.veteranDrop);
            }
        }
        // Optional data remains absent when unused, including empty
        // vectors, so the legacy simulation hash is unchanged.
        w.factoryQueues_ = ar.version >= 28 && ar.markedTail(kFactoryQueuesMagic, w.factoryQueues_);
        if (w.factoryQueues_) ar(w.factoryLines_);
        else if constexpr (std::is_same_v<Ar, InAr>)
            for (auto& lines : w.factoryLines_) lines.clear();
        if (ar.version >= 28 && ar.markedTail(kConstructionMagic, pending)) ar(w.construction_);
        else if constexpr (std::is_same_v<Ar, InAr>)
            for (auto& queue : w.construction_) queue.clear();
        // Slon rules tail (not original; see kSlonRulesVersion): a marker and a bit mask (1 "Building decay: Off",
        // 2 "Firing on the move: On"), only when one is on, so a game with both Original saves and hashes as before.
        std::uint8_t slonBits = (w.noBuildingDecay_ ? 1 : 0) | (w.fireOnTheMove_ ? 2 : 0);
        if (ar.version >= kSlonRulesVersion && ar.markedTail(kSlonRulesMagic, slonBits != 0)) ar(slonBits);
        else slonBits = 0;
        w.noBuildingDecay_ = (slonBits & 1) != 0;
        w.fireOnTheMove_ = (slonBits & 2) != 0;
        // Shift-queued orders (see kOrderQueueMagic): only when a unit has a list.
        if (ar.version >= kOrderQueueVersion && ar.markedTail(kOrderQueueMagic, !w.orderQueue_.empty())) ar(w.orderQueue_);
        else if constexpr (std::is_same_v<Ar, InAr>) w.orderQueue_.clear();
        // 0.0.7 rules tail (not original; see kRules007Version): a marker, a bit mask (1 "Multiplayer-only units: Off",
        // 2 "Idle harvesters: Back to work"), the "Build speed" index into mp_rules::kBuildSpeeds and, with the idle
        // harvester rule, its wait list. Only when one of them is not Original: those games save and hash as before.
        std::uint8_t r007Bits = (w.noMpOnlyUnits_ ? 1 : 0) | (w.idleHarvesters_ ? 2 : 0);
        auto speedIndex = static_cast<std::uint8_t>((mp_rules::withBuildSpeed(0, w.buildSpeedPercent_) & mp_rules::kBuildSpeedMask) >>
                                                    mp_rules::kBuildSpeedShift);
        if (ar.version >= kRules007Version && ar.markedTail(kRules007Magic, r007Bits != 0 || speedIndex != 0)) {
            ar(r007Bits, speedIndex);
            if (r007Bits & 2) ar(w.idleHarvesterSince_);
            else w.idleHarvesterSince_.clear();
        } else {
            r007Bits = 0;
            speedIndex = 0;
            w.idleHarvesterSince_.clear();
        }
        w.noMpOnlyUnits_ = (r007Bits & 1) != 0;
        w.idleHarvesters_ = (r007Bits & 2) != 0;
        w.buildSpeedPercent_ = mp_rules::kBuildSpeeds[speedIndex & 3];
        // "6 per starport" is a value of the v21 starport limit byte that only this version knows.
        if (ar.version < kRules007Version && w.starportOrderLimit_ == World::kStarportPerStarport) w.starportOrderLimit_ = 6;
        // Large maps (docs/large-maps.md): the high bytes of the tile coordinates kept in 16 bits (routes, crates) and
        // of the CAI block's coordinates, only on maps above 255, so every save of a map up to 255 stays as it was.
        const bool large = w.coords().large();
        if (ar.version >= kLargeMapVersion && ar.markedTail(kLargeMapMagic, large)) {
            for (auto& side : w.sides_)
                for (auto& u : side.units)
                    if (u.alive) {
                        std::array<std::uint8_t, kRouteLength> hx{}, hy{};
                        for (std::size_t i = 0; i < kRouteLength; ++i) {
                            hx[i] = static_cast<std::uint8_t>(u.routeX[i] >> 8);
                            hy[i] = static_cast<std::uint8_t>(u.routeY[i] >> 8);
                        }
                        ar(hx, hy);
                        if constexpr (std::is_same_v<Ar, InAr>)
                            for (std::size_t i = 0; i < kRouteLength; ++i) {
                                u.routeX[i] = static_cast<std::uint16_t>((u.routeX[i] & 0xff) | (hx[i] << 8));
                                u.routeY[i] = static_cast<std::uint16_t>((u.routeY[i] & 0xff) | (hy[i] << 8));
                            }
                    }
            for (auto& c : w.crates_) {
                std::uint8_t hx = static_cast<std::uint8_t>(c.x >> 8), hy = static_cast<std::uint8_t>(c.y >> 8);
                ar(hx, hy);
                if constexpr (std::is_same_v<Ar, InAr>) {
                    c.x = static_cast<std::uint16_t>((c.x & 0xff) | (hx << 8));
                    c.y = static_cast<std::uint16_t>((c.y & 0xff) | (hy << 8));
                }
            }
            for (auto& a : w.ai_) ar(a.hi);
            // v33: the high bytes of the Modern movement corners (ModernMotion::wpX / wpY), in Modern games.
            if (ar.version >= kLargeModernVersion && w.modernMovement_)
                for (auto& side : w.sides_)
                    for (auto& u : side.units)
                        if (u.alive) {
                            std::array<std::uint8_t, kModernWaypoints> hx{}, hy{};
                            for (std::size_t i = 0; i < kModernWaypoints; ++i) {
                                hx[i] = static_cast<std::uint8_t>(u.mm.wpX[i] >> 8);
                                hy[i] = static_cast<std::uint8_t>(u.mm.wpY[i] >> 8);
                            }
                            ar(hx, hy);
                            if constexpr (std::is_same_v<Ar, InAr>)
                                for (std::size_t i = 0; i < kModernWaypoints; ++i) {
                                    u.mm.wpX[i] = static_cast<std::uint16_t>((u.mm.wpX[i] & 0xff) | (hx[i] << 8));
                                    u.mm.wpY[i] = static_cast<std::uint16_t>((u.mm.wpY[i] & 0xff) | (hy[i] << 8));
                                }
                        }
        } else if constexpr (std::is_same_v<Ar, InAr>) {
            for (auto& a : w.ai_) a.hi.fill(0);
        }
        // "Building placement: Push infantry" (not original; GitHub #90): a marker, then each side's pending placement,
        // only when the rule is on (kPushInfantrySaveVersion), so a game with it off saves and hashes as before. (The
        // rule is only assigned when reading: a build below that version must not switch it off by saving.)
        const bool push = ar.version >= kPushInfantrySaveVersion && ar.markedTail(kPushInfantryMagic, w.pushInfantry_);
        if (push) ar(w.pendingPlacement_);
        if constexpr (std::is_same_v<Ar, InAr>) {
            w.pushInfantry_ = push;
            if (!push) w.pendingPlacement_ = {};
        }
        // LIFT: the queue already saves the route, passenger and return state. No tail with the rule off.
        const bool lift = ar.version >= kRules008SaveVersion && ar.markedTail(kRepairAirliftMagic, w.repairAirlift_);
        if constexpr (std::is_same_v<Ar, InAr>) w.repairAirlift_ = lift;
        // The assignments themselves already live in the unit and pickup records.
        const bool smart = ar.version >= kRules008SaveVersion &&
                           ar.markedTail(kSmarterHarvestersMagic, w.smarterHarvesters_);
        if constexpr (std::is_same_v<Ar, InAr>) w.smarterHarvesters_ = smart;
        // The global Modern rule already saves all armies. Otherwise
        // write only the mission commander's army, leaving old saves alone.
        const bool commander = ar.version >= kRules008SaveVersion &&
                               ar.markedTail(kPlayAsCommanderMagic, w.playAsCommander_);
        if constexpr (std::is_same_v<Ar, InAr>) w.playAsCommander_ = commander;
        if (commander && !w.modernAi_) ar(w.modernArmies_[w.scriptSide_ & 7]);
        // A mask of changed sides (HUSE) cannot tell which house the
        // player used to have when the other house never had a side.
        if (ar.version >= kRules008SaveVersion && ar.markedTail(kHouseFiltersMagic, w.ext_.housePair != 0))
            ar(w.ext_.housePair);
        else if constexpr (std::is_same_v<Ar, InAr>)
            w.ext_.housePair = 0;
        const bool plans = w.allyPlans_ != decltype(w.allyPlans_){};
        if (ar.version >= kRules008SaveVersion && ar.markedTail(kAllyOrdersMagic, plans))
            ar(w.allyPlans_);
        else if constexpr (std::is_same_v<Ar, InAr>)
            w.allyPlans_ = {};
        const bool guard = ar.version >= kRules008SaveVersion &&
                           ar.markedTail(kImperialGuardMagic, w.imperialGuardType() >= 0);
        if constexpr (std::is_same_v<Ar, InAr>) {
            if (guard != (w.imperialGuardType() >= 0)) {
                // A raw state can be restored without the solo file's opponent hint.
                if (!w.skirmish) throw SaveError("Imperial roster unavailable");
                w.configureImperialRoster(guard);
                if (guard && w.imperialGuardType() < 0) throw SaveError("Imperial Guard unavailable");
            }
        }
        // WALL: only in saves of 0.0.8's test build 4 ("Wall placement: Line", since removed). Planned cells had cost nothing
        // yet, so they are simply dropped.
        if constexpr (std::is_same_v<Ar, InAr>) {
            if (ar.version == 44 && ar.markedTail(kWallLinesMagic, false)) {
                std::vector<OldWallLine> dropped;
                ar(dropped);
            }
        }
        // SITE: the rule and the sites, only when the rule is on.
        const bool onSite = ar.version >= kOnSiteVersion && ar.markedTail(kOnSiteMagic, w.onSite_);
        if constexpr (std::is_same_v<Ar, InAr>) {
            w.onSite_ = onSite;
            for (auto& list : w.sites_) list.clear();
        }
        if (onSite) ar(w.sites_);
    }
    template <class Ar> static constexpr void io(Ar& ar, AllyPlan& p) {
        ar(p.task, p.by, p.x, p.y, p.group, p.leader, p.since, p.training, p.trainFor, p.remaining, p.trainSince, p.lastAid, p.aidSent, p.recalled);
        if constexpr (std::is_same_v<Ar, InAr>) {
            if (p.task < AllyCommand::None || p.task > AllyCommand::Retreat || p.group < -1 || p.group == 0 || p.group >= 32 ||
                p.by < -1 || p.by >= kMaxSides || p.trainFor < -1 || p.trainFor >= kMaxSides ||
                (p.training != AllyCommand::None && p.training != AllyCommand::Tanks && p.training != AllyCommand::AntiAir) ||
                p.remaining < 0 || p.remaining > 3 || p.x < 0 || p.x > 0xffff || p.y < 0 || p.y > 0xffff ||
                p.leader < 0 || p.leader > kNoIndex)
                throw SaveError("Invalid ally plan");
        }
    }
    template <class Ar> static constexpr void io(Ar& ar, World::PendingPlacement& p) { ar(p.type, p.x, p.y, p.since); }
    struct OldWallLine {  // (v44, test build 4)
        std::int32_t side = 0, type = -1, x = 0, y = 0, dx = 0, dy = 0, left = 0;
        std::uint32_t progress = 0, waited = 0;
    };
    template <class Ar> static constexpr void io(Ar& ar, OldWallLine& l) {
        ar(l.side, l.type, l.x, l.y, l.dx, l.dy, l.left, l.progress, l.waited);
    }
    template <class Ar> static constexpr void io(Ar& ar, World::Site& l) {
        ar(l.type, l.x, l.y, l.building, l.line, l.waited, l.slot);
    }
    template <class Ar> static constexpr void io(Ar& ar, ModernAiArmy& a) {
        ar(a.phase, a.group, a.targetSide, a.targetX, a.targetY, a.stageX, a.stageY, a.rallyX, a.rallyY, a.leg, a.legs, a.legsToStage, a.phaseTick,
           a.legTick, a.peak, a.peakTick, a.launched, a.arrived, a.waves, a.ignoreHarvesters);
        if (ar.version >= 16) ar(a.wpX, a.wpY, a.stageTick);  // v16: two-step march + threat avoidance
        // 0.0.7: flank attacks, growing / committed waves, home defence, allied waves, raids, "AI: Scale to player".
        if (ar.version >= kModernAi007Version)
            ar(a.fallbacks, a.committed, a.flanks, a.flankDone, a.stageReady, a.scaleToPlayer, a.ready, a.launchTick,
               a.resumePhase, a.defendTick, a.raidGroup, a.raidTick, a.flankWaves, a.defences, a.flank);
    }
    template <class Ar> static constexpr void io(Ar& ar, ModernAiArmy::Flank& f) {
        ar(f.group, f.stageX, f.stageY, f.wpX, f.wpY, f.legTick);
    }
    template <class Ar> static constexpr void io(Ar& ar, World::MpState& m) {
        ar(m.active, m.humans, m.shroud, m.lowMoneyWarned, m.radarOnline, m.outcome, m.endHandled, m.rules, m.coopPartner);
    }

    static void save(const World& cw, SaveWriter& out, bool sync = false, SaveWriter* snapshot = nullptr) {
        World& w = const_cast<World&>(cw);  // OutAr only reads
        OutAr ar{out};
        ar.sync = sync;
        ar.snapshot = snapshot;
        io(ar, w);
        if (snapshot) ar.copyShared();
    }
    // Every index a loaded game follows without a check (object lists, slot references, template types, sides):
    // a corrupt or crafted save / replay / .d2kmp is refused here instead of reaching memory outside the pools.
    static void validateObjects(const World& w) {
        auto fail = [](const char* what) { throw SaveError(std::string("save game: bad ") + what); };
        const auto& T = *w.rules_.templates;
        const int nExpl = static_cast<int>(T.explosions.size());
        auto poolOf = [&](int side) -> std::size_t {
            return side >= 0 && side < kMaxSides ? w.sides_[std::size_t(side)].links.size() : 0;
        };
        // A slot reference into `side`'s pool (the game masks these sides with & 7): kNoIndex (none) or a slot that exists.
        auto refOk = [&](int index, int side) { return index == kNoIndex || (index >= 0 && std::size_t(index) < poolOf(side & 7)); };
        auto sideOk = [](int side) { return side >= 0 && side < kMaxSides; };
        if (!sideOk(w.mySide_) || w.scriptSide_ < -1 || w.scriptSide_ >= kMaxSides) fail("player side");
        if (w.playAsCommander_ && (w.mp_.active || !w.playAs() || w.mySide_ == w.scriptSide_)) fail("Play as commander");
        if (w.ext_.housePair && (!w.ext_.active || !w.houseSwapped_ || std::popcount(w.ext_.housePair) != 2))
            fail("extended house filters");
        for (std::size_t si = 0; si < w.sides_.size(); ++si) {
            const Side& s = w.sides_[si];
            const std::size_t n = s.links.size();
            auto idx = [n](int i) { return i == -1 || (i >= 0 && std::size_t(i) < n); };
            for (const ObjectLink& l : s.links)
                if (!idx(l.next) || !idx(l.prev)) fail("object link");
            const std::pair<int, int> lists[] = {{s.firstUnit, s.lastUnit},
                                                 {s.firstBuilding, s.lastBuilding},
                                                 {s.firstBullet, s.lastBullet},
                                                 {s.firstExplosion, s.lastExplosion}};
            for (const auto& [first, last] : lists) {
                if (!idx(first) || !idx(last)) fail("object list");
                std::size_t steps = 0;
                for (int i = first; i != -1; i = s.links[std::size_t(i)].next)
                    if (++steps > n) fail("object list (cycle)");
            }
            for (int p : s.primaryBuilding)
                if (!refOk(p, int(si))) fail("primary building");
            for (std::size_t i = 0; i < n; ++i) {
                const Unit& u = s.units[i];
                if (u.alive) {
                    if (u.type < 0 || u.type >= formats::kMaxUnitTypes || !sideOk(u.side)) fail("unit");
                    if (u.experience > std::uint64_t(UINT32_MAX) * veterancy::kCostsPerRank * veterancy::kRanks)
                        fail("unit experience");
                    if (!refOk(u.enemyIndex, u.enemySide) || !refOk(u.attackerIndex, u.attackerSide) ||
                        !refOk(u.refineryIndex, u.side) || !refOk(u.repairPadIndex, u.side))
                        fail("unit reference");
                    if (u.cellspotFrom < 0 || u.cellspotFrom > 4 || u.cellspotTo < 0 || u.cellspotTo > 4) fail("unit sub-cell");
                }
                const Building& b = s.buildings[i];
                if (b.alive) {
                    if (b.type < 0 || b.type >= formats::kMaxBuildingTypes || !sideOk(b.side)) fail("building");
                    if (!refOk(b.enemyIndex, b.enemySide) || !refOk(b.attackerIndex, b.attackerSide)) fail("building reference");
                }
                const Bullet& bu = s.bullets[i];
                if (bu.alive && (bu.damageBonus > 100 || bu.rangeBonus > 100)) fail("projectile bonuses");
                if (bu.alive && (bu.type < 0 || bu.type >= formats::kMaxWeapons || !sideOk(bu.side) || !refOk(bu.firerIndex, bu.side) ||
                                 (bu.homingSide != -1 && !refOk(bu.homingIndex, bu.homingSide))))
                    fail("bullet");
                const Explosion& e = s.explosions[i];
                if (e.alive && (e.type < 0 || e.type >= nExpl || !sideOk(e.side) || !refOk(e.unitIndex, e.side))) fail("explosion");
            }
        }
    }

    static void load(World& w, SaveReader& in, std::uint32_t version) {
        const int width = w.width_, height = w.height_;
        InAr ar{in, version};
        io(ar, w);
        if (w.width_ != width || w.height_ != height || w.cells_.size() != std::size_t(width) * height)
            throw SaveError("save game map size does not match the loaded map");
        for (Side& s : w.sides_) {
            const std::size_t n = s.links.size();
            if (s.units.size() != n || s.buildings.size() != n || s.bullets.size() != n || s.explosions.size() != n ||
                (n > std::size_t(kObjectsPerSide) && !w.unlimitedObjects_))
                throw SaveError("save game: inconsistent object pool");
            for (int i : s.freeList)
                if (i < 0 || std::size_t(i) >= n) throw SaveError("save game: bad free slot");
        }
        if (w.mp_.active && w.veterancy_ != ((w.mp_.rules & mp_rules::kVeterancy) != 0))
            throw SaveError("save game: inconsistent veterancy rule");
        validateObjects(w);
        for (int s = 0; s < kMaxSides; ++s) {
            const AllyPlan& p = w.allyPlans_[s];
            if (p == AllyPlan{}) continue;
            const auto& army = w.modernArmies_[s];
            if (!w.inBounds(p.x, p.y) || (p.task != AllyCommand::None && p.by < 0) ||
                (p.recalled && p.task != AllyCommand::Retreat) ||
                (p.training != AllyCommand::None && (p.remaining < 1 || p.trainFor < 0)) ||
                (p.leader != kNoIndex && (p.by < 0 || std::size_t(p.leader) >= w.sides_[p.by].units.size())))
                throw SaveError("save game: invalid ally request");
            // Releasing a detachment must never free another formation.
            if (p.group < 0) continue;
            if (p.group == army.group || p.group == army.raidGroup || p.group == w.ai_[s].b(AiState::kNewUnitsGroup) ||
                p.group == w.ai_[s].b(AiState::kDefendGroup))
                throw SaveError("save game: conflicting ally group");
            for (const auto& f : army.flank)
                if (p.group == f.group) throw SaveError("save game: conflicting ally group");
        }
        if (w.mp_.active && w.factoryQueues_ != ((w.mp_.rules & mp_rules::kFactoryQueues) != 0))
            throw SaveError("save game: inconsistent factory queue rule");
        for (std::size_t side = 0; side < w.construction_.size(); ++side) {
            const auto& queue = w.construction_[side];
            if (queue.empty()) continue;
            const bool active = w.sides_[side].buildingQueue.type >= 0;
            if (queue.size() + active > kAutoMaxCount || (w.mp_.active && !(w.mp_.rules & mp_rules::kExtendedQueue)))
                throw SaveError("save game: invalid construction queue");
            for (auto type : queue)
                if (type >= w.rules_.templates->bin.buildingCount)
                    throw SaveError("save game: invalid queued building");
        }
        // Sites: the list and the unfinished buildings belong together, one at most per side.
        for (std::size_t side = 0; side < w.sites_.size(); ++side) {
            const Side& sd = w.sides_[side];
            int standing = 0, listed = 0;
            for (int i = sd.firstBuilding; i != -1; i = sd.nextObject(i))
                standing += isSite(sd.buildings[std::size_t(i)]) && sd.buildings[std::size_t(i)].state != 17;
            if (w.sites_[side].size() > World::kMaxSites) throw SaveError("save game: too many sites");
            for (const World::Site& l : w.sites_[side]) {
                if (l.type < 0 || l.type >= w.rules_.templates->bin.buildingCount || !w.inBounds(l.x, l.y) || l.line < 0 ||
                    l.slot.progress >= kBuildDone || l.slot.paid < 0)
                    throw SaveError("save game: bad site");
                if (l.building == kNoIndex) continue;
                if (l.building < 0 || l.building >= sd.poolSize() || sd.links[std::size_t(l.building)].kind != SlotKind::Building ||
                    !isSite(sd.buildings[std::size_t(l.building)]) || sd.buildings[std::size_t(l.building)].type != l.type)
                    throw SaveError("save game: bad site");
                listed += sd.buildings[std::size_t(l.building)].state != 17;
            }
            if (standing != listed || listed > 1) throw SaveError("save game: a site without its entry");
        }
        auto validateRuns = [&](int side, int factory, const std::vector<AutoBuildEntry>& runs) {
            std::array<int, formats::kMaxUnitTypes> count{};
            std::array<bool, 256> serving{};
            for (const auto& e : runs) {
                if (e.type < 0 || e.type >= formats::kMaxUnitTypes ||
                    (factory != kNoIndex && !w.canProduceAt(side, e.type, factory)) ||
                    (!e.repeating() && (e.remaining <= 0 || e.remaining > kAutoMaxCount)))
                    throw SaveError("save game: invalid factory order");
                auto& n = count[e.type];
                if (n == kAutoInfinite || (e.remaining == kAutoInfinite && n))
                    throw SaveError("save game: incompatible factory orders");
                n += e.remaining == kAutoInfinite ? kAutoInfinite : e.repeating() ? 1 : e.remaining;
                if (n > kAutoMaxCount) throw SaveError("save game: invalid factory count");
                if (e.remaining == kAutoServing) {
                    // A shared queue may have one current turn in each group.
                    // A unit can have left on the last tick before the save.
                    const auto group = factory == kNoIndex
                        ? static_cast<std::uint8_t>(w.rules_.templates->bin.units[e.type].prereq1BuildingGroup) : 0;
                    if (serving[group]) throw SaveError("save game: duplicate factory turn");
                    serving[group] = true;
                }
            }
        };
        for (int side = 0; side < kMaxSides; ++side)
            validateRuns(side, kNoIndex, w.sides_[side].autoQueue);
        if (w.factoryQueues_) {
            for (int side = 0; side < kMaxSides; ++side) {
                int last = -1;
                for (const auto& line : w.factoryLines_[side]) {
                    if (line.factory <= last || !w.productionBuilding(side, line.factory))
                        throw SaveError("save game: invalid factory queue owner");
                    last = line.factory;
                    const auto& q = line.head;
                    if (q.type < -1 || (q.type >= 0 && !w.canProduceAt(side, q.type, last)) ||
                        q.progress > kBuildDone || q.paid < 0 || !std::isfinite(q.costAccum))
                        throw SaveError("save game: invalid unit on factory floor");
                    validateRuns(side, last, line.runs);
                }
            }
        }
        for (Side& s : w.sides_)
            // Unlimited: the capacity a new game reserves, so growing never moves an object.
            if (w.unlimitedObjects_) s.reservePool(kMaxObjectsUnlimited);
        w.sounds_.clear();
        w.uiSounds_.clear();
        w.shots_.clear();
        w.wormMeals_.clear();
        w.battleEvents_ = {};
        w.transfers_.clear();
    }
};

namespace {

template <class T> void OutAr::one(T& v) {
    if constexpr (std::is_same_v<T, bool>) {
        w.u8(v ? 1 : 0);
    } else if constexpr (std::is_enum_v<T>) {
        auto u = static_cast<std::underlying_type_t<T>>(v);
        one(u);
    } else if constexpr (std::is_same_v<T, float>) {
        w.f32(v);
    } else if constexpr (std::is_integral_v<T>) {
        using U = std::make_unsigned_t<T>;
        const U u = static_cast<U>(v);
        if constexpr (sizeof(T) == 1) w.u8(static_cast<std::uint8_t>(u));
        else if constexpr (sizeof(T) == 2) w.u16(static_cast<std::uint16_t>(u));
        else if constexpr (sizeof(T) == 4) w.u32(static_cast<std::uint32_t>(u));
        else if constexpr (sizeof(T) == 8) w.u64(static_cast<std::uint64_t>(u));
        else {
            const auto wide = static_cast<std::uint64_t>(u);
            for (std::size_t i = 0; i < sizeof(T); ++i) w.u8(static_cast<std::uint8_t>(wide >> (8 * i)));
        }
    } else if constexpr (IsStdArray<T>::value) {
        if constexpr (std::is_same_v<typename T::value_type, std::uint8_t>) w.bytes(v.data(), v.size());
        else for (auto& e : v) one(e);
    } else if constexpr (IsStdVector<T>::value) {
        w.u32(static_cast<std::uint32_t>(v.size()));
        for (auto& e : v) one(e);
    } else {
        SaveAccess::io(*this, v);
    }
}

template <class T, class F> void OutAr::slots(std::vector<T>& v, F makeDefault) {
    w.u32(static_cast<std::uint32_t>(v.size()));
    SaveWriter a, b;
    OutAr oa{a}, ob{b};
    oa.sync = ob.sync = sync;
    for (std::size_t i = 0; i < v.size(); ++i) {
        a.data().clear();
        b.data().clear();
        T d = makeDefault(static_cast<int>(i));
        // Equal object representations imply equal fields. Padding differences
        // fall through to the portable serialized comparison below.
        if constexpr (std::is_trivially_copyable_v<T>) {
            if (std::memcmp(&v[i], &d, sizeof(T)) == 0) {
                w.u8(0);
                continue;
            }
        }
        oa.differentLocal = false;
        oa.one(v[i]);
        ob.one(d);
        const bool separate = snapshot && oa.differentLocal;
        if (separate) copyShared();
        if (a.data() == b.data()) {
            w.u8(0);
        } else {
            w.u8(1);
            w.bytes(a.data().data(), a.data().size());
        }
        if (separate) {
            a.data().clear();
            OutAr raw{a};
            raw.one(v[i]);
            const bool present = a.data() != b.data();
            snapshot->u8(present);
            if (present) snapshot->bytes(a.data().data(), a.data().size());
            copied = w.data().size();
        }
    }
}

template <class T> void InAr::one(T& v) {
    if constexpr (std::is_same_v<T, bool>) {
        const std::uint8_t b = r.u8();
        if (b > 1) throw SaveError("save game: bad boolean");
        v = b != 0;
    } else if constexpr (std::is_enum_v<T>) {
        std::underlying_type_t<T> u{};
        one(u);
        v = static_cast<T>(u);
    } else if constexpr (std::is_same_v<T, float>) {
        v = r.f32();
    } else if constexpr (std::is_integral_v<T>) {
        std::uint64_t u = 0;
        if constexpr (sizeof(T) == 1) u = r.u8();
        else if constexpr (sizeof(T) == 2) u = r.u16();
        else if constexpr (sizeof(T) == 4) u = r.u32();
        else if constexpr (sizeof(T) == 8) u = r.u64();
        else {
            for (std::size_t i = 0; i < sizeof(T); ++i) u |= std::uint64_t(r.u8()) << (8 * i);
        }
        v = static_cast<T>(static_cast<std::make_unsigned_t<T>>(u));
    } else if constexpr (IsStdArray<T>::value) {
        if constexpr (std::is_same_v<typename T::value_type, std::uint8_t>) r.bytes(v.data(), v.size());
        else for (auto& e : v) one(e);
    } else if constexpr (IsStdVector<T>::value) {
        const std::uint32_t n = r.u32();
        if (n > kMaxElements) throw SaveError("save game: bad element count");
        v.assign(n, typename T::value_type{});
        for (auto& e : v) one(e);
    } else {
        SaveAccess::io(*this, v);
    }
}

template <class T, class F> void InAr::slots(std::vector<T>& v, F makeDefault) {
    const std::uint32_t n = r.u32();
    if (n > kMaxElements) throw SaveError("save game: bad slot count");
    v.resize(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        const std::uint8_t present = r.u8();
        if (present > 1) throw SaveError("save game: bad slot marker");
        if (present) one(v[i]);
        else v[i] = makeDefault(static_cast<int>(i));
    }
}

void OutAr::modernUnits(std::vector<Unit>& v) {
    std::uint32_t n = 0;
    for (const Unit& u : v) n += u.alive ? 1 : 0;
    w.u32(n);
    for (Unit& u : v) {
        if (!u.alive) continue;
        w.u32(static_cast<std::uint32_t>(u.index));
        one(u.mm);
    }
}

void InAr::modernUnits(std::vector<Unit>& v) {
    for (Unit& u : v) u.mm = ModernMotion{};
    const std::uint32_t n = r.u32();
    if (n > v.size()) throw SaveError("save game: bad modern unit count");
    for (std::uint32_t k = 0; k < n; ++k) {
        const std::uint32_t i = r.u32();
        if (i >= v.size()) throw SaveError("save game: bad modern unit index");
        one(v[i].mm);
    }
}

// --- Compile-time completeness checks ---

// Converts to any member type: T{AnyField{} x N} compiles iff T has at least N members.
struct AnyField {
    template <class T> constexpr operator T() const noexcept;
};
template <class T, class... A> consteval std::size_t aggregateFields() {
    if constexpr (requires { T{A{}..., AnyField{}}; }) return aggregateFields<T, A..., AnyField>();
    else return sizeof...(A);
}
template <class T> consteval std::size_t visitedFields() {
    T v{};
    CountAr c;
    SaveAccess::io(c, v);
    return c.n;
}

// Checked with clang and GCC (macOS / Linux / clang-cl builds). Skipped for MSVC's cl: its
// handling of this brace-initialisation probe is untested, and the guard is for development only.
#if defined(_MSC_VER) && !defined(__clang__)
#define D2K_SAVE_FIELDS(T) static_assert(true)
#else
#define D2K_SAVE_FIELDS(T)                                      \
    static_assert(aggregateFields<T>() == visitedFields<T>(), \
                  "savegame.cpp: io(" #T ") must list every member of " #T " (then bump kSaveVersion)")
#endif
D2K_SAVE_FIELDS(Unit);
D2K_SAVE_FIELDS(ModernMotion);
D2K_SAVE_FIELDS(Building);
D2K_SAVE_FIELDS(Bullet);
D2K_SAVE_FIELDS(Explosion);
D2K_SAVE_FIELDS(ProductionSlot);
D2K_SAVE_FIELDS(AutoBuildEntry);
D2K_SAVE_FIELDS(FactoryQueue);
D2K_SAVE_FIELDS(PickupEntry);
D2K_SAVE_FIELDS(Delivery);
D2K_SAVE_FIELDS(ObjectLink);
D2K_SAVE_FIELDS(Crate);
D2K_SAVE_FIELDS(Particle);
D2K_SAVE_FIELDS(Cell);
D2K_SAVE_FIELDS(MissionMessage);
D2K_SAVE_FIELDS(AiState);
D2K_SAVE_FIELDS(SaveAccess::MisEvent);
D2K_SAVE_FIELDS(SaveAccess::MisCondition);
D2K_SAVE_FIELDS(SaveAccess::Order);
D2K_SAVE_FIELDS(PathPoint);
D2K_SAVE_FIELDS(Side);
D2K_SAVE_FIELDS(CheatState);
D2K_SAVE_FIELDS(ScheduledReinforcement);
D2K_SAVE_FIELDS(RallyPoint);
D2K_SAVE_FIELDS(RallyPending);
D2K_SAVE_FIELDS(AttackMove);
D2K_SAVE_FIELDS(QueuedOrder);
D2K_SAVE_FIELDS(ModernAiArmy);
D2K_SAVE_FIELDS(ModernAiArmy::Flank);
D2K_SAVE_FIELDS(World::PendingPlacement);
D2K_SAVE_FIELDS(World::Site);
D2K_SAVE_FIELDS(ExtVariable);
D2K_SAVE_FIELDS(ExtMission);
D2K_SAVE_FIELDS(SaveAccess::MpState);
#undef D2K_SAVE_FIELDS

// Sizes on the development toolchain (libc++, 64-bit). A member that fits into padding keeps
// the size, but then the field count above (aggregates) still catches it; World and PathFinder
// are only covered here.
#if defined(_LIBCPP_VERSION) && INTPTR_MAX == INT64_MAX
#define D2K_SAVE_SIZE(T, n) \
    static_assert(sizeof(T) == (n), "savegame.cpp: " #T " changed - update its io() field list, then this size")
D2K_SAVE_SIZE(Unit, 352);  // (+32: ModernMotion::wpX / wpY in 16 bits, large maps (low bytes in the modern tail, high bytes in the LRGE tail, v33); +24: routeX / routeY in 16 bits, large maps; +12: promotion cue and v27 experience, +68: mm, Modern movement; saved in the modern tail; +4: bornTick, v12)
D2K_SAVE_SIZE(Building, 112);
D2K_SAVE_SIZE(Bullet, 92);
D2K_SAVE_SIZE(Explosion, 56);
D2K_SAVE_SIZE(Side, 5120);  // (links: a vector since v8)
D2K_SAVE_SIZE(PathFinder, 24068);
// +24 for wormMeals_, a transient pose log cleared on load. Save and sync bytes stay unchanged.
// +192 bytes for the eight local battle event summaries, cleared on load, never serialized.
// +192: sites_ ("Construction: On site", the SITE tail); onSite_ fits the padding.
// +416 for eight optional ally plans (v41). Empty plans write no tail.
D2K_SAVE_SIZE(World, 196096);  // (+128: pendingPlacement_ ("Building placement: Push infantry"), pushInfantry_ in padding, the PUSH tail; +736: ModernAiArmy 0.0.7 fields (flanks, fallbacks, home defence, allies, raids, scaling), saved with the armies (v32); +60864: AiState::hi, the large-map tail (v31); +32: buildSpeedPercent_ + noMpOnlyUnits_ + idleHarvesters_ + idleHarvesterSince_, saved in the 0.0.7 rules tail (v30) when not Original; +24: orderQueue_ (Shift-queued orders, saved in the SHQU tail when a list exists) + dispatchingQueue_ (never set between ticks); +8: noBuildingDecay_ + fireOnTheMove_, saved in the Slon rules tail (v29) when on; +192: Construction Yard queues, +200: independent factory lines in v28, +24: ownTemplates_ + sardaukarDropType_ / sardaukarIconType_, not saved - rebuilt from the setup (the Sardaukar drop); +24: transfers_, the render-only transfer events of the last tick, not saved; +32: freeHarvester_ + freeHarvesterSince_, saved in the rules tail (v24) when on; +8: starportOrderLimit_, saved in the rules tail (v21) when not 6; +8: sideDifficulty_, saved in the v17 difficulty tail; +736: modernAi_ + modernArmies_, saved in the rules tail (v15); +8: netWorms_, not saved - from the setup; +248: MpState, saved in the multiplayer tail; viewSide_: presentation, not saved; Modern movement scratch: not saved; +8: Rules::ext and Rules::unlimitedObjects, not saved - set by the loader; orderUnitLimit_: a UI setting, not saved)
#undef D2K_SAVE_SIZE
#endif

// An optional metadata tail after the start kit. The world and its sync hash never contain
// local folder names. In particular 0.0.7 saves without the tag read as an empty list.
constexpr std::uint32_t kModsTag = 0x53444f4du;  // MODS
constexpr std::uint32_t kMaxSaveMods = 4096;

void checkModStamp(const formats::ModStamp& m) {
    if ((m.kind != formats::ModKind::Rules && m.kind != formats::ModKind::Content) ||
        !formats::isSafeFileName(m.folder) || m.version.size() > 65536 ||
        m.hash.size() != 64 || m.hash.find_first_not_of("0123456789abcdef") != std::string::npos)
        throw SaveError("save game: invalid mod information");
}

void writeMeta(SaveWriter& w, const SaveMeta& m) {
    w.str(m.name);
    w.i64(m.savedAt);
    w.str(m.map);
    w.str(m.tileset);
    w.u8(m.skirmish ? 1 : 0);
    w.i32(m.playerHouse);
    w.i32(m.aiPlayers);
    w.i32(m.techLevel);
    w.u32(m.startingCredits);
    w.i32(m.unitCount);
    w.i32(m.worms);
    w.i32(m.difficulty);
    w.i32(m.campaignHouse);
    w.i32(m.missionIndex);
    w.i32(m.playerSide);
    w.i32(m.playAsSide);
    w.f32(m.cameraX);
    w.f32(m.cameraY);
    w.f32(m.cameraZoom);
    w.u32(m.gameTicks);
    w.u32(static_cast<std::uint32_t>(m.messages.size()));
    for (const auto& msg : m.messages) {
        w.str(msg.text);
        w.u32(msg.until);
    }
    // Version 7.
    w.u8(static_cast<std::uint8_t>(m.kind));
    w.i32(m.missionNumber);
    // Version 10.
    w.u8(m.modernMovement ? 1 : 0);
    // Version 13.
    w.u8((m.starportRetry ? 1 : 0) | (m.buildTopRow ? 2 : 0) | (m.modernAi ? 4 : 0) | (m.cdRules106 ? 8 : 0) | (m.wallRepair ? 16 : 0) |
         (m.starportOrderLimit != 6 ? 32 : 0) | (m.ignoreLastHarvesters ? 64 : 0) | (m.wormsEatThumpers ? 128 : 0));  // (4: v15, 8: v18, 16: v20, 32: v21, 64: v22, 128: v23)
    // Version 19.
    w.i32(m.yourHouse);
    // Version 21: the starport order limit, only when bit 32 says it is not 6.
    if (m.starportOrderLimit != 6) w.u8(static_cast<std::uint8_t>(m.starportOrderLimit));
    // Second rules byte (v24), infantry turns (v26), veterancy (v27), factory queues (v28), Slon rules (v29).
    // 0.0.7 rules (kRules007Version): bit 64 = a third rules byte follows (bits 0..1 the "Build speed" index, 4 / 8 / 16
    // "Multiplayer-only units: Off" / "Idle harvesters" / "Start positions: Shared"), only when one is not Original.
    const std::uint32_t speedIndex = (mp_rules::withBuildSpeed(0, m.buildSpeed) & mp_rules::kBuildSpeedMask) >> mp_rules::kBuildSpeedShift;
    // Computer houses are part of the world, not the setup header. Reserve bit 32 so the
    // renderer can initialise an Imperial opponent's extra art before reading that world.
    const auto bits3 = static_cast<std::uint8_t>(speedIndex | (m.noMpOnlyUnits ? 4 : 0) | (m.idleHarvesters ? 8 : 0) |
                                                 (m.sharedStarts ? 16 : 0) |
                                                 (m.skirmish && m.imperialOpponent ? 32 : 0));
    const bool third = kSaveVersion >= kRules007Version && bits3 != 0;
    w.u8((m.freeHarvester ? 1 : 0) | (m.infantryTurns ? 2 : 0) | (m.veterancy ? 4 : 0) | (m.factoryQueues ? 8 : 0) |
         (m.noBuildingDecay ? 16 : 0) | (m.fireOnTheMove ? 32 : 0) | (third ? 64 : 0));
    if (third) w.u8(bits3);
    if (m.skirmish) writeStartKit(w, m.readyBases);
    if (!m.mods.empty()) {
        if (m.mods.size() > kMaxSaveMods) throw SaveError("save game: invalid mod count");
        w.u32(kModsTag);
        w.u32(static_cast<std::uint32_t>(m.mods.size()));
        for (const auto& mod : m.mods) {
            checkModStamp(mod);
            w.u8(static_cast<std::uint8_t>(mod.kind));
            w.str(mod.folder);
            w.str(mod.version);
            w.str(mod.hash);
        }
    }
}

SaveMeta readMeta(SaveReader& r, std::uint32_t version) {
    SaveMeta m;
    m.version = version;
    m.name = r.str();
    m.savedAt = r.i64();
    m.map = r.str();
    m.tileset = r.str();
    m.skirmish = r.u8() != 0;
    m.playerHouse = r.i32();
    m.aiPlayers = r.i32();
    m.techLevel = r.i32();
    m.startingCredits = r.u32();
    m.unitCount = r.i32();
    m.worms = r.i32();
    m.difficulty = r.i32();
    m.campaignHouse = r.i32();
    m.missionIndex = r.i32();
    m.playerSide = r.i32();
    m.playAsSide = r.i32();
    m.cameraX = r.f32();
    m.cameraY = r.f32();
    m.cameraZoom = r.f32();
    m.gameTicks = r.u32();
    const std::uint32_t n = r.u32();
    if (n > 1000) throw SaveError("save game: bad message count");
    m.messages.resize(n);
    for (auto& msg : m.messages) {
        msg.text = r.str();
        msg.until = r.u32();
    }
    if (version >= 7) {
        const std::uint8_t kind = r.u8();
        if (kind > static_cast<std::uint8_t>(SaveKind::CampaignMap)) throw SaveError("save game: unknown kind");
        m.kind = static_cast<SaveKind>(kind);
        m.missionNumber = r.i32();
    }
    if (version >= 10) m.modernMovement = r.u8() != 0;
    bool hasStarportLimit = false;
    if (version >= 13) {
        const std::uint8_t bits = r.u8();
        m.starportRetry = (bits & 1) != 0;
        m.buildTopRow = (bits & 2) != 0;
        m.modernAi = version >= 15 && (bits & 4) != 0;
        m.cdRules106 = version >= 18 && (bits & 8) != 0;
        m.wallRepair = version >= 20 && (bits & 16) != 0;
        hasStarportLimit = version >= 21 && (bits & 32) != 0;
        m.ignoreLastHarvesters = version >= 22 && (bits & 64) != 0;
        m.wormsEatThumpers = version >= 23 && (bits & 128) != 0;
    }
    if (version >= 19) m.yourHouse = r.i32();
    if (hasStarportLimit) m.starportOrderLimit = World::validStarportLimit(r.u8());
    if (version >= 24) {
        const std::uint8_t bits2 = r.u8();
        m.freeHarvester = (bits2 & 1) != 0;
        m.infantryTurns = version >= 26 && (bits2 & 2) != 0;
        m.veterancy = version >= 27 && (bits2 & 4) != 0;
        m.factoryQueues = version >= 28 && (bits2 & 8) != 0;
        m.noBuildingDecay = version >= kSlonRulesVersion && (bits2 & 16) != 0;
        m.fireOnTheMove = version >= kSlonRulesVersion && (bits2 & 32) != 0;
        if (version >= kRules007Version && (bits2 & 64)) {
            const std::uint8_t bits3 = r.u8();
            m.buildSpeed = mp_rules::kBuildSpeeds[bits3 & 3];
            m.noMpOnlyUnits = (bits3 & 4) != 0;
            m.idleHarvesters = (bits3 & 8) != 0;
            m.sharedStarts = (bits3 & 16) != 0;
            m.imperialOpponent = version >= kRules008SaveVersion && m.skirmish && (bits3 & 32) != 0;
        }
    }
    if (m.skirmish) m.readyBases = readStartKit(r);
    if (!r.atEnd() && r.peekU32() == kModsTag) {
        (void)r.u32();
        const auto count = r.u32();
        if (count > kMaxSaveMods) throw SaveError("save game: invalid mod count");
        auto field = [&](std::uint32_t limit) {
            if (r.peekU32() > limit) throw SaveError("save game: invalid mod information");
            return r.str();
        };
        for (std::uint32_t i = 0; i < count; ++i) {
            formats::ModStamp mod{static_cast<formats::ModKind>(r.u8()), field(120), field(65536), field(64)};
            checkModStamp(mod);
            m.mods.push_back(std::move(mod));
        }
    }
    if (version < kRules007Version && m.starportOrderLimit == World::kStarportPerStarport) m.starportOrderLimit = 6;
    return m;
}

// Magic + version; returns the version, the reader positioned at the metadata length.
// Version 6 differs only in the metadata (no kind / missionNumber), so it is still read.
std::uint32_t readHeader(SaveReader& r) {
    char magic[8];
    r.bytes(magic, sizeof magic);
    if (std::memcmp(magic, kSaveMagic, sizeof magic) != 0) throw SaveError("not a D2K save game");
    const std::uint32_t version = r.u32();
    if (testBuildSave(version)) throw SaveError(kTestBuildSaveText);
    if (version < kOldestSaveVersion || version > kSaveVersion)
        throw SaveError("unsupported save game version " + std::to_string(version) + " (expected " +
                        std::to_string(kSaveVersion) + ")");
    return version;
}

std::vector<std::uint8_t> writeFile(const SaveMeta& meta, std::span<const std::uint8_t> world) {
    SaveWriter out;
    out.bytes(kSaveMagic, sizeof kSaveMagic);
    out.u32(kSaveVersion);
    SaveWriter m;
    writeMeta(m, meta);
    out.u32(static_cast<std::uint32_t>(m.data().size()));
    out.bytes(m.data().data(), m.data().size());
    out.u32(static_cast<std::uint32_t>(world.size()));
    out.bytes(world.data(), world.size());
    out.u64(fnv1a64(out.data()));
    return std::move(out.data());
}

}  // namespace

std::vector<std::uint8_t> saveWorldState(const World& w) {
    SaveWriter out;
    SaveAccess::save(w, out);
    return std::move(out.data());
}

void loadWorldState(World& w, std::span<const std::uint8_t> data, std::uint32_t version) {
    SaveReader in(data);
    SaveAccess::load(w, in, version);
    if (!in.atEnd()) throw SaveError("save game: trailing data in the world section");
}

std::uint64_t worldStateHash(const World& w) { return fnv1a64(saveWorldState(w)); }

void writeOrder(SaveWriter& w, const World::Order& o) {
    OutAr ar{w};
    World::Order c = o;  // OutAr only reads
    ar.one(c);
}

World::Order readOrder(SaveReader& r) {
    InAr ar{r};
    World::Order o{World::Order::Stop, 0, kNoIndex, 0, 0};
    ar.one(o);
    return o;
}

std::uint64_t worldSyncHash(const World& w) {
    SaveWriter out;
    return worldSyncHash(w, out);
}

std::uint64_t worldSyncHash(const World& w, SaveWriter& out) {
    out.data().clear();
    SaveAccess::save(w, out, true);
    return fnv1a64(out.data());
}

void writeSyncAndSnapshot(const World& w, SaveWriter& canonical, SaveWriter& snapshot) {
    canonical.data().clear();
    snapshot.data().clear();
    SaveAccess::save(w, canonical, true, &snapshot);
}

std::vector<std::uint8_t> writeSaveFile(const SaveMeta& meta, const World& w) {
    SaveMeta m = meta;
    m.kind = SaveKind::Battle;
    m.imperialOpponent = m.skirmish && m.playerHouse != kSkirmishEmperor && w.sardaukarDropType() >= 0;
    return writeFile(m, saveWorldState(w));
}

std::vector<std::uint8_t> writeCampaignSaveFile(const SaveMeta& meta) {
    SaveMeta m = meta;
    m.kind = SaveKind::CampaignMap;
    return writeFile(m, {});
}

SaveMeta readSaveMeta(std::span<const std::uint8_t> file) {
    SaveReader r(file);
    const std::uint32_t version = readHeader(r);
    const std::uint32_t n = r.u32();
    SaveReader mr(r.take(n));
    return readMeta(mr, version);
}

SaveMeta readSaveFile(std::span<const std::uint8_t> file, std::span<const std::uint8_t>& worldSection) {
    if (file.size() < 8) throw SaveError("save file truncated");
    SaveReader r(file);
    const std::uint32_t version = readHeader(r);
    const std::uint32_t n = r.u32();
    SaveReader mr(r.take(n));
    SaveMeta m = readMeta(mr, version);
    const std::uint32_t wn = r.u32();
    worldSection = r.take(wn);
    const std::size_t sumAt = r.pos();
    const std::uint64_t sum = r.u64();
    if (!r.atEnd()) throw SaveError("save file: trailing data");
    if (fnv1a64(file.first(sumAt)) != sum) throw SaveError("save file is corrupt (checksum mismatch)");
    if (m.kind == SaveKind::CampaignMap && !worldSection.empty())
        throw SaveError("save file: campaign-map save with a world section");
    if (m.kind == SaveKind::Battle && worldSection.empty()) throw SaveError("save file: battle save without a world");
    return m;
}

}  // namespace d2k::game
