// Large maps (docs/large-maps.md): groups run by runLargeMapTests, hooked into game_test.
// D2K_TEST_LARGEMAPS_ONLY=<group> ./build/game_test runs only the groups whose name contains it ("all": every group).
// D2K_TEST_SIZEGATE=WxH[,ai=original|modern][,map=FILE] runs the size gate (Release build recommended).
#include "large_maps_fixture.hpp"

#include "formats/map.hpp"
#include "game/fog.hpp"
#include "game/lockstep.hpp"
#include "game/map_policy.hpp"
#include "net/lobby.hpp"
#include "net/loopback.hpp"
#include "game/savegame.hpp"
#include "render/flyer_fade.hpp"
#include "render/death_hand_flight.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace d2k;
using namespace d2k::game;

int phantomVehicleCells(const World& w);  // tests/game_test.cpp

namespace d2k::game {
struct LargeMapTestAccess {
    static void ornithopters(World& w, int side, int hx, int hy, int tx, int ty) { w.launchOrnithopters(side, hx, hy, tx, ty); }
    static void deathHand(World& w, int side, int tx, int ty) { w.launchDeathHand(side, tx, ty); }
};
}  // namespace d2k::game

namespace {

int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

int unitsLost(const World& w) {
    int n = 0;
    for (const Side& s : w.sides()) n += s.unitsLost;
    return n;
}

// group fixture: the data-backed fixture is deterministic, and the game runs (economy, fighting).
void testFixture() {
    lm::Game a = lm::game(160, 160), tmp = lm::game(160, 160);
    lm::Game b = std::move(tmp);  // moving the holder must not break the World
    const int credits = a.world->economy(0).credits;
    for (std::uint32_t t = 0; t < 3000; ++t) {
        lm::orders(*a.world, t);
        a.world->tick();
        lm::orders(*b.world, t);
        b.world->tick();
    }
    CHECK(worldStateHash(*a.world) == worldStateHash(*b.world));
    CHECK(a.world->economy(0).credits != credits);
    int built = 0;
    for (const Side& s : a.world->sides()) built += s.buildingsBuilt;
    CHECK(built > 0);
}

// group gate (stage A part): tileMap and writeMap.
void testTileMap() {
    const formats::MapFile& base = lm::data()->base;
    const formats::MapFile big = tileMap(base, 200, 255);
    CHECK(big.width == 200 && big.height == 255 && big.at(base.width + 6, 2).tile == base.at(6, 2).tile);
    int starts = 0;
    for (const auto& c : big.cells) starts += c.special == 0x17;
    CHECK(starts == 8);
    const formats::MapFile back = formats::parseMap(formats::writeMap(big));
    CHECK(back.width == 200 && back.height == 255 && back.at(199, 254).tile == big.at(199, 254).tile &&
          back.at(199, 254).special == big.at(199, 254).special);
}

// group policy: size classes, limits and refusals.
void testPolicy() {
    CHECK(mapClassOf(128, 128) == MapClass::Original && mapClassOf(129, 64) == MapClass::Byte &&
          mapClassOf(256, 10) == MapClass::Experimental);
    MapLimits pc, phone, threeD;
    phone.deviceCap = 1024;
    threeD.preset3d = true;
    CHECK(mapRefusalAt(128, 128, pc, 128) == MapRefusal::None && mapRefusalAt(129, 100, pc, 128) == MapRefusal::TooLargeForVersion);
    CHECK(mapRefusalAt(0, 5, pc, 16000) == MapRefusal::Invalid && mapRefusalAt(16001, 5, pc, 16000) == MapRefusal::Invalid);
    CHECK(mapRefusalAt(2000, 2000, phone, 16000) == MapRefusal::TooLargeForDevice);
    CHECK(mapRefusalAt(300, 300, threeD, 16000) == MapRefusal::TooLargeFor3d &&
          mapRefusalAt(255, 255, threeD, 16000) == MapRefusal::None);
    CHECK(mapRefusalAt(8000, 8000, pc, 16000) == MapRefusal::NeedsVeryLargeSwitch);
    pc.veryLargeMaps = true;
    CHECK(mapRefusalAt(8000, 8000, pc, 16000) == MapRefusal::None);
    CHECK(playableMaxAt(phone, 16000) == 1024 && playableMaxAt(threeD, 16000) == 255 && playableMaxAt(pc, 4096) == 4096);
    bool threw = false;
    try {
        World w(kHardMapMax + 1, 4, Rules{}, 0);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

// group policy (Review Focus 3): the lobby blocks a player whose game cannot play the map's size.
void testLobbyMapLimit() {
    CHECK(kEnabledMapMax >= 1024 && mapRefusal(1024, 1024, MapLimits{}) == MapRefusal::None && mapRefusal(1025, 5, MapLimits{}) == MapRefusal::TooLargeForVersion);  // run-time: the gate still builds
    net::LobbyState s;
    s.set.mode = net::LobbyMode::Versus;
    s.set.maxPlayers = 8;
    s.set.mapSide = 2048;
    net::LobbyPlayer host, joiner;
    host.name = "Ann";
    host.maxMapSide = 16000;
    joiner.name = "Bob";
    joiner.ready = true;
    s.players = {host, joiner};
    s.players[1].maxMapSide = 1024;
    s.players[1].ready = false;
    CHECK(net::lobbyBlocker(s).find("Bob cannot play this map") == 0);  // the disabled Ready button must not be a mystery
    s.players[1].ready = true;
    s.set.rules &= ~mp_rules::kModernAi;
    CHECK((net::startFromLobby(s, 42).rules & mp_rules::kModernAi) != 0);
    CHECK((s.set.rules & mp_rules::kModernAi) == 0);  // return to a small map with the user's original choice
    CHECK(net::lobbyBlocker(s).find("Bob cannot play this map") == 0);
    s.players[1].maxMapSide = 16000;
    CHECK(net::lobbyBlocker(s).find("cannot play") == std::string::npos);
    s.players[1].maxMapSide = 0;  // an older build
    s.set.mapSide = 129;
    CHECK(net::lobbyBlocker(s).find("cannot play") != std::string::npos);
    s.set.mapSide = 128;
    CHECK((net::startFromLobby(s, 42).rules & mp_rules::kModernAi) == 0);
    CHECK(net::lobbyBlocker(s).find("cannot play") == std::string::npos);
    s.players[1].maxMapSide = 300;  // both fields travel
    const net::LobbyStateMsg m = net::decodeLobbyState(net::encodeLobbyState(s, 1, 0));
    CHECK(m.state.set.mapSide == 128 && m.state.players[1].maxMapSide == 300);

    // A real handshake starts with the host's default for a fresh row. The
    // joiner's preset limit must survive that first reply and reach the host.
    net::LoopbackNetwork wire(32);
    net::LoopbackTransport h(wire), c(wire);
    s.set.mapSide = 512;
    host.maxMapSide = 1024;
    net::LobbyHost room(h, s.set, host, 33);
    net::LobbyClient visitor(c, h.node(), "Kim", 33, 1000);
    visitor.mine().maxMapSide = k3dMapMax;
    visitor.autoReady = true;
    std::uint64_t clock = 1000;
    auto pump = [&] {
        for (int i = 0; i < 300; ++i) {
            clock += 5;
            wire.setTime(clock);
            room.poll(clock);
            visitor.poll(clock);
        }
    };
    pump();
    CHECK(room.state().players.size() == 2);
    CHECK(visitor.mine().maxMapSide == k3dMapMax);
    CHECK(room.state().players.size() == 2 && room.state().players[1].maxMapSide == k3dMapMax);
    CHECK(net::lobbyBlocker(room.state()).find("Kim cannot play this map") == 0);
    visitor.mine().maxMapSide = 1024;
    visitor.changed();
    pump();
    CHECK(net::lobbyBlocker(room.state()).empty());
}

int unitType(const World& w, const char* name) {
    const auto& t = *lm::data();
    for (int i = 0; i < t.templates.bin.unitCount; ++i) {
        std::string n = t.templates.unitName(i);
        for (auto& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (n == name) return i;
    }
    (void)w;
    return -1;
}

bool unitOfTypeWithin(const World& w, int side, int type, int x, int y, int r) {
    const Side& s = w.sides()[std::size_t(side)];
    for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
        const Unit& u = s.units[std::size_t(i)];
        if (u.type == type && std::abs(u.tileX() - x) <= r && std::abs(u.tileY() - y) <= r &&
            !(u.flags & unit_flags::kExcluded))
            return true;
    }
    return false;
}

int flyingUnits(const World& w) {
    int n = 0;
    for (const Side& s : w.sides())
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
            if (s.units[std::size_t(i)].flags & unit_flags::kFlying) ++n;
    return n;
}

int strayFlyerBits(const World& w) {
    int n = 0;
    for (int y = 0; y < w.height(); ++y)
        for (int x = 0; x < w.width(); ++x)
            if (w.cell(x, y).flags & cell_flags::kFlyer) ++n;
    return n;
}

void checkEdges(int size, CoordMode mode);

// group byte: maps of 129 to 255 on the byte logic (Review Focus 1: deliveries next to each edge, tile 252 is -4).
void testByteMapEdges() {
    static_assert(CoordRules{CoordMode::Original}.off8(-4) == 252 && CoordRules{CoordMode::Original}.s8(132) == -124);
    static_assert(CoordRules{CoordMode::Byte}.off8(-4) == -4 && CoordRules{CoordMode::Byte}.s8(200) == 200 &&
                  CoordRules{CoordMode::Byte}.t8(300) == 44);
    static_assert(CoordRules{CoordMode::Wide}.t8(300) == 300 && CoordRules{CoordMode::Wide}.p16(-128) == -128);
    for (int size : {129, 200, 248, 249, 252, 255}) checkEdges(size, CoordMode::Byte);
    lm::Options o;
    o.ais = 0;
    CHECK(lm::game(128, 128, o).world->coords().mode == CoordMode::Original);
}

// group wide: maps of 256 to 1024 on integer coordinates: units beyond 255, deliveries at every edge and in the far
// corner (on a 1024 map its 16.16 position is next to the 32-bit limit), flights start and end on the map.
void testWideMapEdges() {
    for (int size : {256, 300, 700, 1024}) checkEdges(size, CoordMode::Wide);
}

void checkEdges(int size, CoordMode mode) {
    {
        lm::Options o;
        o.ais = 0;
        lm::Game g = lm::game(size, size, o);
        World& w = *g.world;
        CHECK(w.coords().mode == mode);
        const int tank = unitType(w, "QUAD"), trike = unitType(w, "TRIKE");
        CHECK(tank >= 0 && trike >= 0);
        const int u = w.addUnit(0, tank, size - 2, size - 3, size - 2, size - 3);  // beyond column and row 127
        CHECK(w.unit(0, u) && w.unit(0, u)->tileX() == size - 2 && w.unit(0, u)->tileY() == size - 3);
        const std::pair<int, int> drops[4] = {{size / 2, 3}, {size - 4, size / 2}, {size / 2, size - 4}, {3, size / 2}};
        for (auto [x, y] : drops) CHECK(w.orderCheatReinforce(0, {std::uint8_t(trike)}, 0, x, y));
        for (int t = 0; t < 5000; ++t) w.tick();
        for (auto [x, y] : drops) {
            const bool ok = unitOfTypeWithin(w, 0, trike, x, y, 4);
            if (!ok) std::fprintf(stderr, "byte: size %d: no trike near (%d, %d)\n", size, x, y);
            CHECK(ok);
        }
        const int fly = flyingUnits(w), stray = strayFlyerBits(w);
        if (fly || stray) {
            std::fprintf(stderr, "byte: size %d: %d flying units, %d flyer bits left\n", size, fly, stray);
            for (const Side& s : w.sides())
                for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
                    const Unit& f = s.units[std::size_t(i)];
                    if (f.flags & unit_flags::kFlying)
                        std::fprintf(stderr, "  flyer pos %d,%d block %d,%d target %d,%d state %d flags %08x\n",
                                     f.posX >> 16, f.posY >> 16, f.blockToX, f.blockToY, f.targetX, f.targetY,
                                     int(f.state), unsigned(f.flags));
                }
        }
        CHECK(fly == 0 && stray == 0);
        int outside = 0;
        for (const Side& s : w.sides())
            for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
                if (!w.inBounds(s.units[std::size_t(i)].tileX(), s.units[std::size_t(i)].tileY())) ++outside;
        if (mode == CoordMode::Wide) CHECK(outside == 0);  // flights stay on the map above 255
        if (mode == CoordMode::Wide) {  // a delivery into the far corner, and a save / load round trip of it all
            CHECK(w.orderCheatReinforce(0, {std::uint8_t(trike)}, 0, size - 4, size - 4));
            for (int t = 0; t < 3000; ++t) w.tick();
            CHECK(unitOfTypeWithin(w, 0, trike, size - 4, size - 4, 4));
            const std::vector<std::uint8_t> state = saveWorldState(w);
            lm::Game h = lm::game(size, size, o);
            loadWorldState(*h.world, state);
            CHECK(saveWorldState(*h.world) == state);
            for (int t = 0; t < 500; ++t) {
                w.tick();
                h.world->tick();
            }
            CHECK(worldStateHash(w) == worldStateHash(*h.world));
        }
    }
}

// The size gate's parts 2 and 3: a save / load round trip and a lockstep pair in sync on a map of that size.
bool gateRoundTripAndLockstep(const formats::MapFile& map, bool modernAi, int ticks, std::string& why) {
    lm::Options one;
    one.modernAi = modernAi;
    const RoundTripReport rt = saveRoundTrip(lm::factory(map, one), ticks, ticks,
                                             [](World& w, std::uint32_t step) { mpScriptedOrders(w, 0, step); });
    if (!rt.ok) {
        why = "save round trip: " + rt.error;
        return false;
    }
    lm::Options two = one;
    two.humans = 2;
    two.ais = 2;
    const LockstepPairReport lp = runLockstepPair(lm::factory(map, two), {0, 1}, ticks, 6, 100,
                                                  [](World& w, int side, int, std::uint32_t step) { mpScriptedOrders(w, side, step); });
    if (!lp.ok) {
        why = "lockstep pair: " + lp.error;
        return false;
    }
    return true;
}

// group gate (every run): parts 2 and 3 at 160 x 200.
// group fog: the fog of war (computed once per drawn frame) on a 1024 x 1024 map: units beyond 255 see the right
// cells, and the per-frame cost is printed (Release: docs/large-maps.md).
void testFogOnLargeMap() {
    lm::Options o;
    o.ais = 0;
    lm::Game g = lm::game(1024, 1024, o);
    World& w = *g.world;
    const int quad = unitType(w, "QUAD");
    w.addUnit(0, quad, 900, 800, 900, 800);
    for (int t = 0; t < 30; ++t) w.tick();
    FogOfWar fog;
    fog.update(w, 0);
    CHECK(fog.visible(900, 800) && !fog.visible(900 - 256, 800) && !fog.visible(900, 800 - 256));
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 20; ++k) fog.update(w, 0);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20;
    std::printf("large maps: fog update at 1024 x 1024: %.2f ms per frame\n", ms);
}

// group move: vehicles and infantry obey move orders beyond row / column 255 with both movement rules (owner report
// 2026-12-18 on a 1024 map with "Unit movement: Modern": "I could control only infantry, but not the tanks").
void testMoveOnLargeMap() {
    for (int size : {200, 1024})
        for (bool modern : {false, true}) {
            lm::Options o;
            o.ais = 0;
            lm::Game g = lm::game(size, size, o);
            World& w = *g.world;
            w.setModernMovement(modern);
            const int base = size == 1024 ? 900 : 150;
            struct Probe {
                const char* type;
                int x, y, tx, ty, index;
            };
            Probe probes[] = {{"QUAD", base, base - 100, base - 12, base - 108, -1},
                              {"TRIKE", base - 20, base - 20, base - 4, base - 30, -1},
                              {"LIGHT INF", base - 40, base - 60, base - 30, base - 64, -1}};
            for (Probe& p : probes) {
                const int t = unitType(w, p.type);
                CHECK(t >= 0);
                p.index = w.addUnit(0, t, p.x, p.y, p.x, p.y);
                CHECK(p.index >= 0);
            }
            for (int t = 0; t < 5; ++t) w.tick();
            for (const Probe& p : probes) w.orderMove(0, p.index, p.tx, p.ty);
            for (int t = 0; t < 20; ++t) w.tick();
            {  // under way: a save / load round trip keeps the plans (the corners' high bytes, v33)
                const std::vector<std::uint8_t> state = saveWorldState(w);
                lm::Game h = lm::game(size, size, o);
                h.world->setModernMovement(modern);
                loadWorldState(*h.world, state);
                CHECK(saveWorldState(*h.world) == state);
                for (int t = 0; t < 200; ++t) {
                    w.tick();
                    h.world->tick();
                }
                CHECK(worldStateHash(w) == worldStateHash(*h.world));
            }
            for (int t = 0; t < 1300; ++t) w.tick();
            for (const Probe& p : probes) {
                const Unit* u = w.unit(0, p.index);
                const int d = u ? std::max(std::abs(u->tileX() - p.tx), std::abs(u->tileY() - p.ty)) : 999;
                if (d > 2)
                    std::fprintf(stderr, "move: size %d %s %s at %d,%d, ordered %d,%d (from %d,%d)\n", size,
                                 modern ? "modern" : "original", p.type, u ? u->tileX() : -1, u ? u->tileY() : -1, p.tx,
                                 p.ty, p.x, p.y);
                CHECK(d <= 2);
            }
        }
}

// (development probe, D2K_TEST_LARGEMAPS_ONLY=probe; not in the default run)
void probeAiBases() {
    lm::Options o;
    o.modernAi = true;
    lm::Game g = lm::game(300, 300, o);
    World& w = *g.world;
    for (int t = 0; t < 6000; ++t) {
        mpScriptedOrders(w, 0, std::uint32_t(t));
        w.tick();
    }
    for (int s = 0; s < kMaxSides; ++s) {
        const Side& S = w.sides()[std::size_t(s)];
        std::printf("side %d: base box %d..%d x %d..%d, built %d buildings; buildings:", s, S.baseMinX, S.baseMaxX,
                    S.baseMinY, S.baseMaxY, S.buildingsBuilt);
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i))
            std::printf(" %d@%d,%d", S.buildings[std::size_t(i)].type, S.buildings[std::size_t(i)].tileX,
                        S.buildings[std::size_t(i)].tileY);
        std::printf("\n  queue type %d progress %d icons %zu cash %d power %u/%u ai %d\n", S.buildingQueue.type,
                    S.buildingQueue.progress, S.buildingIcons.size(), S.cash + S.spice, S.powerOutput, S.powerDemand,
                    int(w.ai(s).enabled()));
    }
}

void testSizeGateQuick() {
    const formats::MapFile map = tileMap(lm::data()->base, 160, 200);
    std::string why;
    const bool ok = gateRoundTripAndLockstep(map, false, 1500, why);
    if (!ok) std::fprintf(stderr, "gate 160x200: %s\n", why.c_str());
    CHECK(ok);
}

int buildingType(const char* name) {
    const auto& t = *lm::data();
    for (int i = 0; i < t.templates.bin.buildingCount; ++i) {
        std::string n = t.templates.buildingName(i);
        for (auto& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (n == name) return i;
    }
    return -1;
}

// The palace animation and the flying missile meet at the hatch. The template's
// exit is on the bottom edge of the foundation. The artwork can sit farther in.
void checkLaunch(const World& w, const Unit& u, int origin) {
    using namespace d2k::render;
    struct Hatch final : EffectAnchors {
        int building = -1;
        EffectAnchor pos{};
        bool buildingAnchors(const World&, int side, int index, std::string_view prefix, std::vector<EffectAnchor>& out) const override {
            if (index != building || side != 0 || prefix != "fx_launch_hatch") return false;
            out.push_back(pos);
            return true;
        }
        bool unitAnchors(const World&, int, int, std::string_view, std::vector<EffectAnchor>&) const override { return false; }
    } hatch;
    const float x = float(fixToPixel(u.posX)), y = float(fixToPixel(u.posY)), z = float(fixToPixel(u.posZ));
    hatch.pos = {x + 1.f, y - 22.f, 22.f};
    DeathHandLeg leg;
    CHECK(deathHandLeg(w, u, leg, &hatch));
    float xx = 0, yy = 0, hh = 0;
    deathHandPoint(leg, x, y, z, xx, yy, hh);
    CHECK(xx == x && yy == y && hh == z);  // older packs and missing markers
    hatch.building = origin;
    CHECK(deathHandLeg(w, u, leg, &hatch));
    deathHandPoint(leg, x, y, z, xx, yy, hh);
    CHECK(xx == hatch.pos.x && yy == hatch.pos.y && std::abs(hh - 63.79f) < .02f);
    const float release = hh;
    for (float phase : {0.f, .25f, .5f, .75f, 1.f}) {
        deathHandPoint(leg, x, y, z, xx, yy, hh, phase);
        CHECK(std::abs(hh - (59.02f + phase * 4.77f)) < .02f);
    }
    CHECK(std::abs(std::cos(deathHandPitch(leg, y))) < .001f);
    CHECK(deathHandTrailPoint(w, 0, x, y, z, xx, yy, hh, &hatch));
    CHECK(xx == hatch.pos.x && yy == hatch.pos.y && hh < release - 20 && hh > release - 25);
    for (int step = 1; step <= 40; ++step) {
        const float h0 = step == 1 ? release : hh;
        const float y0 = step == 1 ? hatch.pos.y : yy;
        deathHandPoint(leg, x, y - 7.5f * step, z, xx, yy, hh);
        CHECK(hh > h0 && hh < h0 + 8. && yy <= y0 && yy > y0 - 4.);
    }
    CHECK(xx == x && yy == y - 300.f * kDeathHandLean && hh == z + 300.f);
    // A fitted palace releases the missile from a lower point. In Enhanced
    // the anchor height and position already include the camera projection.
    hatch.pos = {x, y - 21.f, 19.95f, .9f};
    CHECK(deathHandLeg(w, u, leg, &hatch));
    deathHandPoint(leg, x, y, z, xx, yy, hh);
    CHECK(std::abs(hh - 57.56f) < .02f && std::abs(deathHandScale(leg, y) - .9f) < .001f);
    hatch.pos = {x, y - 21.f, 15.68f, 1.f};
    CHECK(deathHandLeg(w, u, leg, &hatch));
    auto sprite = deathHandSprite(leg, x, y, z);
    CHECK(std::abs(sprite.heightScale - .7071f) < .001f && std::abs(sprite.y - (y - 66.23f)) < .02f);
    sprite = deathHandSprite(leg, x, y - 110.f, z);
    CHECK(sprite.heightScale == 1.f && sprite.y == y - 110.f - z);
    CHECK(deathHandTrailPoint(w, 0, x, y, z, xx, yy, hh, &hatch, true));
    CHECK(std::abs((yy - hh) - (y - 50.32f)) < .1f);
    Unit dive = u;
    dive.facing = 16;
    CHECK(deathHandLeg(w, dive, leg, &hatch));
    deathHandPoint(leg, x, leg.refY, z, xx, yy, hh);
    CHECK(!leg.climb && xx == x && yy == leg.refY && hh == z);
    CHECK(deathHandPitch(leg, leg.refY) < 0);
}

// group flights: on maps above 255 the ornithopter strike enters ~40 cells from its target (three craft apart) and leaves
// on the map; the Death Hand comes down from 40 rows north of its target; FlyerFade (render only) fades a delivery in and
// out (a ghost after the removal) and does nothing on an original-size map.
void testLargeFlights() {
    lm::Options o;
    o.ais = 0;
    {  // ornithopters
        lm::Game g = lm::game(1024, 1024, o);
        World& w = *g.world;
        const int tx = 600, ty = 500, hx = 100, hy = 480;
        auto count = [&] {
            std::vector<const Unit*> v;
            const Side& s = w.sides()[0];
            for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
                if (w.unitTemplate(s.units[std::size_t(i)]).specialBehavior == behaviour::kOrnithopter) v.push_back(&s.units[std::size_t(i)]);
            return v;
        };
        LargeMapTestAccess::ornithopters(w, 0, hx, hy, tx, ty);
        const auto orn = count();
        CHECK(orn.size() == 3);
        for (std::size_t a = 0; a < orn.size(); ++a) {
            const int ex = orn[a]->posX >> 21, ey = orn[a]->posY >> 21;
            const int d = std::max(std::abs(ex - tx), std::abs(ey - ty));
            if (d < 38 || d > 50) std::fprintf(stderr, "flights: ornithopter %zu enters at %d,%d (target %d,%d)\n", a, ex, ey, tx, ty);
            CHECK(d >= 38 && d <= 50 && ex < tx);  // on the home (west) side
            for (std::size_t b = 0; b < a; ++b) CHECK(orn[b]->posX != orn[a]->posX || orn[b]->posY != orn[a]->posY);
        }
        int gone = -1;
        for (int t = 0; t < 4000 && gone < 0; ++t) {
            w.tick();
            if (count().empty()) gone = t;
            for (const Unit* u : count()) CHECK(w.inBounds(u->posX >> 21, u->posY >> 21));
        }
        if (gone < 0 || gone > 1500) std::fprintf(stderr, "flights: ornithopters gone at tick %d\n", gone);
        CHECK(gone > 0 && gone <= 1500);  // they leave on the map (no flight across it)
        CHECK(flyingUnits(w) == 0 && strayFlyerBits(w) == 0);
    }
    {  // the Death Hand
        lm::Game g = lm::game(1024, 1024, o);
        World& w = *g.world;
        const int palace = buildingType("HARKONNEN PALACE");
        CHECK(palace >= 0);
        if (palace >= 0 && w.addBuilding(0, palace, 300, 700, false) >= 0 && w.sides()[0].primaryBuilding[9] != kNoIndex) {
            const int tx = 700, ty = 300;
            LargeMapTestAccess::deathHand(w, 0, tx, ty);
            const Unit* m = nullptr;
            int maxRowAfterTurn = -1000, turnTick = -1, exploded = -1, minRow = 100000;
            for (int t = 0; t < 2000 && exploded < 0; ++t) {
                m = nullptr;
                const Side& s = w.sides()[0];
                for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
                    if (s.units[std::size_t(i)].flags & unit_flags::kDeathHand) m = &s.units[std::size_t(i)];
                if (!m) {
                    exploded = t;
                    break;
                }
                if (t < 21) CHECK(m->flags & unit_flags::kNotDrawn);
                if (t == 21) {
                    CHECK(!(m->flags & unit_flags::kNotDrawn));
                    auto& primary = w.sides()[0].primaryBuilding[9];
                    const auto fired = primary;
                    checkLaunch(w, *m, fired);
                    primary = kNoIndex;  // the primary palace changed while the missile was hidden
                    checkLaunch(w, *m, fired);
                    primary = fired;
                }
                const int row = (m->posY / 65536) / 32;
                if ((m->facing & 0xff) == 0) minRow = std::min(minRow, row);
                if ((m->facing & 0xff) != 0) {
                    if (turnTick < 0) {
                        turnTick = t;
                        CHECK((m->posX >> 21) == tx && row >= ty - 41 && row <= ty - 38);
                    }
                    maxRowAfterTurn = std::max(maxRowAfterTurn, row);
                }
                w.tick();
            }
            if (exploded < 0 || exploded > 600) std::fprintf(stderr, "flights: Death Hand turn %d exploded %d min row %d\n", turnTick, exploded, minRow);
            CHECK(turnTick > 0 && exploded > turnTick && exploded <= 600);
            CHECK(minRow >= 700 - 40);  // a short climb out of the palace, not to the map's top
            if (maxRowAfterTurn > ty + 3 || std::getenv("D2K_FLIGHTS_LOG")) std::fprintf(stderr, "flights: Death Hand turn %d exploded %d rows %d..%d\n", turnTick, exploded, minRow, maxRowAfterTurn);
            CHECK(maxRowAfterTurn <= ty + 3);  // (the explosion over the target row; the unit then dies)
        }
    }
    {  // FlyerFade: a reinforcement fades in, leaves as a fading ghost
        lm::Game g = lm::game(1024, 1024, o);
        World& w = *g.world;
        const int trike = unitType(w, "TRIKE");
        CHECK(w.orderCheatReinforce(0, {std::uint8_t(trike)}, 0, 500, 500));
        render::FlyerFade fade;
        double now = 1.0;
        fade.update(w, now);  // (the first frame: flyers already there show at once)
        float firstAlpha = -1, maxAlpha = 0, minGhost = 2;
        bool sawGhost = false, ghostGone = false;
        for (int frame = 0; frame < 60 * 120 && !ghostGone; ++frame) {
            if (frame % 3 == 0) w.tick();  // 20 ticks per second at 60 frames
            now += 1.0 / 60.0;
            fade.update(w, now);
            const Side& s = w.sides()[0];
            for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
                if (render::FlyerFade::tracked(s.units[std::size_t(i)])) {
                    const float a = fade.alpha(0, i);
                    if (firstAlpha < 0) firstAlpha = a;
                    maxAlpha = std::max(maxAlpha, a);
                }
            for (const Unit& gu : fade.ghosts()) {
                sawGhost = true;
                CHECK(gu.index >= render::FlyerFade::kGhostIndex);
                minGhost = std::min(minGhost, fade.alpha(gu.side, gu.index));
            }
            if (sawGhost && fade.ghosts().empty()) ghostGone = true;
        }
        if (!(firstAlpha >= 0 && firstAlpha < 0.1f) || !sawGhost || !ghostGone)
            std::fprintf(stderr, "flights: fade first %.2f max %.2f ghost %d gone %d min %.2f\n", double(firstAlpha), double(maxAlpha),
                         int(sawGhost), int(ghostGone), double(minGhost));
        CHECK(firstAlpha >= 0 && firstAlpha < 0.1f && maxAlpha == 1.0f);
        CHECK(sawGhost && ghostGone && minGhost < 0.2f);
    }
    {  // original-size map: nothing tracked
        lm::Game g = lm::game(128, 128, o);
        World& w = *g.world;
        CHECK(w.orderCheatReinforce(0, {std::uint8_t(unitType(w, "TRIKE"))}, 0, 60, 60));
        render::FlyerFade fade;
        double now = 1.0;
        bool allOne = true;
        for (int frame = 0; frame < 60 * 40; ++frame) {
            if (frame % 3 == 0) w.tick();
            now += 1.0 / 60.0;
            fade.update(w, now);
            const Side& s = w.sides()[0];
            for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) allOne = allOne && fade.alpha(0, i) == 1.0f;
            allOne = allOne && fade.ghosts().empty();
        }
        CHECK(allOne);
    }
}

struct Group {
    const char* name;
    std::function<void()> run;
    bool needsData;
};

}  // namespace

int runLargeMapTests(const char* only) {
    const std::string sel = only ? only : "";
    const bool every = sel.empty() || sel == "1" || sel == "all";
    const Group groups[] = {
        {"fixture", testFixture, true},
        {"policy", testPolicy, false},
        {"policy-lobby", testLobbyMapLimit, false},
        {"byte", testByteMapEdges, true},
        {"wide", testWideMapEdges, true},
        {"fog", testFogOnLargeMap, true},
        {"flights", testLargeFlights, true},
        {"move", testMoveOnLargeMap, true},
        {"gate", testTileMap, true},
        {"gate-quick", testSizeGateQuick, true},
        {"probe", probeAiBases, true},
    };
    const int before = failures;
    for (const Group& g : groups) {
        if (!every && std::string(g.name).find(sel) == std::string::npos) continue;
        if (every && std::string(g.name) == "probe") continue;  // development probes only on request
        if (g.needsData && !lm::data()) {
            std::printf("large maps: %s skipped (no game data)\n", g.name);
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        g.run();
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("large maps: %s %.1f s\n", g.name, s);
    }
    return failures - before;
}

// The size gate (docs/large-maps.md "Gates"): D2K_TEST_SIZEGATE=WxH[,ai=original|modern][,map=FILE]. Prints
// SIZEGATE size=WxH ai=<a> ticks=<n> median_us=<x> p99_us=<x> storage_mb=<x> PASS|FAIL
int runSizeGate(const char* spec) {
    if (!lm::data()) {
        std::printf("SIZEGATE needs the game data\n");
        return 1;
    }
    int w = 0, h = 0;
    std::string ai = "original", file;
    {
        const std::string s = spec;
        std::sscanf(s.c_str(), "%dx%d", &w, &h);
        std::size_t p = 0;
        while ((p = s.find(',', p)) != std::string::npos) {
            ++p;
            const std::string kv = s.substr(p, s.find(',', p) - p);
            if (kv.rfind("ai=", 0) == 0) ai = kv.substr(3);
            if (kv.rfind("map=", 0) == 0) file = kv.substr(4);
        }
    }
    if (w <= 0 || h <= 0) {
        std::printf("SIZEGATE: bad size \"%s\"\n", spec);
        return 1;
    }
    const formats::MapFile map = file.empty() ? tileMap(lm::data()->base, w, h) : formats::loadMap(file);
    w = map.width;
    h = map.height;
    const bool modern = ai == "modern";
    const int ticks = std::max(w, h) <= 255 ? 30000 : 60000;
    std::vector<std::string> fails;
    // 1. Skirmish: one human (mpScriptedOrders) and a computer player on every other start spot.
    lm::Options o;
    o.modernAi = modern;
    auto world = lm::factory(map, o)();
    World& g = *world;
    int ais = 0;
    for (int s = 1; s < kMaxSides; ++s) ais += g.ai(s).enabled() ? 1 : 0;
    std::vector<std::uint32_t> us;
    us.reserve(std::size_t(ticks));
    for (int t = 0; t < ticks; ++t) {
        mpScriptedOrders(g, 0, std::uint32_t(t));
        const auto t0 = std::chrono::steady_clock::now();
        g.tick();
        us.push_back(std::uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()));
        if (t == 12000)
            for (int s = 1; s < kMaxSides; ++s) {
                if (!g.ai(s).enabled()) continue;
                const Side& S = g.sides()[std::size_t(s)];
                std::printf("  tick 12000 side %d: built %d buildings, %d units\n", s, S.buildingsBuilt, S.unitsBuilt);
                if (S.buildingsBuilt < 4 || S.unitsBuilt < 3) fails.push_back("side " + std::to_string(s) + " did not build by 12000");
            }
        if (t % 5000 == 4999) {
            std::printf("  tick %d: units lost %d\n", t + 1, unitsLost(g));
            std::fflush(stdout);
        }
    }
    int buildingsLost = 0;
    for (const Side& S : g.sides()) buildingsLost = std::max(buildingsLost, S.buildingsLost);
    if (unitsLost(g) < 10) fails.push_back("fewer than 10 units lost (" + std::to_string(unitsLost(g)) + ")");
    if (buildingsLost < 1) fails.push_back("no building lost");
    if (const int ph = phantomVehicleCells(g)) fails.push_back(std::to_string(ph) + " vehicle bits without a vehicle");
    if (ais < 1) fails.push_back("no computer player");
    std::vector<std::uint32_t> sorted = us;
    std::sort(sorted.begin(), sorted.end());
    const std::uint32_t median = sorted[sorted.size() / 2], p99 = sorted[sorted.size() * 99 / 100];
    world.reset();
    // 2. and 3.
    std::string why;
    if (!gateRoundTripAndLockstep(map, modern, 3000, why)) fails.push_back(why);
    // 4.
    if (p99 > 20000) fails.push_back("p99 tick " + std::to_string(p99) + " us");
    const double storageMb = double(std::size_t(w) * std::size_t(h) * sizeof(Cell)) / (1024.0 * 1024.0);
    for (const auto& f : fails) std::printf("  FAIL: %s\n", f.c_str());
    std::printf("SIZEGATE size=%dx%d ai=%s ticks=%d median_us=%u p99_us=%u storage_mb=%.1f %s\n", w, h, ai.c_str(), ticks,
                median, p99, storageMb, fails.empty() ? "PASS" : "FAIL");
    return fails.empty() ? 0 : 1;
}
