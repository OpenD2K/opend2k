// Multiplayer replays and saves (game/replay.hpp, docs/multiplayer.md "Saves and replays").

#include "game/replay.hpp"

#include "game/savegame.hpp"

#include <algorithm>

namespace d2k::game {

namespace {
constexpr char kReplayMagic[8] = {'D', '2', 'K', 'R', 'E', 'P', 'L', 'Y'};
constexpr char kMpSaveMagic[8] = {'D', '2', 'K', 'M', 'P', 'S', 'A', 'V'};
constexpr std::uint32_t kMpSaveVersion = 1;

bool hasMagic(std::span<const std::uint8_t> d, const char (&m)[8]) {
    return d.size() >= 8 && std::equal(m, m + 8, d.begin(), [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
}
}  // namespace

bool applyMpRecord(World& w, const MpRecord& r) {
    if (r.side >= kMaxSides || !w.isHuman(r.side)) return false;
    if (r.kind == MpRecord::Surrender) w.surrender(r.side);
    else if (r.kind == MpRecord::AiTakeover) w.aiTakeover(r.side);
    else return false;
    return true;
}

void runMpTick(World& w, std::span<const MpRecord> records, std::vector<World::Order> orders) {
    for (const MpRecord& r : records) applyMpRecord(w, r);
    w.injectOrders(std::move(orders));
    w.tick();
}

std::vector<std::uint8_t> encodeReplay(const Replay& r) {
    SaveWriter w;
    w.bytes(kReplayMagic, 8);
    w.u32(kReplayVersion);
    w.str(r.title);
    w.i64(r.savedAt);
    w.i32(r.recordedBy);
    const auto start = encodeStart(r.start);
    w.u32(static_cast<std::uint32_t>(start.size()));
    w.bytes(start.data(), start.size());
    w.u32(r.startWorldVersion);
    w.u32(static_cast<std::uint32_t>(r.startWorld.size()));
    w.bytes(r.startWorld.data(), r.startWorld.size());
    w.u32(static_cast<std::uint32_t>(r.orders.size()));
    for (const StampedOrder& o : r.orders) {
        w.u32(o.tick);
        w.u8(o.side);
        w.u8(o.player);
        w.u32(o.seq);
        writeOrder(w, o.order);
    }
    w.u32(static_cast<std::uint32_t>(r.records.size()));
    for (const MpRecord& c : r.records) {
        w.u32(c.tick);
        w.u8(c.player);
        w.u8(c.kind);
        w.u8(c.side);
    }
    w.u32(static_cast<std::uint32_t>(r.hashes.size()));
    for (const auto& [t, h] : r.hashes) {
        w.u32(t);
        w.u64(h);
    }
    w.u32(r.endTick);
    w.u64(r.endHash);
    const std::uint64_t sum = fnv1a64(w.data());
    w.u64(sum);
    return std::move(w.data());
}

Replay decodeReplay(std::span<const std::uint8_t> data) {
    if (!hasMagic(data, kReplayMagic)) throw SaveError("not an OpenD2K replay");
    if (data.size() < 16) throw SaveError("replay truncated");
    {
        SaveReader tail(data.subspan(data.size() - 8));
        if (tail.u64() != fnv1a64(data.first(data.size() - 8))) throw SaveError("replay checksum mismatch");
    }
    SaveReader r(data.first(data.size() - 8));
    r.take(8);
    if (r.u32() != kReplayVersion) throw SaveError("replay of another version");
    Replay out;
    out.title = r.str();
    out.savedAt = r.i64();
    out.recordedBy = r.i32();
    const std::uint32_t ns = r.u32();
    out.start = decodeStart(r.take(ns));
    out.startWorldVersion = r.u32();
    const std::uint32_t nw = r.u32();
    const auto world = r.take(nw);
    out.startWorld.assign(world.begin(), world.end());
    const std::uint32_t no = r.u32();
    if (no > (1u << 26)) throw SaveError("replay: bad order count");
    out.orders.reserve(no);
    for (std::uint32_t i = 0; i < no; ++i) {
        StampedOrder o;
        o.tick = r.u32();
        o.side = r.u8();
        o.player = r.u8();
        o.seq = r.u32();
        o.order = readOrder(r);
        if (o.side >= kMaxSides || o.order.side != o.side) throw SaveError("replay: bad order side");
        out.orders.push_back(std::move(o));
    }
    const std::uint32_t nr = r.u32();
    if (nr > (1u << 20)) throw SaveError("replay: bad record count");
    for (std::uint32_t i = 0; i < nr; ++i) {
        MpRecord c;
        c.tick = r.u32();
        c.player = r.u8();
        c.kind = r.u8();
        c.side = r.u8();
        out.records.push_back(c);
    }
    const std::uint32_t nh = r.u32();
    if (nh > (1u << 24)) throw SaveError("replay: bad hash count");
    for (std::uint32_t i = 0; i < nh; ++i) {
        const std::uint32_t t = r.u32();
        out.hashes.emplace_back(t, r.u64());
    }
    out.endTick = r.u32();
    out.endHash = r.u64();
    if (!r.atEnd()) throw SaveError("replay: trailing data");
    return out;
}

ReplayPlayer::ReplayPlayer(const Replay& r) : r_(r), endTick_(r.endTick) {
    stream_.add(r.orders);
}

void ReplayPlayer::step(World& w) {
    const std::uint32_t T = w.gameTicks() + 1;
    std::vector<MpRecord> recs;
    while (nextRecord_ < r_.records.size() && r_.records[nextRecord_].tick < T) ++nextRecord_;  // (stale: never)
    while (nextRecord_ < r_.records.size() && r_.records[nextRecord_].tick == T) recs.push_back(r_.records[nextRecord_++]);
    runMpTick(w, recs, stream_.ordersFor(T));
    stream_.dropBefore(T + 1);
    while (nextHash_ < r_.hashes.size() && r_.hashes[nextHash_].first < w.gameTicks()) ++nextHash_;
    if (nextHash_ < r_.hashes.size() && r_.hashes[nextHash_].first == w.gameTicks()) {
        ++checks_;
        if (worldSyncHash(w) != r_.hashes[nextHash_].second) {
            if (mismatches_++ == 0) firstMismatch_ = w.gameTicks();
        }
        ++nextHash_;
    }
}

bool ReplayPlayer::endMatches(const World& w) const {
    return r_.endHash == 0 || (w.gameTicks() == endTick_ && worldSyncHash(w) == r_.endHash);
}

ReplayCheck verifyReplay(World& w, const Replay& r) {
    ReplayCheck c;
    ReplayPlayer p(r);
    while (!p.done(w)) p.step(w);
    c.ticks = w.gameTicks();
    c.checks = p.checks();
    c.mismatches = p.mismatches();
    c.firstMismatch = p.firstMismatch();
    c.finalHash = worldSyncHash(w);
    c.ok = c.mismatches == 0 && p.endMatches(w);
    return c;
}

// --- multiplayer saves -----------------------------------------------------------------------------------

std::uint64_t mpSaveContentHash(const MpStart& resume, std::span<const std::uint8_t> worldSection) {
    MpStart s = resume;
    s.saveHash = 0;  // (the lobby writes it into the start it sends)
    for (MpPlayer& p : s.players) p.name.clear();  // names may change when the game is resumed
    std::vector<std::uint8_t> bytes = encodeStart(s);
    bytes.insert(bytes.end(), worldSection.begin(), worldSection.end());
    return fnv1a64(bytes);
}

std::vector<std::uint8_t> encodeMpSave(const MpStart& resume, const std::vector<std::uint8_t>& saveFile) {
    SaveWriter w;
    w.bytes(kMpSaveMagic, 8);
    w.u32(kMpSaveVersion);
    const auto start = encodeStart(resume);
    w.u32(static_cast<std::uint32_t>(start.size()));
    w.bytes(start.data(), start.size());
    w.u32(static_cast<std::uint32_t>(saveFile.size()));
    w.bytes(saveFile.data(), saveFile.size());
    return std::move(w.data());
}

bool isMpSave(std::span<const std::uint8_t> data) { return hasMagic(data, kMpSaveMagic); }

MpSave decodeMpSave(std::span<const std::uint8_t> data) {
    if (!isMpSave(data)) throw SaveError("not an OpenD2K multiplayer save");
    SaveReader r(data);
    r.take(8);
    if (r.u32() != kMpSaveVersion) throw SaveError("multiplayer save of another version");
    MpSave out;
    const std::uint32_t ns = r.u32();
    out.start = decodeStart(r.take(ns));
    const std::uint32_t nf = r.u32();
    const auto file = r.take(nf);
    out.file.assign(file.begin(), file.end());
    if (!r.atEnd()) throw SaveError("multiplayer save: trailing data");
    std::span<const std::uint8_t> world;
    (void)readSaveFile(out.file, world);  // checks the inner file (magic, version, checksum)
    out.contentHash = mpSaveContentHash(out.start, world);
    return out;
}

}  // namespace d2k::game
