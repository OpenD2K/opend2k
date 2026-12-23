#include "editor/workshop.hpp"

#include "editor/share_rule.hpp"
#include "editor/workshop_text.hpp"
#include "formats/ini_doc.hpp"
#include "formats/language.hpp"
#include "formats/mission_ini.hpp"
#include "mapgen/description.hpp"

#include <algorithm>
#include <charconv>
#include <utility>

namespace d2k::editor::workshop {

const char* kindId(Kind k) {
    return k == Kind::Map ? "map" : k == Kind::Mission ? "mission" : "campaign";
}

bool parseKind(std::string_view s, Kind& k) {
    for (auto v : {Kind::Map, Kind::Mission, Kind::Campaign})
        if (s == kindId(v)) {
            k = v;
            return true;
        }
    return false;
}

int languageIndex(std::string_view s) {
    if (s == "zh" || s == "zh-cn") return 6;
    for (int i = 1; i < kTextLanguages; ++i)
        if (s == kLanguages[i]) return i;
    return 0;
}

std::string terrainName(const std::string& tileset) {
    static constexpr const char* names[][2] = {{"BLOXBGBS", "Desert"}, {"BLOXBASE", "Base"},      {"BLOXBAT", "Battlefield"}, {"BLOXICE", "Ice"},
                                               {"BLOXTREE", "Trees"},  {"BLOXWAST", "Wasteland"}, {"BLOXXMAS", "Christmas"}};
    for (const auto& n : names) if (tileset == n[0]) return n[1];
    return tileset;
}

namespace {
int integer(const std::string& value, int fallback = -1) {
    if (value.empty()) return fallback;
    int n = 0;
    const auto r = std::from_chars(value.data(), value.data() + value.size(), n);
    return r.ec == std::errc{} && r.ptr == value.data() + value.size() && n >= 0 ? n : -1;
}
std::string localText(const std::string& s) {
    return formats::lang::sourceToUtf8(s, formats::lang::detectCodepage(s));
}
std::string oneLine(std::string s) {
    std::replace(s.begin(), s.end(), '\n', '_');
    std::erase(s, '\r');
    return s;
}
}  // namespace

bool fromEditor(const ClassicFiles& files, Package& out, std::string& error, Place* place) {
    error.clear();
    if (place) *place = {};
    const formats::IniDoc ini(files.ini);
    Package p;
    const auto kind = ini.get("OpenD2K", "Kind");
    if (ini.get("OpenD2K", "Playable") != "Yes" || (kind != "Skirmish" && kind != "Mission")) {
        error = "Save a playable map or mission first.";
        return false;
    }
    // Never include imported filenames, paths, mod references or other unrecognised INI sections.
    if (!ini.get("Data", "ModsFolder").empty() || !ini.get("Data", "CampaignFolder").empty() ||
        !ini.get("Basic", "TextUib").empty() || !ini.get("Basic", "BaseMap").empty()) {
        error = "This mission depends on files outside the map.";
        return false;
    }
    p.kind = kind == "Mission" ? Kind::Mission : Kind::Map;
    p.author = localText(ini.get("Basic", "Author"));
    auto& c = p.chapters.emplace_back();
    c.side = integer(ini.get("Basic", "SideId"), 0);
    c.players = p.kind == Kind::Map ? integer(ini.get("OpenD2K", "Players"), 2) : 1;
    c.basic = ini.get("OpenD2K", "Script") == "Basic";
    for (int i = 0; i < kTextLanguages; ++i) {
        const auto f = i == 0 ? ini : formats::IniDoc(files.overlays[i]);
        auto& t = c.texts[i];
        t.title = localText(f.get("Basic", "Name"));
        if (p.kind == Kind::Map) {
            t.briefing = localText(f.get("OpenD2K", "Description"));
        } else {
            t.briefing = formats::missionBriefingText(localText(f.get("Basic", "Briefing")));
            t.coop = formats::missionBriefingText(localText(f.get("Basic", "CoopBriefing")));
        }
        for (const auto& [key, val] : f.section("Text")) {
            const int id = integer(key);
            if (id >= 0) t.messages.emplace(id, localText(val));
        }
    }
    p.title = c.texts[0].title;
    p.description = c.texts[0].briefing;
    if (!pack(c, p.kind, files.map, files.mis, error, place)) return false;
    // Use the same validation and derived fields for local and downloaded packages.
    Bytes wire;
    return encode(p, wire, error, place) && decode(wire, out, error);
}

ClassicFiles gameFiles(const Package& p, int index) {
    ClassicFiles f;
    if (index < 0 || index >= int(p.chapters.size())) return f;
    const auto& c = p.chapters[index];
    auto records = unpack(c);
    f.map = std::move(records.map);
    f.mis = std::move(records.mis);
    f.hasIni = true;
    const bool skirmish = p.kind == Kind::Map;
    for (int i = 0; i < kTextLanguages; ++i) {
        const Text& t = c.texts[i];
        formats::IniDoc d;
        if (!t.title.empty()) d.set("Basic", "Name", oneLine(t.title));
        if (!t.briefing.empty()) {
            if (skirmish) d.set("OpenD2K", "Description", oneLine(t.briefing));
            else d.set("Basic", "Briefing", oneLine(t.briefing));
        }
        if (!t.coop.empty()) d.set("Basic", "CoopBriefing", oneLine(t.coop));
        for (const auto& [k, v] : t.messages) d.set("Text", std::to_string(k), oneLine(v));
        if (i > 0) {
            f.overlays[i] = d.text();
            continue;
        }
        if (!p.author.empty()) d.set("Basic", "Author", oneLine(p.author));
        d.set("OpenD2K", "Kind", skirmish ? "Skirmish" : "Mission");
        d.set("OpenD2K", "Playable", "Yes");
        if (skirmish) d.set("OpenD2K", "Players", std::to_string(c.players));
        else {
            d.set("Basic", "SideId", std::to_string(c.side));
            d.set("OpenD2K", "Script", c.basic ? "Basic" : "Custom");
        }
        f.ini = d.text();
    }
    return f;
}

std::string briefing(const Chapter& c, int i) {
    return i > 0 && i < kTextLanguages && !c.texts[i].briefing.empty() ? c.texts[i].briefing : c.texts[0].briefing;
}
std::string title(const Chapter& c, int i) {
    return i > 0 && i < kTextLanguages && !c.texts[i].title.empty() ? c.texts[i].title : c.texts[0].title;
}

bool append(Package& p, Chapter c) {
    if (p.kind != Kind::Campaign || p.chapters.size() >= kMaxChapters || c.players != 1) return false;
    if (!p.chapters.empty()) p.chapters.back().next = {int(p.chapters.size())};
    c.next.clear();
    p.chapters.push_back(std::move(c));
    return true;
}

bool move(Package& p, int from, int to) {
    if (from < 0 || to < 0 || std::max(from, to) >= int(p.chapters.size())) return false;
    std::swap(p.chapters[from].next, p.chapters[to].next);
    std::swap(p.chapters[from], p.chapters[to]);
    if (p.cover == to || p.cover == from) p.cover = p.cover == to ? from : to;
    return true;
}

bool remove(Package& p, int index) {
    if (index < 0 || index >= int(p.chapters.size())) return false;
    // A route that used to enter this slot continues to its children. When removing an opening
    // fork, the new first mission inherits the other choices so that every route remains playable.
    const auto children = p.chapters[index].next;
    p.chapters.erase(p.chapters.begin() + index);
    for (int i = 0; i < int(p.chapters.size()); ++i) {
        auto& next = p.chapters[i].next;
        if (std::erase(next, index) || (index == 0 && i == 0)) next.insert(next.end(), children.begin(), children.end());
        for (int& v : next) if (v > index) --v;
        std::erase_if(next, [&](int n) { return n <= i; });
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
    }
    p.cover = p.cover == index ? 0 : p.cover - int(p.cover > index);
    return true;
}

bool unlocked(const Package& p, int index, const std::set<int>& won) {
    if (index < 0 || index >= int(p.chapters.size())) return false;
    std::vector<bool> open(p.chapters.size());
    open[0] = true;
    for (int i = 0; i < index; ++i)
        if (open[i] && won.contains(i))
            for (int n : p.chapters[i].next)
                if (n > i && n <= index) open[n] = true;
    return open[index];
}

bool canShare(const Package& p, const std::string& dataDir, std::string& error, Place* place) {
    error.clear();
    if (place) *place = {};
    if (dataDir.empty() || p.chapters.empty()) {
        error = "Choose your game data folder first.";
        return false;
    }
    try {
        for (int i = 0; i < int(p.chapters.size()); ++i) {
            if (!checkAgainstOriginals(formats::parseMap(unpack(p.chapters[std::size_t(i)]).map), dataDir).refused) continue;
            error = "A map in this file is more than 95% the same as an original map. Change it more before you share it.";
            if (place) place->chapter = i;
            return false;
        }
        return true;
    } catch (const std::exception&) {
        error = "Could not check the map.";
        return false;
    }
}

// The website has the same table (app/Workshop/Grid.php TYPES, made from this function): it is the same for every
// tileset, because they all share the layout of BLOXBGBS.
char terrainClass(std::uint16_t word) {
    static const auto classes = [] {
        std::array<char, 800> out{};
        const auto& d = mapgen::TilesetDescription::get(mapgen::Tileset::Bgbs);
        for (std::uint16_t t = 0; t < out.size(); ++t) {
            const int group = d.pieceGroupOf(t);
            out[t] = group == mapgen::kRockCliff || group == mapgen::kSandCliff ? 'c'
                   : group == mapgen::kRockEdge || d.isPlainRock(t)             ? 'r'
                   : group == mapgen::kDuneEdge || d.isPlainDune(t)             ? 'd'
                                                                                : 's';
        }
        return out;
    }();
    const std::size_t tile = word & 4095;
    return tile < classes.size() ? classes[tile] : 's';
}

Overview overview(const Chapter& c, int limit) {
    Overview o;
    const auto records = unpack(c);
    if (records.map.empty()) return o;
    const auto m = formats::parseMap(records.map);
    const int size = std::max(m.width, m.height);
    limit = std::clamp(limit, 1, 128);
    const int step = std::max(1, (size + limit - 1) / limit);
    o.width = (m.width + step - 1) / step;
    o.height = (m.height + step - 1) / step;
    // s sand, d dunes, r rock, c cliffs, p spice, b bloom, x start. Preserve point features on large maps.
    o.cells.assign(std::size_t(o.width) * std::size_t(o.height), 's');
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const auto& cell = m.at(x, y);
            auto& out = o.cells[std::size_t(y / step) * std::size_t(o.width) + std::size_t(x / step)];
            if (cell.special == 23) out = 'x';
            else if (out != 'x' && cell.special >= 41 && cell.special <= 45) out = 'b';
            else if (out != 'x' && out != 'b' && (cell.special == 1 || cell.special == 2)) out = 'p';
            else if (out == 's' && (x % step == 0 && y % step == 0)) out = terrainClass(cell.tile);
        }
    return o;
}

}  // namespace d2k::editor::workshop
