// Aggregate game statistics (server/src/stats.hpp).

#include "stats.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace opend2k {

namespace {

constexpr std::uint64_t kMinGameS = 30;
constexpr std::int64_t kDaySeconds = 86400;

std::int64_t dayOf(std::int64_t utc) { return utc >= 0 ? utc / kDaySeconds : -1 - (-utc - 1) / kDaySeconds; }
// 1970-01-01 was a Thursday: (day + 3) / 7 counts weeks that start on Monday.
std::int64_t weekOf(std::int64_t utc) { return (dayOf(utc) + 3) / 7; }

void bump(std::map<std::string, std::uint64_t>& m, const std::string& key) {
    auto it = m.find(key);
    if (it != m.end()) {
        ++it->second;
        return;
    }
    if (m.size() >= kStatsMaxKeys) {  // drop the rarest to make room (a flood of invented names cannot grow it)
        auto rarest = m.begin();
        for (auto i = m.begin(); i != m.end(); ++i)
            if (i->second < rarest->second) rarest = i;
        m.erase(rarest);
    }
    m[key] = 1;
}

std::string cleanName(const std::string& s) {
    std::string o;
    for (char c : s) {
        const auto u = static_cast<unsigned char>(c);
        o += (u < 32 || c == '"' || c == '\\') ? ' ' : c;
    }
    const auto a = o.find_first_not_of(' ');
    if (a == std::string::npos) return {};
    return o.substr(a, o.find_last_not_of(' ') - a + 1);
}

std::string jsonString(const std::string& s) { return "\"" + cleanName(s) + "\""; }

// --- a tiny JSON reader (our own file only: objects, arrays, strings without escapes, non-negative integers) ---
struct JsonValue {
    enum Kind { Num, Str, Arr, Obj } kind = Num;
    std::uint64_t num = 0;
    std::string str;
    std::vector<JsonValue> arr;
    std::vector<std::pair<std::string, JsonValue>> obj;
    const JsonValue* get(const char* k) const {
        for (const auto& [name, v] : obj)
            if (name == k) return &v;
        return nullptr;
    }
};

struct JsonReader {
    const std::string& s;
    std::size_t p = 0;
    bool ok = true;
    int depth = 0;
    void ws() {
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
    }
    bool eat(char c) {
        ws();
        if (p < s.size() && s[p] == c) {
            ++p;
            return true;
        }
        return false;
    }
    std::string str() {
        std::string o;
        if (!eat('"')) {
            ok = false;
            return o;
        }
        while (p < s.size() && s[p] != '"') {
            if (s[p] == '\\' && p + 1 < s.size()) ++p;
            o += s[p++];
        }
        if (p >= s.size()) ok = false;
        else ++p;
        return o;
    }
    JsonValue value() {
        JsonValue v;
        ws();
        if (p >= s.size() || ++depth > 8) {
            ok = false;
            return v;
        }
        if (s[p] == '{') {
            v.kind = JsonValue::Obj;
            ++p;
            if (!eat('}')) {
                do {
                    std::string k = str();
                    if (!ok || !eat(':')) {
                        ok = false;
                        break;
                    }
                    v.obj.emplace_back(std::move(k), value());
                } while (ok && eat(','));
                if (ok && !eat('}')) ok = false;
            }
        } else if (s[p] == '[') {
            v.kind = JsonValue::Arr;
            ++p;
            if (!eat(']')) {
                do v.arr.push_back(value());
                while (ok && eat(','));
                if (ok && !eat(']')) ok = false;
            }
        } else if (s[p] == '"') {
            v.kind = JsonValue::Str;
            v.str = str();
        } else if (std::isdigit(static_cast<unsigned char>(s[p]))) {
            while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p])) && v.num < (std::uint64_t(1) << 60)) v.num = v.num * 10 + std::uint64_t(s[p++] - '0');
        } else if (s[p] == '-') {  // (negative numbers: only the day / week of a clock before 1970; read as 0)
            ++p;
            while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p]))) ++p;
        } else {
            ok = false;
        }
        --depth;
        return v;
    }
};

std::uint64_t num(const JsonValue& o, const char* k) {
    const JsonValue* v = o.get(k);
    return v && v->kind == JsonValue::Num ? v->num : 0;
}

void readMap(const JsonValue& o, const char* k, std::map<std::string, std::uint64_t>& out) {
    const JsonValue* v = o.get(k);
    if (!v || v->kind != JsonValue::Obj) return;
    for (const auto& [name, n] : v->obj)
        if (n.kind == JsonValue::Num && !name.empty() && out.size() < kStatsMaxKeys) out[cleanName(name)] = n.num;
}

void writeMap(std::ostringstream& o, const char* k, const std::map<std::string, std::uint64_t>& m) {
    o << "  \"" << k << "\": {";
    bool first = true;
    for (const auto& [name, n] : m) {
        o << (first ? "\n    " : ",\n    ") << jsonString(name) << ": " << n;
        first = false;
    }
    o << (first ? "}" : "\n  }");
}

}  // namespace

void GameStats::gameStarted(std::int64_t utc, int mode, const std::string& map, const std::vector<std::uint8_t>& hs) {
    const std::int64_t d = dayOf(utc), w = weekOf(utc);
    if (d != day) {
        day = d;
        today = 0;
    }
    if (w != week) {
        week = w;
        thisWeek = 0;
    }
    ++total;
    ++today;
    ++thisWeek;
    if (mode >= 0 && mode <= 2) ++modes[mode];
    const std::string name = cleanName(map);
    if (!name.empty()) bump(mode == 2 ? missions : maps, name);
    for (std::uint8_t h : hs) ++houses[h <= 2 ? h : 3];
}

void GameStats::gameEnded(std::uint64_t seconds) {
    if (seconds < kMinGameS) return;
    durationS += std::min<std::uint64_t>(seconds, 12 * 3600);
    ++timedGames;
}

std::uint64_t GameStats::gamesToday(std::int64_t utc) const { return day == dayOf(utc) ? today : 0; }
std::uint64_t GameStats::gamesThisWeek(std::int64_t utc) const { return week == weekOf(utc) ? thisWeek : 0; }

std::vector<std::pair<std::string, std::uint64_t>> GameStats::top(const std::map<std::string, std::uint64_t>& m, std::size_t n) {
    std::vector<std::pair<std::string, std::uint64_t>> v(m.begin(), m.end());
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (v.size() > n) v.resize(n);
    return v;
}

std::string GameStats::toJson() const {
    std::ostringstream o;
    o << "{\n  \"version\": 1,\n  \"total\": " << total << ",\n  \"day\": " << std::max<std::int64_t>(day, 0) << ",\n  \"today\": " << today
      << ",\n  \"week\": " << std::max<std::int64_t>(week, 0) << ",\n  \"this_week\": " << thisWeek << ",\n  \"modes\": [" << modes[0] << ", "
      << modes[1] << ", " << modes[2] << "],\n  \"houses\": [" << houses[0] << ", " << houses[1] << ", " << houses[2] << ", " << houses[3]
      << "],\n  \"duration_s\": " << durationS << ",\n  \"timed_games\": " << timedGames << ",\n";
    writeMap(o, "maps", maps);
    o << ",\n";
    writeMap(o, "missions", missions);
    o << "\n}\n";
    return o.str();
}

bool GameStats::fromJson(const std::string& text, GameStats& out) {
    JsonReader r{text};
    const JsonValue root = r.value();
    if (!r.ok || root.kind != JsonValue::Obj || num(root, "version") != 1) return false;
    GameStats g;
    g.total = num(root, "total");
    g.day = root.get("day") ? std::int64_t(num(root, "day")) : -1;
    g.week = root.get("week") ? std::int64_t(num(root, "week")) : -1;
    g.today = num(root, "today");
    g.thisWeek = num(root, "this_week");
    if (const JsonValue* m = root.get("modes"); m && m->kind == JsonValue::Arr)
        for (std::size_t i = 0; i < 3 && i < m->arr.size(); ++i) g.modes[i] = m->arr[i].num;
    if (const JsonValue* h = root.get("houses"); h && h->kind == JsonValue::Arr)
        for (std::size_t i = 0; i < 4 && i < h->arr.size(); ++i) g.houses[i] = h->arr[i].num;
    g.durationS = num(root, "duration_s");
    g.timedGames = num(root, "timed_games");
    readMap(root, "maps", g.maps);
    readMap(root, "missions", g.missions);
    out = std::move(g);
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& text) {
    namespace fs = std::filesystem;
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        f.flush();
        if (!f) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);  // atomic on POSIX; replaces an existing file on Windows too
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

bool readFile(const std::string& path, std::string& text) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream o;
    o << f.rdbuf();
    text = o.str();
    return true;
}

}  // namespace opend2k
