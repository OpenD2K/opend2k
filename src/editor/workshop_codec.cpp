#include "editor/workshop.hpp"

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
constexpr std::string_view kMagic = "D2KWORK1";
constexpr std::size_t kPrefix = 12;
constexpr std::size_t kExtEvents = Mis::kSize + 4 +
    (formats::kMisExtMaxConditions - formats::kMisOrigConditions) * formats::kMisConditionSize;
constexpr std::size_t kMaxMis = kExtEvents +
    (formats::kMisExtMaxEvents - formats::kMisOrigEvents) * formats::kMisEventSize;

void require(bool b, const char* message = "Invalid workshop package.") {
    if (!b) throw std::runtime_error(message);
}

}  // namespace

// Strings go to SDL and some of them to an INI value. Reject non-scalar UTF-8, NUL and layout controls.
// Only long descriptions and briefings may have line breaks (gameFiles converts those to underscores).
bool validText(std::string_view s, std::size_t limit, bool lines) {
    if (s.size() > limit) return false;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i++]);
        if (b < 128) {
            if ((b < 32 && !(lines && b == '\n')) || b == 127) return false;
            continue;
        }
        if (b < 0xc2 || b > 0xf4) return false;
        const int n = b < 0xe0 ? 1 : b < 0xf0 ? 2 : 3;
        if (i + n > s.size()) return false;
        const auto second = static_cast<unsigned char>(s[i]);
        if ((b == 0xe0 && second < 0xa0) || (b == 0xed && second >= 0xa0) ||
            (b == 0xf0 && second < 0x90) || (b == 0xf4 && second >= 0x90)) return false;
        for (int j = 0; j < n; ++j) if ((s[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}

namespace {

bool heading(const std::string& s) { return validText(s, 160) && s.find_first_not_of(' ') != std::string::npos; }

void checkStory(const Package& p) {
    const auto n = p.chapters.size();
    require(n > 0 && n <= kMaxChapters && (p.kind == Kind::Campaign || n == 1), "Choose one to 64 missions.");
    require(p.cover >= 0 && p.cover < int(n) && p.palette >= 0 && p.palette < 4);
    require(heading(p.title) && validText(p.author, 120) && validText(p.description, 8192, true),
            "Check the workshop title, author and description.");
    std::vector<bool> reached(n);
    reached[0] = true;
    std::size_t bytes = 0;
    for (int i = 0; i < int(n); ++i) {
        const auto& c = p.chapters[i];
        require(reached[i], "Every mission needs a route from the first one.");
        std::set<int> unique;
        for (int v : c.next) {
            require(i < v && v < int(n) && unique.insert(v).second, "Routes must lead to later missions.");
            reached[v] = true;
        }
        require(c.side >= 0 && c.side < 8 && (p.kind == Kind::Map ? c.players >= 2 && c.players <= 8 : c.players == 1));
        require(heading(c.texts[0].title), "A mission needs a title.");
        for (const Text& t : c.texts) {
            require(validText(t.title, 160) && validText(t.briefing, 8192, true) && validText(t.coop, 8192, true),
                    "Check the mission titles and briefings.");
            require(t.messages.size() <= 1024);
            for (const auto& [id, text] : t.messages) require(id >= 0 && validText(text, 4096));
        }
        bytes += c.map.size() + c.mis.size();
        require(bytes <= kMaxPackage, "The package is too large.");
    }
}

int word(const Bytes& b, std::size_t off) { return b[off] | b[off + 1] << 8; }

// Verify before allocating a map or passing the mission to the game. Map dimensions and terrain
// are authoritative only in the records. The package cannot name files or supply a custom tileset.
void checkRecords(const Chapter& c, Kind k, Chapter* derived) {
    require(c.map.size() >= 4);
    const int w = word(c.map, 0), h = word(c.map, 2);
    require(std::min(w, h) >= kMinSide && std::max(w, h) <= game::kFlatMapMax &&
            c.map.size() == 4 + std::size_t(w) * h * 4, "Invalid map dimensions or length.");
    int starts = 0;
    for (std::size_t i = 4; i < c.map.size(); i += 4) {
        require((word(c.map, i) & 4095) < 800, "Invalid terrain tile.");
        starts += word(c.map, i + 2) == 23;
    }
    if (k == Kind::Map) require(starts >= c.players && starts <= 8, "Check the start positions.");
    require(c.mis.size() == Mis::kSize || (c.mis.size() >= Mis::kSize + 4 && c.mis.size() <= kMaxMis));
    require(c.mis[Mis::kCountsOff] <= formats::kMisOrigEvents &&
            c.mis[Mis::kCountsOff + 1] <= formats::kMisOrigConditions);
    if (c.mis.size() > Mis::kSize) {
        const int ne = word(c.mis, Mis::kSize), nc = word(c.mis, Mis::kSize + 2);
        require(ne <= formats::kMisExtMaxEvents && nc <= formats::kMisExtMaxConditions);
        if (ne > formats::kMisOrigEvents)
            require(c.mis.size() >= kExtEvents + (ne - formats::kMisOrigEvents) * formats::kMisEventSize);
        if (nc > formats::kMisOrigConditions)
            require(c.mis.size() >= Mis::kSize + 4 + (nc - formats::kMisOrigConditions) * formats::kMisConditionSize);
    }
    const auto m = formats::parseMis(c.mis);
    mapgen::Tileset t{};
    require(mapgen::tilesetByName(m.tileset, t) && m.tileset == mapgen::tilesetFile(t) &&
            m.tileAttributes == mapgen::tilesetAttributes(t), "Choose a standard tileset.");
    for (std::uint8_t house : m.houseId) require(house < formats::kMaxSides, "Invalid house in mission.");
    if (derived) {
        derived->width = w;
        derived->height = h;
        derived->terrain = m.tileset;
    }
}

std::string header(const Package& p) {
    std::string s = "{\"kind\":" + quote(kindId(p.kind)) + ",\"title\":" + quote(p.title) +
                    ",\"author\":" + quote(p.author) + ",\"description\":" + quote(p.description) +
                    ",\"cover\":" + std::to_string(p.cover) + ",\"palette\":" + std::to_string(p.palette) + ",\"chapters\":[";
    for (const auto& c : p.chapters) {
        if (&c != &p.chapters.front()) s += ',';
        s += "{\"map\":" + std::to_string(c.map.size()) + ",\"mis\":" + std::to_string(c.mis.size()) +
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
            require(s.size() < kMaxHeader, "The package is too large.");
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

void parseHeader(const Value& root, std::span<const std::uint8_t> body, Package& p) {
    require(root.obj.size() == 7 && parseKind(text(root, "kind"), p.kind));
    p.title = text(root, "title");
    p.author = text(root, "author");
    p.description = text(root, "description");
    p.cover = integer(root, "cover");
    p.palette = integer(root, "palette");
    const auto& list = get(root, "chapters", Value::Array).arr;
    require(!list.empty() && list.size() <= kMaxChapters);
    auto take = [&](Bytes& out, std::size_t len) {
        require(len <= body.size());
        out.assign(body.begin(), body.begin() + std::ptrdiff_t(len));
        body = body.subspan(len);
    };
    for (const auto& v : list) {
        require(v.obj.size() == 7);
        auto& c = p.chapters.emplace_back();
        c.side = integer(v, "side");
        c.players = integer(v, "players");
        c.basic = get(v, "basic", Value::Bool).b;
        for (const auto& target : get(v, "next", Value::Array).arr) c.next.push_back(number(target));
        const auto& strings = get(v, "texts", Value::Array).arr;
        require(strings.size() == kTextLanguages);
        for (int i = 0; i < kTextLanguages; ++i) {
            const Value& r = strings[i];
            require(r.obj.size() == 4);
            auto& t = c.texts[i];
            t.title = text(r, "title");
            t.briefing = text(r, "briefing");
            t.coop = text(r, "coop");
            for (const auto& pair : get(r, "messages", Value::Array).arr) {
                require(pair.arr.size() == 2 && pair.arr[1].kind == Value::String);
                require(t.messages.emplace(number(pair.arr[0]), pair.arr[1].str).second);
            }
        }
        take(c.map, integer(v, "map"));
        take(c.mis, integer(v, "mis"));
        checkRecords(c, p.kind, &c);
    }
    require(body.empty());
    checkStory(p);
}
}  // namespace

bool encode(const Package& p, Bytes& out, std::string& error) {
    out.clear();
    error.clear();
    try {
        checkStory(p);
        std::size_t size = kPrefix;
        for (const auto& c : p.chapters) {
            checkRecords(c, p.kind, nullptr);
            size += c.map.size() + c.mis.size();
        }
        const auto json = header(p);
        require(json.size() <= kMaxHeader && json.size() + size <= kMaxPackage, "The package is too large.");
        out.reserve(size + json.size());
        out.insert(out.end(), kMagic.begin(), kMagic.end());
        for (int i = 0; i < 4; ++i) out.push_back(std::uint8_t(json.size() >> (8 * i)));
        out.insert(out.end(), json.begin(), json.end());
        for (const auto& c : p.chapters) {
            out.insert(out.end(), c.map.begin(), c.map.end());
            out.insert(out.end(), c.mis.begin(), c.mis.end());
        }
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool decode(std::span<const std::uint8_t> bytes, Package& out, std::string& error) {
    error.clear();
    try {
        require(bytes.size() >= kPrefix && bytes.size() <= kMaxPackage &&
                std::equal(kMagic.begin(), kMagic.end(), bytes.begin()));
        std::uint32_t n = 0;
        for (int i = 0; i < 4; ++i) n |= std::uint32_t(bytes[8 + i]) << (8 * i);
        require(n > 0 && n <= kMaxHeader && n <= bytes.size() - kPrefix);
        Value obj;
        std::string detail;
        require(formats::json::parse(std::string(reinterpret_cast<const char*>(bytes.data() + kPrefix), n), obj, detail));
        Package p;
        parseHeader(obj, bytes.subspan(kPrefix + n), p);
        out = std::move(p);
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

}  // namespace d2k::editor::workshop
