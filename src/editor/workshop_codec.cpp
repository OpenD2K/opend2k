#include "editor/workshop.hpp"

#include "editor/workshop_text.hpp"
#include "formats/deflate.hpp"
#include "formats/json.hpp"
#include "formats/mis_image.hpp"
#include "game/map_policy.hpp"
#include "mapgen/mapgen.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace d2k::editor::workshop {
namespace {

using formats::json::quote;
using formats::json::Value;
using Mis = formats::MisImage;
constexpr std::string_view kMagic = "D2KWORK2", kOldMagic = "D2KWORK1";
constexpr std::size_t kPrefix = 16, kOldPrefix = 12, kOldPackage = 16 * kMiB;
constexpr std::size_t kExtEvents = Mis::kSize + 4 +
    (formats::kMisExtMaxConditions - formats::kMisOrigConditions) * formats::kMisConditionSize;
constexpr std::size_t kMaxMis = kExtEvents +
    (formats::kMisExtMaxEvents - formats::kMisOrigEvents) * formats::kMisEventSize;
constexpr std::size_t kMinMap = 4 + std::size_t(kMinSide) * kMinSide * 4, kMaxMap = 4 + std::size_t(game::kFlatMapMax) * game::kFlatMapMax * 4;

// The messages are the website's own where it has one for the same reason (lang/*/workshop.php "errors").
constexpr const char* kInvalid = "This file is damaged or was not made by the OpenD2K editor. Export it again.";
constexpr const char* kTooLarge = "This file is too large.";
constexpr const char* kStart = "A start position has no room for a base, or the map has too few or more than eight of them.";

struct Refused : std::runtime_error {
    Place place;
    explicit Refused(const char* message, Place where = {}) : std::runtime_error(message), place(where) {}
};
void require(bool b, const char* message = kInvalid, Place place = {}) {
    if (!b) throw Refused(message, place);
}

// Runs `work`; a refusal becomes the error and its place.
template <class Work> bool guarded(std::string& error, Place* place, Work work) {
    error.clear();
    if (place) *place = {};
    try {
        work();
        return true;
    } catch (const Refused& e) {
        error = e.what();
        if (place) *place = e.place;
    } catch (const std::exception&) {
        error = kInvalid;
    }
    return false;
}

void requireText(TextFault fault, Place place) { require(fault == TextFault::None, textFaultMessage(fault), place); }

void checkTexts(const Package& p) {
    requireText(checkTitle(p.title), {-1, "Title of the creation"});
    requireText(checkText(p.author, kAuthorBytes), {-1, "Author"});
    requireText(checkText(p.description, kProseBytes, true), {-1, "Description"});
    require(!hasLink(p.title), textFaultMessage(TextFault::Link), {-1, "Title of the creation"});
    require(!hasLink(p.author), textFaultMessage(TextFault::Link), {-1, "Author"});
    require(!hasLink(p.description), textFaultMessage(TextFault::Link), {-1, "Description"});
    for (int i = 0; i < int(p.chapters.size()); ++i)
        for (int l = 0; l < kTextLanguages; ++l) {
            const Text& t = p.chapters[std::size_t(i)].texts[std::size_t(l)];
            requireText(l ? checkText(t.title, kTitleBytes) : checkTitle(t.title), {i, "Mission title", l});
            requireText(checkText(t.briefing, kProseBytes, true), {i, "Briefing", l});
            requireText(checkText(t.coop, kProseBytes, true), {i, "Co-op briefing", l});
            require(t.messages.size() <= 1024, "This text is too long. Please shorten it.", {i, "Messages", l});
            for (const auto& [id, text] : t.messages) {
                require(id >= 0);
                requireText(checkText(text, kMessageBytes), {i, "Messages", l});
            }
        }
}

// A file of a test version. Uploading or exporting it asks for the full rules (encode).
void checkOldTexts(const Package& p) {
    require(plainText(p.title, kTitleBytes) && plainText(p.author, kAuthorBytes) && plainText(p.description, kProseBytes, true));
    for (const auto& c : p.chapters)
        for (const Text& t : c.texts) {
            require(plainText(t.title, kTitleBytes) && plainText(t.briefing, kProseBytes, true) && plainText(t.coop, kProseBytes, true));
            for (const auto& [id, text] : t.messages) require(id >= 0 && plainText(text, kMessageBytes));
        }
}

std::size_t unpackedLimit(Kind k) { return k == Kind::Campaign ? kMaxCampaign : kMaxSingle; }

// Everything but the records and the texts.
void checkStory(const Package& p) {
    const auto n = p.chapters.size();
    require(n > 0 && n <= kMaxChapters && (p.kind == Kind::Campaign || n == 1), "Choose one to 64 missions.");
    require(p.cover >= 0 && p.cover < int(n) && p.palette >= 0 && p.palette < 4);
    std::vector<bool> reached(n);
    reached[0] = true;
    std::size_t bytes = 0;
    for (int i = 0; i < int(n); ++i) {
        const auto& c = p.chapters[std::size_t(i)];
        require(reached[std::size_t(i)], "Every mission needs a route from the first one.", {i});
        std::set<int> unique;
        for (int v : c.next) {
            require(i < v && v < int(n) && unique.insert(v).second, "Routes must lead to later missions.", {i});
            reached[std::size_t(v)] = true;
        }
        require(c.side >= 0 && c.side < 8 && (p.kind == Kind::Map ? c.players >= 2 && c.players <= 8 : c.players == 1));
        require(c.mapBytes >= kMinMap && c.mapBytes <= kMaxMap && c.misBytes >= Mis::kSize && c.misBytes <= kMaxMis);
        bytes += c.mapBytes + c.misBytes;
        require(bytes <= unpackedLimit(p.kind), kTooLarge);
    }
}

int word(const Bytes& b, std::size_t off) { return b[off] | b[off + 1] << 8; }

// Room for a 3 x 3 construction yard on plain rock at the start or one cell beside it, as the website asks.
bool deployable(const Bytes& map, int w, int h, int x, int y) {
    const auto rock = [&](int cx, int cy) {
        for (int i = 0; i < 9; ++i)
            if (terrainClass(std::uint16_t(word(map, 4 + 4 * (std::size_t(cy + i / 3 - 1) * std::size_t(w) + std::size_t(cx + i % 3 - 1))))) != 'r')
                return false;
        return true;
    };
    for (int i = 0; i < 9; ++i) {
        const int cx = x + i % 3 - 1, cy = y + i / 3 - 1;
        if (cx >= 1 && cy >= 2 && cx < w - 2 && cy < h - 2 && rock(cx, cy)) return true;
    }
    return false;
}

// The areas that must be empty: {offset, length}. The counts must be valid.
std::vector<std::pair<std::size_t, std::size_t>> unusedAreas(const Bytes& mis) {
    constexpr std::size_t events = formats::kMisOrigEvents, conditions = formats::kMisOrigConditions;
    constexpr std::size_t eventSize = formats::kMisEventSize, conditionSize = formats::kMisConditionSize;
    const bool extended = mis.size() > Mis::kSize;
    const auto ne = std::size_t(extended ? word(mis, Mis::kSize) : mis[Mis::kCountsOff]);
    const auto nc = std::size_t(extended ? word(mis, Mis::kSize + 2) : mis[Mis::kCountsOff + 1]);
    std::vector<std::pair<std::size_t, std::size_t>> out{{40, 40}, {67374, Mis::kSize - 67374}};
    // The computer player's groups: the game fills them itself while it plays.
    for (std::size_t s = 0; s < 8; ++s) out.push_back({Mis::kAiOff + s * formats::kMisAiSegmentSize + 44, 3808});
    const auto from = [&](std::size_t at, std::size_t end) { if (at < end) out.push_back({at, end - at}); };
    from(Mis::kEventsOff + std::min(ne, events) * eventSize, Mis::kEventsOff + events * eventSize);
    from(Mis::kConditionsOff + std::min(nc, conditions) * conditionSize, Mis::kConditionsOff + conditions * conditionSize);
    for (const std::size_t name : {Mis::kTilesetOff, Mis::kTileAtrOff}) {
        std::size_t n = 0;
        while (n < Mis::kNameField && mis[name + n]) ++n;
        from(name + n, name + Mis::kNameField);
    }
    if (extended) {
        from(Mis::kSize + 4 + (nc > conditions ? nc - conditions : 0) * conditionSize, std::min(mis.size(), kExtEvents));
        from(kExtEvents + (ne > events ? ne - events : 0) * eventSize, mis.size());
    }
    return out;
}

void checkCounts(const Bytes& mis) {
    require(mis.size() == Mis::kSize || (mis.size() >= Mis::kSize + 4 && mis.size() <= kMaxMis));
    require(mis[Mis::kCountsOff] <= formats::kMisOrigEvents && mis[Mis::kCountsOff + 1] <= formats::kMisOrigConditions);
    if (mis.size() > Mis::kSize) {
        const int ne = word(mis, Mis::kSize), nc = word(mis, Mis::kSize + 2);
        require(ne <= formats::kMisExtMaxEvents && nc <= formats::kMisExtMaxConditions);
        if (ne > formats::kMisOrigEvents)
            require(mis.size() >= kExtEvents + std::size_t(ne - formats::kMisOrigEvents) * formats::kMisEventSize);
        if (nc > formats::kMisOrigConditions)
            require(mis.size() >= Mis::kSize + 4 + std::size_t(nc - formats::kMisOrigConditions) * formats::kMisConditionSize);
    }
}

// Verify before allocating a map or passing the mission to the game. Map dimensions and terrain
// are authoritative only in the records. The package cannot name files or supply a custom tileset.
// `old`: a file of a test version, which knew neither the empty areas nor the room at the starts.
void checkRecords(const Records& r, Kind k, Chapter& derived, bool old = false) {
    require(r.map.size() >= 4);
    const int w = word(r.map, 0), h = word(r.map, 2);
    require(std::min(w, h) >= kMinSide && std::max(w, h) <= game::kFlatMapMax &&
            r.map.size() == 4 + std::size_t(w) * std::size_t(h) * 4);
    int starts = 0;
    for (std::size_t i = 4; i < r.map.size(); i += 4) {
        require((word(r.map, i) & 4095) < 800);
        if (word(r.map, i + 2) != 23 || k != Kind::Map) continue;
        const int cell = int((i - 4) / 4), x = cell % w, y = cell / w;
        require(++starts <= kMaxStarts && (old || deployable(r.map, w, h, x, y)), kStart, {0, "", 0, x, y});
    }
    if (k == Kind::Map) require(starts >= derived.players, kStart);
    checkCounts(r.mis);
    if (!old)
        for (const auto& [at, n] : unusedAreas(r.mis))
            require(std::all_of(r.mis.begin() + std::ptrdiff_t(at), r.mis.begin() + std::ptrdiff_t(at + n), [](auto b) { return b == 0; }));
    const auto m = formats::parseMis(r.mis);
    mapgen::Tileset t{};
    require(mapgen::tilesetByName(m.tileset, t) && m.tileset == mapgen::tilesetFile(t) &&
            m.tileAttributes == mapgen::tilesetAttributes(t), "Choose a standard tileset.");
    for (std::uint8_t house : m.houseId) require(house < formats::kMaxSides);
    derived.width = w;
    derived.height = h;
    derived.terrain = m.tileset;
}

std::string header(const Package& p) {
    std::string s = "{\"kind\":" + quote(kindId(p.kind)) + ",\"title\":" + quote(p.title) +
                    ",\"author\":" + quote(p.author) + ",\"description\":" + quote(p.description) +
                    ",\"cover\":" + std::to_string(p.cover) + ",\"palette\":" + std::to_string(p.palette) + ",\"chapters\":[";
    for (const auto& c : p.chapters) {
        if (&c != &p.chapters.front()) s += ',';
        s += "{\"map\":" + std::to_string(c.mapBytes) + ",\"mis\":" + std::to_string(c.misBytes) +
             ",\"packed\":" + std::to_string(c.packed.size()) +
             ",\"side\":" + std::to_string(c.side) + ",\"players\":" + std::to_string(c.players) +
             ",\"basic\":" + (c.basic ? "true" : "false") + ",\"next\":[";
        for (std::size_t n = 0; n < c.next.size(); ++n) {
            if (n) s += ',';
            s += std::to_string(c.next[n]);
        }
        s += "],\"texts\":[";
        for (const auto& t : c.texts) {
            if (&t != &c.texts.front()) s += ',';
            s += "{\"title\":" + quote(t.title) + ",\"briefing\":" + quote(t.briefing) +
                 ",\"coop\":" + quote(t.coop) + ",\"messages\":[";
            for (const auto& [id, value] : t.messages) {
                if (s.back() == ']') s += ',';
                s += "[" + std::to_string(id) + ',' + quote(value) + ']';
            }
            s += "]}";
            require(s.size() < kMaxHeader, kTooLarge);
        }
        s += "]}";
    }
    return s + "]}";
}

const Value& get(const Value& object, const char* name, Value::Kind kind) {
    const auto* v = formats::json::field(object, name);
    require(v && v->kind == kind);
    return *v;
}

int number(const Value& v) {
    require(v.kind == Value::Number && v.num >= 0 && v.num <= std::numeric_limits<int>::max() && std::floor(v.num) == v.num);
    return int(v.num);
}
int integer(const Value& o, const char* k) { return number(get(o, k, Value::Number)); }
const std::string& text(const Value& o, const char* k) { return get(o, k, Value::String).str; }

// The header's fields. Texts, sizes and routes are checked before anything is unpacked.
void parseHeader(const Value& root, Package& p, bool old) {
    require(root.obj.size() == 7 && parseKind(text(root, "kind"), p.kind));
    p.title = text(root, "title");
    p.author = text(root, "author");
    p.description = text(root, "description");
    p.cover = integer(root, "cover");
    p.palette = integer(root, "palette");
    const auto& list = get(root, "chapters", Value::Array).arr;
    require(!list.empty() && list.size() <= kMaxChapters);
    for (const auto& v : list) {
        require(v.obj.size() == (old ? 7u : 8u));
        auto& c = p.chapters.emplace_back();
        c.mapBytes = std::size_t(integer(v, "map"));
        c.misBytes = std::size_t(integer(v, "mis"));
        c.side = integer(v, "side");
        c.players = integer(v, "players");
        c.basic = get(v, "basic", Value::Bool).b;
        for (const auto& target : get(v, "next", Value::Array).arr) c.next.push_back(number(target));
        const auto& strings = get(v, "texts", Value::Array).arr;
        require(strings.size() == kTextLanguages);
        for (int i = 0; i < kTextLanguages; ++i) {
            const Value& r = strings[std::size_t(i)];
            require(r.obj.size() == 4);
            auto& t = c.texts[std::size_t(i)];
            t.title = text(r, "title");
            t.briefing = text(r, "briefing");
            t.coop = text(r, "coop");
            for (const auto& pair : get(r, "messages", Value::Array).arr) {
                require(pair.arr.size() == 2 && pair.arr[1].kind == Value::String);
                require(t.messages.emplace(number(pair.arr[0]), pair.arr[1].str).second);
            }
        }
    }
    checkStory(p);
    old ? checkOldTexts(p) : checkTexts(p);
}

std::uint32_t dword(std::span<const std::uint8_t> b, std::size_t at) {
    return b[at] | std::uint32_t(b[at + 1]) << 8 | std::uint32_t(b[at + 2]) << 16 | std::uint32_t(b[at + 3]) << 24;
}
void put(Bytes& out, std::size_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(std::uint8_t(v >> (8 * i)));
}

Bytes joined(const Records& r) {
    Bytes b;
    b.reserve(r.map.size() + r.mis.size());
    b.insert(b.end(), r.map.begin(), r.map.end());
    b.insert(b.end(), r.mis.begin(), r.mis.end());
    return b;
}
}  // namespace

void clearUnused(Bytes& mis) {
    if (mis.size() < Mis::kSize) return;
    if (mis.size() > Mis::kSize && mis.size() < Mis::kSize + 4) return;
    for (const auto& [at, n] : unusedAreas(mis)) std::fill_n(mis.begin() + std::ptrdiff_t(at), n, std::uint8_t(0));
}

bool pack(Chapter& c, Kind kind, Bytes map, Bytes mis, std::string& error, Place* place) {
    return guarded(error, place, [&] {
        checkCounts(mis);
        Records r{std::move(map), std::move(mis)};
        clearUnused(r.mis);
        checkRecords(r, kind, c);
        c.mapBytes = r.map.size();
        c.misBytes = r.mis.size();
        c.packed = formats::packZlib(joined(r));
    });
}

Records unpack(const Chapter& c) {
    Bytes all;
    if (c.packed.empty() || !formats::unpackZlib(c.packed, c.mapBytes + c.misBytes, all)) return {};
    Records r;
    r.mis.assign(all.begin() + std::ptrdiff_t(c.mapBytes), all.end());
    all.resize(c.mapBytes);
    r.map = std::move(all);
    return r;
}

bool encode(const Package& p, Bytes& out, std::string& error, Place* place) {
    out.clear();
    return guarded(error, place, [&] {
        checkStory(p);
        checkTexts(p);
        std::size_t body = 0, total = 0;
        for (const auto& c : p.chapters) {
            require(!c.packed.empty());
            body += c.packed.size();
            total += c.mapBytes + c.misBytes;
        }
        const auto json = header(p);
        require(json.size() <= kMaxHeader && kPrefix + json.size() + body <= kMaxPackage, kTooLarge);
        out.reserve(kPrefix + json.size() + body);
        out.insert(out.end(), kMagic.begin(), kMagic.end());
        put(out, json.size());
        put(out, total);
        out.insert(out.end(), json.begin(), json.end());
        for (const auto& c : p.chapters) out.insert(out.end(), c.packed.begin(), c.packed.end());
    });
}

bool inspect(Chapter& c, Kind kind, std::string& error) {
    return guarded(error, nullptr, [&] { if (!c.width) checkRecords(unpack(c), kind, c); });
}

bool isOldFormat(std::span<const std::uint8_t> bytes) {
    return bytes.size() > kOldPrefix && std::equal(kOldMagic.begin(), kOldMagic.end(), bytes.begin());
}

bool decode(std::span<const std::uint8_t> bytes, Package& out, std::string& error, bool coverOnly) {
    return guarded(error, nullptr, [&] {
        const bool old = isOldFormat(bytes);
        const std::size_t prefix = old ? kOldPrefix : kPrefix;
        require(bytes.size() <= (old ? kOldPackage : kMaxPackage), kTooLarge);
        require(bytes.size() > prefix && (old || std::equal(kMagic.begin(), kMagic.end(), bytes.begin())));
        const std::size_t n = dword(bytes, 8), total = old ? 0 : dword(bytes, 12);
        require(n > 0 && n <= kMaxHeader && n <= bytes.size() - prefix);
        require(total <= kMaxCampaign, kTooLarge);
        Value root;
        std::string detail;
        require(formats::json::parse(std::string(reinterpret_cast<const char*>(bytes.data() + prefix), n), root, detail));
        Package p;
        parseHeader(root, p, old);
        auto body = bytes.subspan(prefix + n);
        const auto& list = get(root, "chapters", Value::Array).arr;
        // All sizes first, then one chapter at a time. Its unpacked records are gone before the next one.
        std::vector<std::size_t> sizes;
        std::size_t sum = 0, unpacked = 0;
        for (std::size_t i = 0; i < p.chapters.size(); ++i) {
            const auto& c = p.chapters[i];
            sizes.push_back(old ? c.mapBytes + c.misBytes : std::size_t(integer(list[i], "packed")));
            require(sizes.back() >= 8 && sizes.back() <= body.size() - sum);
            sum += sizes.back();
            unpacked += c.mapBytes + c.misBytes;
        }
        require(sum == body.size() && (old || unpacked == total));
        root = {};
        for (std::size_t i = 0; i < p.chapters.size(); ++i) {
            auto& c = p.chapters[i];
            const auto part = body.first(sizes[i]);
            body = body.subspan(sizes[i]);
            Records r;
            if (old) {
                r.map.assign(part.begin(), part.begin() + std::ptrdiff_t(c.mapBytes));
                r.mis.assign(part.begin() + std::ptrdiff_t(c.mapBytes), part.end());
                checkCounts(r.mis);
                clearUnused(r.mis);
                c.packed = formats::packZlib(joined(r));
            } else {
                c.packed.assign(part.begin(), part.end());
                if (!coverOnly || int(i) == p.cover) r = unpack(c);
            }
            if (!coverOnly || int(i) == p.cover) checkRecords(r, p.kind, c, old);
        }
        out = std::move(p);
    });
}

}  // namespace d2k::editor::workshop
