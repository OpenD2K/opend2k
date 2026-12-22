// Multiplayer order stream, game start and the in-process lockstep pair (docs/multiplayer.md).

#include "game/lockstep.hpp"
#include "game/start_kit_io.hpp"

#include "formats/content_transfer.hpp"

#include <algorithm>
#include <tuple>

namespace d2k::game {

bool canonicalBefore(const StampedOrder& a, const StampedOrder& b) {
    return std::tie(a.tick, a.side, a.player, a.seq) < std::tie(b.tick, b.side, b.player, b.seq);
}

void sortCanonical(std::vector<StampedOrder>& v) { std::stable_sort(v.begin(), v.end(), canonicalBefore); }

namespace {
constexpr std::uint32_t kOrdersMagic = 0x5244524F;  // "ORDR"
constexpr std::uint32_t kStartMagic = 0x5452414D;   // "MART"
constexpr std::uint32_t kMaxWireOrders = 1u << 16;
}  // namespace

std::vector<std::uint8_t> encodeOrders(std::span<const StampedOrder> v) {
    SaveWriter w;
    w.u32(kOrdersMagic);
    w.u32(static_cast<std::uint32_t>(v.size()));
    for (const StampedOrder& o : v) {
        w.u32(o.tick);
        w.u8(o.side);
        w.u8(o.player);
        w.u32(o.seq);
        writeOrder(w, o.order);
    }
    return std::move(w.data());
}

std::vector<StampedOrder> decodeOrders(std::span<const std::uint8_t> data) {
    SaveReader r(data);
    if (r.u32() != kOrdersMagic) throw SaveError("orders: bad magic");
    const std::uint32_t n = r.u32();
    if (n > kMaxWireOrders) throw SaveError("orders: bad count");
    std::vector<StampedOrder> out(n);
    for (StampedOrder& o : out) {
        o.tick = r.u32();
        o.side = r.u8();
        o.player = r.u8();
        o.seq = r.u32();
        o.order = readOrder(r);
        if (o.side >= kMaxSides || o.order.side != o.side) throw SaveError("orders: bad side");
    }
    if (!r.atEnd()) throw SaveError("orders: trailing data");
    return out;
}

void OrderStream::add(const StampedOrder& o) {
    auto& v = byTick_[o.tick];
    v.push_back(o);
    sortCanonical(v);
}

void OrderStream::add(std::span<const StampedOrder> v) {
    for (const StampedOrder& o : v) byTick_[o.tick].push_back(o);
    for (auto& [t, list] : byTick_) sortCanonical(list);
}

std::vector<World::Order> OrderStream::ordersFor(std::uint32_t tick) const {
    std::vector<World::Order> out;
    if (auto it = byTick_.find(tick); it != byTick_.end())
        for (const StampedOrder& o : it->second) out.push_back(o.order);
    return out;
}

std::size_t OrderStream::size() const {
    std::size_t n = 0;
    for (const auto& [t, v] : byTick_) n += v.size();
    return n;
}

std::vector<StampedOrder> OrderStream::all() const {
    std::vector<StampedOrder> out;
    for (const auto& [t, v] : byTick_) out.insert(out.end(), v.begin(), v.end());
    return out;
}

void OrderStream::dropBefore(std::uint32_t tick) { byTick_.erase(byTick_.begin(), byTick_.lower_bound(tick)); }

std::vector<StampedOrder> OrderStamper::collect(World& w) {
    std::vector<StampedOrder> out;
    const std::uint32_t tick = w.gameTicks() + 1 + delay_;
    for (World::Order& o : w.takeOrders()) {
        StampedOrder s;
        s.tick = tick;
        s.side = static_cast<std::uint8_t>(o.side & 7);
        s.player = player_;
        s.seq = seq_++;
        s.order = std::move(o);
        out.push_back(std::move(s));
    }
    return out;
}

void stepWithStream(World& w, const OrderStream& s) {
    w.injectOrders(s.ordersFor(w.gameTicks() + 1));
    w.tick();
}

// --- Game start ---------------------------------------------------------------------------

int MpStart::humanCount() const {
    int n = 0;
    for (const MpPlayer& p : players) {
        if (!p.human) break;  // humans first
        ++n;
    }
    return std::clamp(n, 1, kMaxSides);
}

int MpStart::sideOf(int player) const {
    int next = 0, side = -1;
    for (int i = 0; i <= player && i < static_cast<int>(players.size()); ++i) {
        const MpPlayer& p = players[static_cast<std::size_t>(i)];
        side = p.side >= 0 ? p.side : next;
        next = std::max(next, side + 1);
    }
    return std::clamp(side, 0, kMaxSides - 1);
}

int MpStart::humanSideCount() const {
    int n = 0;
    for (int i = 0; i < humanCount(); ++i) n = std::max(n, sideOf(i) + 1);
    return std::clamp(n, 1, kMaxSides);
}

std::uint8_t MpStart::humanMask() const {
    unsigned m = 0;
    for (int i = 0; i < humanCount(); ++i) m |= 1u << sideOf(i);
    return static_cast<std::uint8_t>(m);
}

static constexpr std::uint32_t kFundsTag = 0x444e5546;  // FUND

std::vector<std::uint8_t> encodeStart(const MpStart& s) {
    SaveWriter w;
    w.u32(kStartMagic);
    w.u32(s.protocol);
    w.str(s.map);
    w.str(s.tileset);
    w.u32(s.seed);
    w.u32(static_cast<std::uint32_t>(s.players.size()));
    for (const MpPlayer& p : s.players) {
        w.str(p.name);
        w.u8(p.human ? 1 : 0);
        w.i32(p.side);
        w.i32(p.house);
        w.i32(p.color);
        w.u32(p.customRgb & 0xFFFFFF);
        w.i32(p.team);
        w.i32(p.spawn);
        w.i32(p.peer);
        w.u8(p.absent ? 1 : 0);
        w.i32(p.pausesUsed);
        w.i32(p.aiHouse);
        w.i32(p.aiColor);
        w.i32(p.difficulty);
    }
    w.i32(s.techLevel);
    w.u32(s.startingCredits);
    w.i32(s.unitCount);
    w.i32(s.worms);
    w.i32(s.difficulty);
    w.u8(s.crates ? 1 : 0);
    w.u32(s.rules);
    w.i32(s.gameSpeed);
    w.u32(s.inputDelay);
    w.u32(s.syncEvery);
    w.u64(s.dataHash);
    w.str(s.mission);
    w.str(s.campaignId);
    w.i32(s.missionSide);
    w.i32(s.pausesPerPlayer);
    w.u8(s.leaverAi ? 1 : 0);
    w.u8(static_cast<std::uint8_t>(s.coopMode));
    w.i32(s.coopSpawnX);
    w.i32(s.coopSpawnY);
    w.u8(s.adaptiveDelay ? 1 : 0);
    w.u8(static_cast<std::uint8_t>(s.pauseWho));
    w.i32(s.pauseMaxSec);
    w.u8(s.pauseOrders ? 1 : 0);
    w.u32(s.startTick);
    w.u64(s.saveHash);
    w.u8(static_cast<std::uint8_t>(s.cutscenes));
    w.u8(s.dayNight);
    w.u32(s.rules2);
    // Ordinary starts retain their existing representation, including in
    // recorded matches. Explicit computer funds and bases each have a tagged suffix.
    if (std::any_of(s.players.begin(), s.players.end(), [](const MpPlayer& p) { return !p.human && p.aiCredits >= 0; })) {
        w.u32(kFundsTag);
        for (const auto& p : s.players)
            if (!p.human) w.i32(p.aiCredits);
    }
    if (!s.campaign()) writeStartKit(w, s.readyBases);
    return std::move(w.data());
}

MpStart decodeStart(std::span<const std::uint8_t> data) {
    SaveReader r(data);
    if (r.u32() != kStartMagic) throw SaveError("game start: bad magic");
    MpStart s;
    s.protocol = r.u32();
    if (s.protocol != kMpProtocol) throw SaveError("game start: another protocol version");
    s.map = r.str();
    s.tileset = r.str();
    s.seed = r.u32();
    const std::uint32_t n = r.u32();
    if (n == 0 || n > static_cast<std::uint32_t>(kMaxSides)) throw SaveError("game start: bad player count");
    s.players.resize(n);
    for (MpPlayer& p : s.players) {
        p.name = r.str();
        p.human = r.u8() != 0;
        p.side = r.i32();
        p.house = r.i32();
        p.color = r.i32();
        p.customRgb = r.u32() & 0xFFFFFF;
        p.team = r.i32();
        p.spawn = r.i32();
        p.peer = r.i32();
        p.absent = r.u8() != 0;
        p.pausesUsed = r.i32();
        p.aiHouse = r.i32();
        if (!skirmishHouseValid(p.aiHouse)) p.aiHouse = -1;  // (protocol 29: 3 = the Emperor; anything else random)
        p.aiColor = std::clamp(r.i32(), -1, 7);
        p.difficulty = std::clamp(r.i32(), -1, 2);
    }
    s.techLevel = r.i32();
    s.startingCredits = r.u32();
    s.unitCount = r.i32();
    s.worms = r.i32();
    s.difficulty = r.i32();
    s.crates = r.u8() != 0;
    s.rules = r.u32();
    s.gameSpeed = r.i32();
    s.inputDelay = r.u32();
    s.syncEvery = r.u32();
    s.dataHash = r.u64();
    s.mission = r.str();
    s.campaignId = r.str();
    // Looked up in the joiner's folders: plain file names only (formats::isSafeFileName).
    for (const std::string* name : {&s.map, &s.tileset, &s.mission, &s.campaignId})
        if (!name->empty() && !formats::isSafeFileName(*name)) throw SaveError("game start: bad file name");
    s.missionSide = r.i32();
    s.pausesPerPlayer = r.i32();
    s.leaverAi = r.u8() != 0;
    const int coop = r.u8();
    if (coop >= kCoopModes) throw SaveError("game start: bad co-op mode");
    s.coopMode = static_cast<CoopMode>(coop);
    s.coopSpawnX = r.i32();
    s.coopSpawnY = r.i32();
    s.adaptiveDelay = r.u8() != 0;
    const int who = r.u8();
    if (who > 1) throw SaveError("game start: bad pause rule");
    s.pauseWho = static_cast<PauseWho>(who);
    s.pauseMaxSec = r.i32();
    s.pauseOrders = r.u8() != 0;
    s.startTick = r.u32();
    s.saveHash = r.u64();
    const int cs = r.u8();
    if (cs > 2) throw SaveError("game start: bad cutscene rule");
    s.cutscenes = static_cast<CoopCutscenes>(cs);
    s.dayNight = r.u8();
    if (s.dayNight > kDayNightDawn) throw SaveError("game start: bad day/night rule");
    s.rules2 = mp_rules2::knownRules2(r.u32());
    if (s.campaign() && (s.missionSide < 0 || s.missionSide >= kMaxSides)) throw SaveError("game start: bad mission side");
    if (!r.atEnd() && r.peekU32() == kFundsTag) {
        (void)r.u32();
        for (auto& p : s.players) {
            if (p.human) continue;
            p.aiCredits = r.i32();
            if (p.aiCredits < -1 || p.aiCredits > 100000) throw SaveError("game start: bad computer funds");
        }
    }
    if (!s.campaign()) s.readyBases = readStartKit(r);
    if (!r.atEnd()) throw SaveError("game start: trailing data");
    return s;
}

SkirmishSetup skirmishSetupOf(const MpStart& s, const formats::TechPos* techPos) {
    SkirmishSetup k;
    k.techPos = techPos;
    k.techLevel = s.techLevel;
    k.startingCredits = s.startingCredits;
    k.unitCount = s.unitCount;
    k.readyBases = s.campaign() ? 0 : s.readyBases;
    k.worms = s.worms;
    k.difficulty = std::clamp(s.difficulty, 0, 2);
    k.seed = s.seed;
    k.crates = s.crates;
    k.mpRules = s.rules;
    k.mpRules2 = mp_rules2::knownRules2(s.rules2);
    k.coopSkirmish = !s.campaign() && s.humanCount() > s.humanSideCount();  // several humans share a side
    // One SkirmishSetup::Human per human SIDE (the first player of a side picks its house,
    // colour, team and start); co-op partners on the same side add nothing to the world.
    const int humans = s.humanCount(), sides = s.humanSideCount();
    k.humans.resize(static_cast<std::size_t>(sides));
    std::vector<bool> set(static_cast<std::size_t>(sides), false);
    for (int i = 0; i < humans; ++i) {
        const int side = s.sideOf(i);
        if (side >= sides || set[static_cast<std::size_t>(side)]) continue;
        const MpPlayer& p = s.players[static_cast<std::size_t>(i)];
        k.humans[static_cast<std::size_t>(side)] = {p.house, p.color, p.team, p.spawn, p.customRgb};
        set[static_cast<std::size_t>(side)] = true;
    }
    k.playerHouse = k.humans[0].house;
    k.playerColor = k.humans[0].color;  // (side 0's free colour travels in humans[0].customRgb)
    k.aiPlayers = std::max(0, static_cast<int>(s.players.size()) - humans);
    for (std::size_t i = static_cast<std::size_t>(humans); i < s.players.size(); ++i) {
        const MpPlayer& p = s.players[i];
        k.aiTeams.push_back(p.team);
        k.aiHouses.push_back(p.aiHouse);
        k.aiColors.push_back(p.aiColor);
        k.aiDifficulties.push_back(p.difficulty);
        k.aiSpawns.push_back(p.spawn);
        k.aiCredits.push_back(p.aiCredits);
    }
    return k;
}

int MpStart::coopPartnerSide() const {
    if (!campaign() || coopMode != CoopMode::OwnBase) return -1;
    for (int i = 0; i < static_cast<int>(players.size()); ++i) {
        const int side = sideOf(i);
        if (players[static_cast<std::size_t>(i)].human && side != missionSide && side >= 0 && side < kMaxSides) return side;
    }
    return -1;
}

void applyMpCampaign(World& w, const MpStart& s, const formats::TechPos* techPos) {
    // Co-op own base: player 2's side, its MCV and escort, before the human sides get their shroud planes
    // (revealed around what they own now), then the computer players scaled for two bases.
    const int partner = s.coopPartnerSide();
    if (partner >= 0) {
        CoopPartnerSetup p;
        p.side = partner;
        p.missionSide = s.missionSide;
        for (std::size_t i = 0; i < s.players.size(); ++i)
            if (s.sideOf(static_cast<int>(i)) == partner) {
                p.house = s.players[i].house;
                p.colour = s.players[i].color;
                p.customRgb = s.players[i].customRgb;
                break;
            }
        p.spawnX = s.coopSpawnX;
        p.spawnY = s.coopSpawnY;
        p.techPos = techPos;
        w.coopAddPartner(p);
    }
    w.setHumanSides(s.humanMask(), /*revealNow*/ true);
    // The computer players against two players: "Own base" always, the one-base modes by the lobby's Enemy strength
    // (Normal = only Own base, as before the rule).
    w.coopScaleEnemies(mp_rules::enemyStrengthOf(s.rules), partner >= 0);
    w.setMpRules(s.rules, mp_rules2::knownRules2(s.rules2));
}

// --- Two peers in one process -------------------------------------------------------------

LockstepPairReport runLockstepPair(const WorldFactory& make, std::array<int, 2> peerSides, int ticks,
                                   std::uint32_t inputDelay, int compareEvery, const PeerScript& script,
                                   int sabotageTick) {
    LockstepPairReport rep;
    std::array<std::unique_ptr<World>, 2> w{make(), make()};
    std::array<OrderStamper, 2> stamp{OrderStamper(inputDelay, 0), OrderStamper(inputDelay, 1)};
    std::array<OrderStream, 2> stream;  // what each peer has received (its own orders included)
    if (worldSyncHash(*w[0]) != worldSyncHash(*w[1])) {
        rep.error = "the two worlds differ right after construction";
        return rep;
    }
    for (int step = 0; step < ticks; ++step) {
        // Each peer's UI issues orders for its own side only, on its own world.
        std::array<std::vector<StampedOrder>, 2> sent;
        for (int k = 0; k < 2; ++k) {
            script(*w[k], peerSides[static_cast<std::size_t>(k)], k, static_cast<std::uint32_t>(step));
            sent[static_cast<std::size_t>(k)] = stamp[static_cast<std::size_t>(k)].collect(*w[k]);
            rep.orders += static_cast<int>(sent[static_cast<std::size_t>(k)].size());
        }
        // Over the "network": encoded, decoded; peer 1 gets everything in a scrambled order
        // (the other peer's orders first, reversed).
        for (int k = 0; k < 2; ++k) {
            const auto wire = encodeOrders(sent[static_cast<std::size_t>(k)]);
            const auto back = decodeOrders(wire);
            stream[0].add(back);
        }
        {
            std::vector<StampedOrder> scrambled = decodeOrders(encodeOrders(sent[0]));
            const std::vector<StampedOrder> mine = decodeOrders(encodeOrders(sent[1]));
            std::reverse(scrambled.begin(), scrambled.end());
            scrambled.insert(scrambled.begin(), mine.rbegin(), mine.rend());
            for (const StampedOrder& o : scrambled) stream[1].add(o);
        }
        if (sabotageTick > 0 && step == sabotageTick) {  // a desync: one peer alone gets an order
            // A move of one ground unit (8 tiles away) only peer 1 executes.
            const World& v = *w[1];
            const Side& s = v.sides()[static_cast<std::size_t>(peerSides[1])];
            for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
                const Unit& u = s.units[static_cast<std::size_t>(i)];
                if ((u.flags & unit_flags::kExcluded) || v.unitTemplate(u).specialBehavior != behaviour::kNone) continue;
                StampedOrder o;
                o.tick = v.gameTicks() + 1;
                o.side = static_cast<std::uint8_t>(peerSides[1]);
                o.player = 1;
                o.seq = 0xFFFFFFFFu;
                const int tx = u.blockFromX + (u.blockFromX < v.width() / 2 ? 8 : -8);
                o.order = World::Order{World::Order::Move, peerSides[1], i, tx, u.blockFromY};
                stream[1].add(o);
                break;
            }
        }
        for (int k = 0; k < 2; ++k) {
            stepWithStream(*w[static_cast<std::size_t>(k)], stream[static_cast<std::size_t>(k)]);
            stream[static_cast<std::size_t>(k)].dropBefore(w[static_cast<std::size_t>(k)]->gameTicks() + 1);
        }
        rep.ticks = step + 1;
        if (compareEvery > 0 && (step + 1) % compareEvery == 0) {
            ++rep.checks;
            if (worldSyncHash(*w[0]) != worldSyncHash(*w[1])) {
                rep.divergedAt = static_cast<int>(w[0]->gameTicks());
                rep.error = "desync at tick " + std::to_string(rep.divergedAt);
                return rep;
            }
        }
    }
    rep.finalHash = worldSyncHash(*w[0]);
    if (rep.finalHash != worldSyncHash(*w[1])) {
        rep.divergedAt = static_cast<int>(w[0]->gameTicks());
        rep.error = "desync at the end";
        return rep;
    }
    rep.ok = true;
    return rep;
}

}  // namespace d2k::game
