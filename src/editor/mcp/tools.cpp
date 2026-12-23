// The editor's MCP tools (tools.hpp; docs/editor-mcp.md). Writes are made the way a player makes them: tool choice,
// palette item and pointer strokes for terrain and objects (so symmetry, borders and "one stroke = one undo step"
// are the editor's own), and one MetaCommand per mission change (EditorCore::changeScript / changeMeta).

#include "editor/mcp/tools.hpp"

#include "editor/mcp/encode.hpp"
#include "editor/mission_basic.hpp"
#include "game/start_kit.hpp"
#include "game/world.hpp"
#include "mapgen/mapgen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <sstream>

namespace d2k::editor::mcp {

using formats::json::Value;

namespace {

// ---- arguments ----
const Value* arg(const Value& a, const char* k) { return formats::json::field(a, k); }
bool has(const Value& a, const char* k) { return arg(a, k) != nullptr; }
int argInt(const Value& a, const char* k, int def) {
    const Value* v = arg(a, k);
    if (!v) return def;
    if (v->kind == Value::Number) return int(std::lround(v->num));
    if (v->kind == Value::String && !v->str.empty()) return std::atoi(v->str.c_str());
    if (v->kind == Value::Bool) return v->b ? 1 : 0;
    return def;
}
std::string argStr(const Value& a, const char* k, const std::string& def = {}) {
    const Value* v = arg(a, k);
    if (!v) return def;
    if (v->kind == Value::String) return v->str;
    if (v->kind == Value::Number) return dump(*v);
    return def;
}
bool argBool(const Value& a, const char* k, bool def) {
    const Value* v = arg(a, k);
    if (!v) return def;
    if (v->kind == Value::Bool) return v->b;
    if (v->kind == Value::Number) return v->num != 0;
    if (v->kind == Value::String) return v->str == "true" || v->str == "yes" || v->str == "1";
    return def;
}
// "dir/a1v1.map" -> "a1v1" (names as a player or an assistant may type them).
std::string fs_stem(const std::string& s) {
    std::string t = s.substr(s.find_last_of("/\\") == std::string::npos ? 0 : s.find_last_of("/\\") + 1);
    if (const auto dot = t.rfind('.'); dot != std::string::npos) t.resize(dot);
    return t;
}
std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// "Heavy Factory" == "heavy_factory" == "heavyfactory"
std::string squash(const std::string& s) {
    std::string o;
    for (char c : s)
        if (std::isalnum(static_cast<unsigned char>(c))) o.push_back(char(std::tolower(static_cast<unsigned char>(c))));
    return o;
}

const char* const kHouses[8] = {"Atreides", "Harkonnen", "Ordos", "Emperor", "Fremen", "Smugglers", "Mercenaries", "Sandworm"};
int houseByName(const Value* v) {
    if (!v) return -1;
    if (v->kind == Value::Number) return std::clamp(int(v->num), 0, 7);
    const std::string s = squash(v->str);
    for (int i = 0; i < 8; ++i)
        if (squash(kHouses[i]) == s) return i;
    if (s == "sardaukar" || s == "corrino" || s == "imperial") return 3;
    return -1;
}

std::string formatIssue(const Issue& i) {
    std::string out;
    std::size_t a = 0;
    for (const char* p = i.text; *p; ++p) {
        if (p[0] == '%' && p[1] == 's') {
            out += a < i.args.size() ? i.args[a++] : std::string();
            ++p;
        } else {
            out.push_back(*p);
        }
    }
    if (i.located) out += " (at " + std::to_string(i.x) + "," + std::to_string(i.y) + ")";
    return out;
}

std::string checkText(EditorCore& c, int maxLines) {
    c.revalidate(true);
    const ValidationResult& v = c.validation();
    std::string s = "Check map: " + std::to_string(v.errors) + " error(s), " + std::to_string(v.warnings) + " warning(s)" +
                    (v.playable() ? " - playable." : " - NOT playable yet (saved as a draft).");
    int n = 0;
    for (const Issue& i : v.issues) {
        if (i.severity == Issue::Note && maxLines < 50) continue;
        if (n++ >= maxLines) {
            s += "\n  ...";
            break;
        }
        s += std::string("\n  ") + (i.severity == Issue::Error ? "ERROR: " : i.severity == Issue::Warning ? "warning: " : "note: ") + formatIssue(i);
    }
    return s;
}

// ---- the pointer, as a player uses it ----
void ready(EditorCore& c) {
    if (c.dialogOpen() != Dialog::None) c.closeDialog();
    c.selectScriptRow(c.selectedScriptRow());  // (stops a pick in progress)
}
void stroke(EditorCore& c, const std::vector<std::pair<int, int>>& cells, int button = 1) {
    if (cells.empty()) return;
    PointerEvent e;
    e.button = button;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        e.phase = i == 0 ? PointerEvent::Down : PointerEvent::Drag;
        e.cellX = cells[i].first, e.cellY = cells[i].second;
        c.pointer(e);
    }
    e.phase = PointerEvent::Up;
    c.pointer(e);
}
void field(EditorCore& c, ItemId id, int v, const std::string& text = {}) { c.apply({EditorAction::FieldChanged, id, v, text}); }

int symmetryOf(const std::string& s) {
    const std::string k = squash(s);
    if (k.empty() || k == "off" || k == "none") return 0;
    if (k == "leftright" || k == "mirrorleftright" || k == "lr" || k == "horizontal") return 1;
    if (k == "topbottom" || k == "mirrortopbottom" || k == "tb" || k == "vertical") return 2;
    if (k == "both" || k == "mirrorboth" || k == "four" || k == "quad") return 3;
    if (k == "halfturn" || k == "rotate" || k == "rotational" || k == "point") return 4;
    return -1;
}
// Sets the editor's symmetry, brush 1 for the call; puts both back afterwards.
struct ToolScope {
    EditorCore& c;
    Symmetry sym;
    int brush;
    ToolScope(EditorCore& core, int s) : c(core), sym(core.symmetry()), brush(core.brushSize()) {
        field(c, EditorCore::kFieldSymmetry, std::max(0, s));
        field(c, EditorCore::kFieldBrush, 1);
    }
    ~ToolScope() {
        field(c, EditorCore::kFieldSymmetry, int(sym));
        field(c, EditorCore::kFieldBrush, brush);
    }
};

// The cells of an area argument: rect {x,y,w,h}, ellipse {x,y,w,h}, circle {x,y,r}, cells [[x,y],...].
bool areaCells(const Value& a, int W, int H, std::vector<std::pair<int, int>>& out, std::string& err) {
    auto box = [&](const Value& r, int& x, int& y, int& w, int& h) {
        x = argInt(r, "x", 0), y = argInt(r, "y", 0), w = argInt(r, "w", argInt(r, "width", 1)), h = argInt(r, "h", argInt(r, "height", 1));
    };
    if (const Value* r = arg(a, "rect")) {
        int x, y, w, h;
        box(*r, x, y, w, h);
        for (int yy = std::max(0, y); yy < std::min(H, y + h); ++yy)
            for (int xx = std::max(0, x); xx < std::min(W, x + w); ++xx) out.push_back({xx, yy});
    } else if (const Value* r = arg(a, "ellipse")) {
        int x, y, w, h;
        box(*r, x, y, w, h);
        const double cx = x + w / 2.0, cy = y + h / 2.0, rx = std::max(0.5, w / 2.0), ry = std::max(0.5, h / 2.0);
        for (int yy = std::max(0, y); yy < std::min(H, y + h); ++yy)
            for (int xx = std::max(0, x); xx < std::min(W, x + w); ++xx) {
                const double dx = (xx + 0.5 - cx) / rx, dy = (yy + 0.5 - cy) / ry;
                if (dx * dx + dy * dy <= 1.0) out.push_back({xx, yy});
            }
    } else if (const Value* r = arg(a, "circle")) {
        const int x = argInt(*r, "x", 0), y = argInt(*r, "y", 0), rad = std::max(0, argInt(*r, "r", argInt(*r, "radius", 1)));
        for (int yy = std::max(0, y - rad); yy <= std::min(H - 1, y + rad); ++yy)
            for (int xx = std::max(0, x - rad); xx <= std::min(W - 1, x + rad); ++xx)
                if ((xx - x) * (xx - x) + (yy - y) * (yy - y) <= rad * rad + rad) out.push_back({xx, yy});
    } else if (const Value* l = arg(a, "cells"); l && l->kind == Value::Array) {
        for (const Value& p : l->arr) {
            if (p.kind == Value::Array && p.arr.size() >= 2) {
                const int x = int(p.arr[0].num), y = int(p.arr[1].num);
                if (x >= 0 && y >= 0 && x < W && y < H) out.push_back({x, y});
            } else if (p.kind == Value::Object) {
                const int x = argInt(p, "x", -1), y = argInt(p, "y", -1);
                if (x >= 0 && y >= 0 && x < W && y < H) out.push_back({x, y});
            }
        }
    } else {
        err = "Give the area as rect {x,y,w,h}, ellipse {x,y,w,h}, circle {x,y,r} or cells [[x,y],...].";
        return false;
    }
    if (out.empty()) {
        err = "The area has no cells inside the map (" + std::to_string(W) + " x " + std::to_string(H) + ").";
        return false;
    }
    if (out.size() > 1u << 20) {
        err = "The area is too large for one call (at most 1048576 cells).";
        return false;
    }
    return true;
}

// ---- names of the game data (the player's Templates.bin): unit / building groups for a side ----
int unitGroupByName(const EditorCore& c, const std::string& name, int side, std::string* known) {
    const auto* T = c.services().templates;
    if (!T) return -1;
    const int house = c.sideHouse(side);
    const std::string want = squash(name);
    for (int g = 0; g < int(T->bin.unitGroupCount) && g < formats::kMaxUnitTypes; ++g) {
        const int t = T->unitHouseVersion[g][house];
        if (t < 0) continue;
        if (squash(T->bin.unitNames[t]) == want || squash(T->bin.unitGroupNames[g]) == want) return g;
        if (known) *known += std::string(known->empty() ? "" : ", ") + T->bin.unitNames[t];
    }
    return -1;
}
int buildingGroupByName(const EditorCore& c, const std::string& name, int side, std::string* known) {
    const auto* T = c.services().templates;
    if (!T) return -1;
    const int house = c.sideHouse(side);
    const std::string want = squash(name);
    for (int g = 0; g < int(T->bin.buildingGroupCount) && g < formats::kMaxBuildingTypes; ++g) {
        const int t = T->buildingHouseVersion[g][house];
        if (t < 0) continue;
        if (squash(T->bin.buildingNames[t]) == want || squash(T->bin.buildingGroupNames[g]) == want) return g;
        if (known) *known += std::string(known->empty() ? "" : ", ") + T->bin.buildingNames[t];
    }
    return -1;
}
// A unit TEMPLATE (event unit lists): by name, any house.
int unitTemplateByName(const EditorCore& c, const Value& v, std::string* known) {
    const auto* T = c.services().templates;
    if (v.kind == Value::Number) return int(v.num);
    if (!T) return -1;
    const std::string want = squash(v.str);
    for (int t = 0; t < int(T->bin.unitCount) && t < formats::kMaxUnitTypes; ++t)
        if (squash(T->bin.unitNames[t]) == want) return t;
    if (known)
        for (int t = 0; t < int(T->bin.unitCount) && t < formats::kMaxUnitTypes; ++t)
            *known += std::string(known->empty() ? "" : ", ") + T->bin.unitNames[t];
    return -1;
}
int buildingTemplateByName(const EditorCore& c, const Value& v) {
    const auto* T = c.services().templates;
    if (v.kind == Value::Number) return int(v.num);
    if (!T) return -1;
    const std::string want = squash(v.str);
    for (int t = 0; t < int(T->bin.buildingCount) && t < formats::kMaxBuildingTypes; ++t)
        if (squash(T->bin.buildingNames[t]) == want) return t;
    return -1;
}

const char* kindName(ObjectKind k) {
    switch (k) {
    case ObjectKind::Unit: return "unit";
    case ObjectKind::Building: return "building";
    case ObjectKind::Start: return "start";
    case ObjectKind::WormSpot: return "worm_spot";
    case ObjectKind::Bloom: return "bloom";
    case ObjectKind::Crate: return "crate";
    case ObjectKind::Concrete: return "concrete";
    case ObjectKind::Prop: return "decoration";
    default: return "other";
    }
}
std::string ownerText(const MapObject& o) {
    if (o.owner.kind == Owner::Side) return " side " + std::to_string(o.owner.index);
    return {};
}
std::vector<const MapObject*> starts(const MapDocument& d) {
    std::vector<const MapObject*> s;
    for (const MapObject& o : d.objects())
        if (o.kind == ObjectKind::Start) s.push_back(&o);
    return s;
}

// ---- the mission layer: names for sentences in English (the AI reads English) ----
ScriptNames englishNames(const EditorCore& c) {
    ScriptNames n = c.scriptNames();
    n.tr = {};
    return n;
}
std::uint32_t timeArg(const Value& a, const char* k, std::uint32_t def, std::string& err) {
    const Value* v = arg(a, k);
    if (!v) return def;
    if (v->kind == Value::Number) return std::uint32_t(std::max(0.0, v->num) * kTicksPerGameSecond);
    if (auto t = parseGameTime(v->str)) return *t;
    err = std::string("\"") + k + "\": a game time like \"2:30\" (minutes:seconds), seconds as a number, or \"750t\" (ticks)";
    return def;
}

struct ActionDef {
    const char* name;
    int type;
    const char* help;
};
constexpr ActionDef kActions[] = {
    {"reinforcements", event_type::Reinforcement, "a carryall brings `units` for `side` to x,y (deploy: guard/attack/retreat/stay)"},
    {"units_appear", event_type::UnitSpawn, "`units` for `side` appear at x,y"},
    {"starport_delivery", event_type::StarportDelivery, "a frigate delivers `units` to `side`'s starport"},
    {"message", event_type::ShowMessage, "shows `message` (text, or {\"en\":..,\"fr\":..,\"de\":..,\"es\":..,\"ru\":..,\"uk\":..,\"zh-CN\":..,\"nl\":..,\"ko-KR\":..})"},
    {"win", event_type::Win, "the player wins"},
    {"lose", event_type::Lose, "the player loses"},
    {"reveal_map", event_type::RevealMap, "reveals the map around x,y (radius `value`, default 5)"},
    {"show_timer", event_type::SetTimer, "shows the mission timer counting from `value` seconds"},
    {"hide_timer", event_type::HideTimer, "hides the mission timer"},
    {"berserk", event_type::Berserk, "`side`'s computer player attacks with everything"},
    {"set_credits", event_type::SetCash, "sets `side`'s credits to `value`"},
    {"set_tech", event_type::SetTech, "sets `side`'s tech level to `value`"},
    {"allegiance", event_type::Allegiance, "`side` becomes `relation` (ally/enemy/neutral) to `other_side`"},
    {"set_flag", event_type::SetFlag, "sets flag (condition number `flag`) to `value` (1 on, 0 off)"},
    {"nothing", event_type::Nothing, "does nothing (a placeholder)"},
};
const ActionDef* actionByName(const std::string& s) {
    const std::string k = squash(s);
    for (const ActionDef& a : kActions)
        if (squash(a.name) == k) return &a;
    if (k == "reinforcement" || k == "carryall") return &kActions[0];
    if (k == "spawn" || k == "unitspawn") return &kActions[1];
    if (k == "showmessage" || k == "text") return &kActions[3];
    if (k == "victory" || k == "missionwin") return &kActions[4];
    if (k == "defeat" || k == "missionfail" || k == "fail") return &kActions[5];
    return nullptr;
}
const char* const kDeployNames[] = {"guard", "attack", "retreat", "stay"};
int textLanguageIndex(const std::string& code) {
    const auto key = lower(code);
    if (key == "base" || key == "english") return 0;
    for (int i = 0; i < kTextLanguages; ++i)
        if (key == lower(textLanguageCode(i)) || key == lower(kLanguageTabs[i])) return i;
    return -1;
}

// One condition from {"type": ..}. Returns false + err.
bool makeCondition(const EditorCore& c, const Value& w, int player, CondRaw& out, std::string& err) {
    const MapDocument& d = c.document();
    const std::string t = squash(argStr(w, "type"));
    const int side = argInt(w, "side", player);
    using namespace condition_type;
    if (t == "interval" || t == "repeat" || t == "repeating" || t == "every") {
        out = newCondition(Interval, side, d.width(), d.height());
        ConditionView v{out};
        v.setVal1(timeArg(w, "start", 60 * kTicksPerGameSecond, err));  // first time: after this delay
        v.setVal2(timeArg(w, "every", 60 * kTicksPerGameSecond, err));  // then every ...
        v.setValue(std::uint32_t(std::clamp(argInt(w, "times", 1), 1, 1000000)));
    } else if (t == "time" || t == "timer" || t == "at") {
        out = newCondition(Timer, side, d.width(), d.height());
        ConditionView v{out};
        const std::string cmp = squash(argStr(w, "compare", "at"));
        v.setArg2(cmp == "after" ? 0 : cmp == "before" ? 1 : cmp == "every" ? 3 : 2);
        v.setVal2(timeArg(w, "at", timeArg(w, "time", 60 * kTicksPerGameSecond, err), err));
    } else if (t == "basedestroyed" || t == "nobuildings") {
        out = newCondition(BaseDestroyed, side, d.width(), d.height());
    } else if (t == "unitsdestroyed" || t == "nounits") {
        out = newCondition(UnitsDestroyed, side, d.width(), d.height());
    } else if (t == "hasbuilding" || t == "buildingexists") {
        out = newCondition(BuildingExists, side, d.width(), d.height());
        const Value* b = arg(w, "building");
        const int bt = b ? buildingTemplateByName(c, *b) : -1;
        if (bt < 0) return err = "has_building needs \"building\": a building name of the game data", false;
        ConditionView{out}.setArg1(bt);
    } else if (t == "hasunit" || t == "unitexists") {
        out = newCondition(UnitExists, side, d.width(), d.height());
        const Value* u = arg(w, "unit");
        const int ut = u ? unitTemplateByName(c, *u, nullptr) : -1;
        if (ut < 0) return err = "has_unit needs \"unit\": a unit name of the game data", false;
        ConditionView{out}.setArg2(ut);
    } else if (t == "seestile" || t == "tilerevealed" || t == "reveals") {
        out = newCondition(TileRevealed, side, d.width(), d.height());
        ConditionView{out}.setTile(std::clamp(argInt(w, "x", d.width() / 2), 0, 255), std::clamp(argInt(w, "y", d.height() / 2), 0, 255));
    } else if (t == "credits" || t == "spiceharvested") {
        out = newCondition(SpiceHarvested, side, d.width(), d.height());
        ConditionView{out}.setValue(std::uint32_t(std::max(0, argInt(w, "amount", 5000))));
    } else if (t == "casualties" || t == "losses") {
        out = newCondition(Casualties, side, d.width(), d.height());
        ConditionView{out}.setValue(std::uint32_t(std::max(0, argInt(w, "amount", 10))));
    } else if (t == "flag") {
        out = newCondition(Flag, side, d.width(), d.height());
    } else {
        err = "Unknown condition type \"" + argStr(w, "type") +
              "\". Use: interval {start, every, times}, time {at, compare}, base_destroyed {side}, units_destroyed {side}, "
              "has_building {side, building}, has_unit {side, unit}, sees_tile {x, y}, credits {amount}, casualties {side, "
              "amount}, flag, or condition {number} for an existing one.";
        return false;
    }
    return err.empty();
}

// Applies the fields of `a` to event `r` (only those given). New conditions are appended to `s`.
bool buildEvent(const EditorCore& c, const Value& a, MissionScript& s, EventRaw& r, std::vector<std::pair<int, std::string>>& texts,
                bool adding, std::string& err) {
    const MapDocument& d = c.document();
    const int player = readBasicMission(d).playerSide;
    EventView e{r};
    if (has(a, "side")) e.setSide(std::clamp(argInt(a, "side", 0), 0, 7));
    if (has(a, "x") || has(a, "y"))
        e.setPos(std::clamp(argInt(a, "x", e.x()), 0, std::min(255, d.width() - 1)), std::clamp(argInt(a, "y", e.y()), 0, std::min(255, d.height() - 1)));
    const int type = e.type();
    if (const Value* u = arg(a, "units")) {
        if (u->kind != Value::Array) return err = "\"units\" is a list of unit names", false;
        std::vector<int> ts;
        for (const Value& x : u->arr) {
            std::string known;
            const int t = unitTemplateByName(c, x, &known);
            if (t < 0) return err = "Unknown unit \"" + x.str + "\". The game data has: " + known, false;
            ts.push_back(t);
        }
        if (ts.size() > 25) return err = "At most 25 units in one event.", false;
        e.setUnits(ts);
    } else if (adding && (type == event_type::Reinforcement || type == event_type::UnitSpawn || type == event_type::StarportDelivery)) {
        return err = "This action needs \"units\": a list of unit names (at most 25).", false;
    }
    if (has(a, "deploy")) {
        const std::string k = squash(argStr(a, "deploy"));
        int dv = -1;
        for (int i = 0; i < 4; ++i)
            if (k == kDeployNames[i]) dv = i;
        if (dv < 0) return err = "\"deploy\": guard, attack, retreat or stay", false;
        e.setArg4(dv);
    } else if (adding && type == event_type::Reinforcement) {
        e.setArg4(1);  // attack: waves go for the enemy (the usual mission maker's wish)
    }
    if (has(a, "value")) {
        int v = argInt(a, "value", 0);
        if (type == event_type::SetTimer) e.setValue(std::uint32_t(std::max(0, v)) * kTicksPerGameSecond);
        else if (type == event_type::RevealMap) e.setAmount(std::clamp(v, 0, 255));
        else e.setValue(std::uint32_t(std::max(0, v)));
    }
    if (type == event_type::SetFlag && has(a, "flag")) e.setSide(std::clamp(argInt(a, "flag", 0), 0, 255));
    if (type == event_type::Allegiance) {
        if (has(a, "other_side")) e.setArg2(std::clamp(argInt(a, "other_side", 0), 0, 7));
        if (has(a, "relation")) {
            const std::string k = squash(argStr(a, "relation"));
            e.setArg3(k == "ally" ? 0 : k == "neutral" ? 2 : 1);
        }
    }
    if (const Value* m = arg(a, "message")) {
        if (type != event_type::ShowMessage) return err = "\"message\" belongs to the action \"message\".", false;
        std::uint32_t mid = e.messageId();
        if (mid == 0) {
            // (a free id not used by this script nor by texts queued in this call)
            formats::IniDoc probe = d.ini();
            mid = freeMessageId(s, probe);
            e.setMessageId(mid);
        }
        if (m->kind == Value::String) {
            texts.push_back({0, m->str});
        } else if (m->kind == Value::Object) {
            for (const auto& [k, v] : m->obj) {
                const int lang = textLanguageIndex(k);
                if (lang < 0) return err = "Message languages: en, fr, de, es, ru, uk, zh-CN, nl, ko-KR", false;
                texts.push_back({lang, v.str});
            }
        }
    } else if (adding && type == event_type::ShowMessage) {
        return err = "The action \"message\" needs \"message\": the text.", false;
    }
    if (const Value* w = arg(a, "when")) {
        std::vector<Value> list;
        if (w->kind == Value::Array) list = w->arr;
        else if (w->kind == Value::Object) list.push_back(*w);
        std::vector<std::pair<int, bool>> cs;
        for (const Value& cv : list) {
            const bool neg = argBool(cv, "not", false);
            const std::string t = squash(argStr(cv, "type"));
            if (t == "condition" || t == "existing") {
                const int n = argInt(cv, "number", argInt(cv, "index", -1));
                if (n < 0 || n >= int(s.conditions.size())) return err = "No condition C" + std::to_string(n) + " (see mission_get).", false;
                cs.push_back({n, neg});
                continue;
            }
            CondRaw cr{};
            if (!makeCondition(c, cv, player, cr, err)) return false;
            if (int(s.conditions.size()) >= s.maxConditions()) {
                if (s.extended) return err = "The mission holds no more conditions.", false;
                s.extended = true;
            }
            s.conditions.push_back(cr);
            cs.push_back({int(s.conditions.size()) - 1, neg});
        }
        if (cs.size() > 12) return err = "At most 12 conditions per event.", false;
        e.setConditions(cs);
    }
    return true;
}

std::string missionText(const EditorCore& c) {
    const MapDocument& d = c.document();
    std::string s;
    const BasicMission bm = readBasicMission(d);
    s += "Player side: " + std::to_string(bm.playerSide) + " (" + kHouses[c.sideHouse(bm.playerSide)] + ")\nSides in use:";
    const std::uint8_t used = missionSidesInUse(d);
    for (int i = 0; i < 8; ++i)
        if ((used & (1 << i)) || i == bm.playerSide || bm.sides[std::size_t(i)].computer || bm.sides[std::size_t(i)].credits > 0) {
            const BasicSide& b = bm.sides[std::size_t(i)];
            s += "\n  side " + std::to_string(i) + ": " + kHouses[b.house & 7] + ", credits " + std::to_string(b.credits) + ", tech " +
                 std::to_string(b.tech) + (b.computer ? ", computer player" : "") + (b.team ? ", team " + std::to_string(b.team) : "");
        }
    const MissionScript sc = c.script();
    const ScriptNames n = englishNames(c);
    s += "\n(Tool arguments number sides 0..7; the sentences below count from 1: \"side 2\" there = side 1 in arguments.)";
    s += "\nEvents (" + std::to_string(sc.events.size()) + " of " + std::to_string(sc.maxEvents()) + ", run every tick in this order while their conditions hold):";
    for (int i = 0; i < int(sc.events.size()); ++i) s += "\n  E" + std::to_string(i + 1) + ": " + describeRule(sc, i, n);
    s += "\nConditions (" + std::to_string(sc.conditions.size()) + " of " + std::to_string(sc.maxConditions()) + "):";
    for (int i = 0; i < int(sc.conditions.size()); ++i) s += "\n  C" + std::to_string(i) + ": " + describeCondition(sc.conditions[std::size_t(i)], i, n);
    if (sc.extended) s += "\n(The mission uses the community patch's extended format.)";
    const std::string brief = d.description(0);
    if (!brief.empty()) s += "\nBriefing: " + brief;
    return s;
}

// Conditions only `ei` used before an edit, now used by nobody: removed (highest first).
void dropOrphans(MissionScript& s, const std::vector<int>& candidates) {
    const std::vector<int> unused = unusedConditions(s);
    std::vector<int> drop;
    for (int ci : candidates)
        if (std::find(unused.begin(), unused.end(), ci) != unused.end()) drop.push_back(ci);
    std::sort(drop.rbegin(), drop.rend());
    drop.erase(std::unique(drop.begin(), drop.end()), drop.end());
    for (int ci : drop) deleteCondition(s, ci);
}

std::string infoText(EditorCore& c) {
    const MapDocument& d = c.document();
    std::ostringstream o;
    o << "Map \"" << d.name() << "\": " << d.width() << " x " << d.height() << ", tileset " << d.tileset() << ", "
      << (d.kind() == MapKind::Mission ? "mission" : "skirmish map") << ".\n";
    const Provenance& p = d.provenance();
    o << "Source: " << (p.kind == Provenance::UserPackage ? "user map " + p.sourceStem : p.kind == Provenance::Generated ? std::string("generated, not saved yet")
                                                                                       : p.kind == Provenance::New ? std::string("new, not saved yet")
                                                                                                                   : "a copy of " + p.sourceStem)
      << (c.history().modified() ? " (unsaved changes)" : "") << "\n";
    int cls[7] = {}, thin = 0, thick = 0;
    if (const TilesetKit* k = c.services().kit)
        for (int y = 0; y < d.height(); ++y)
            for (int x = 0; x < d.width(); ++x) {
                const CellData cd = d.cell(x, y);
                ++cls[int(k->classOf(std::uint16_t(cd.tile & 0x0FFF)))];
                thin += cd.spice == 1, thick += cd.spice == 2;
            }
    const double all = double(std::max(1, d.width() * d.height())) / 100.0;
    auto pct = [&](int n) {
        char b[16];
        std::snprintf(b, sizeof b, "%.1f%%", n / all);
        return std::string(b);
    };
    o << "Terrain: sand " << pct(cls[0]) << ", rock " << pct(cls[1] + cls[3]) << ", dunes " << pct(cls[2] + cls[4]) << ", cliffs " << pct(cls[5])
      << ", other " << pct(cls[6]) << ". Spice: " << thin << " thin + " << thick << " thick cells.\n";
    const auto st = starts(d);
    o << "Start positions (" << st.size() << "):";
    for (std::size_t i = 0; i < st.size(); ++i) o << " #" << i + 1 << " (" << st[i]->x << "," << st[i]->y << ")";
    int units = 0, blds = 0, worms = 0, blooms = 0, other = 0;
    for (const MapObject& m : d.objects()) {
        if (m.kind == ObjectKind::Unit) ++units;
        else if (m.kind == ObjectKind::Building) ++blds;
        else if (m.kind == ObjectKind::WormSpot) ++worms;
        else if (m.kind == ObjectKind::Bloom) ++blooms;
        else if (m.kind != ObjectKind::Start) ++other;
    }
    o << "\nObjects: " << units << " units, " << blds << " buildings, " << worms << " worm spots, " << blooms << " spice blooms, " << other << " other.";
    if (d.kind() == MapKind::Mission) {
        const MissionScript sc = c.script();
        o << "\nMission: " << sc.events.size() << " events, " << sc.conditions.size() << " conditions (mission_get shows them).";
    }
    o << "\nUndo: " << (c.history().canUndo() ? c.history().undoLabel() : "-") << ", redo: " << (c.history().canRedo() ? c.history().redoLabel() : "-") << "\n";
    o << checkText(c, 12);
    return o.str();
}

ToolResult fail(std::string text) { return {std::move(text), true, {}}; }

}  // namespace

// ---- read helpers shared with tests ----
char cellLetter(const EditorCore& c, int x, int y) {
    const MapDocument& d = c.document();
    const CellData cd = d.cell(x, y);
    if (cd.spice) return cd.spice == 2 ? 'S' : 's';
    const TilesetKit* k = c.services().kit;
    if (!k) return '?';
    switch (k->classOf(std::uint16_t(cd.tile & 0x0FFF))) {
    case TerrainClass::Sand: return '.';
    case TerrainClass::Rock:
    case TerrainClass::RockBorder: return '#';
    case TerrainClass::Dunes:
    case TerrainClass::DuneBorder: return '~';
    case TerrainClass::Cliff: return '^';
    default: return '%';
    }
}

namespace {
// The schematic palette (our own colours: never the tileset's art).
enum : std::uint8_t { kSand, kRock, kDunes, kCliff, kOther, kThin, kThick, kStart, kUnit, kBuilding, kWorm, kBloom, kText, kGrid, kOtherObj, kCount };
const std::vector<std::array<std::uint8_t, 3>> kPalette = {
    {222, 196, 140}, {120, 104, 92}, {236, 216, 160}, {60, 48, 44}, {150, 150, 130}, {232, 140, 40}, {200, 80, 20},
    {255, 255, 255}, {40, 120, 230}, {200, 40, 200}, {20, 160, 60}, {250, 60, 60}, {0, 0, 0}, {190, 170, 120}, {255, 230, 0}};
const std::array<std::array<std::uint8_t, 3>, 8> kSideColour = {{{50, 110, 230}, {200, 30, 30}, {30, 170, 70}, {170, 40, 200},
                                                                  {150, 120, 60}, {130, 130, 130}, {230, 140, 20}, {0, 0, 0}}};
// 3 x 5 digits (our own bitmaps), rows top to bottom, bit 2 = left.
constexpr std::uint8_t kDigits[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                                         {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
}  // namespace

std::vector<std::uint8_t> schematicPng(const EditorCore& c, int scale, int* outW, int* outH) {
    const MapDocument& d = c.document();
    const int W = d.width() * scale, H = d.height() * scale;
    std::vector<std::uint8_t> px(std::size_t(W) * std::size_t(H), kSand);
    std::vector<std::array<std::uint8_t, 3>> pal = kPalette;
    for (const auto& sc : kSideColour) pal.push_back(sc);  // 15.. = side colours
    auto put = [&](int x, int y, std::uint8_t v) {
        if (x >= 0 && y >= 0 && x < W && y < H) px[std::size_t(y) * std::size_t(W) + std::size_t(x)] = v;
    };
    for (int y = 0; y < d.height(); ++y)
        for (int x = 0; x < d.width(); ++x) {
            const char l = cellLetter(c, x, y);
            const std::uint8_t v = l == '#' ? kRock : l == '~' ? kDunes : l == '^' ? kCliff : l == '%' ? kOther : l == 's' ? kThin : l == 'S' ? kThick : kSand;
            for (int q = 0; q < scale; ++q)
                for (int p = 0; p < scale; ++p) put(x * scale + p, y * scale + q, v);
        }
    for (const MapObject& o : d.objects()) {
        std::uint8_t v = kOtherObj;
        int w = 1, h = 1;
        if (o.kind == ObjectKind::Building) {
            const auto fp = c.footprint(o);
            w = fp.first, h = fp.second;
        }
        if ((o.kind == ObjectKind::Unit || o.kind == ObjectKind::Building) && o.owner.kind == Owner::Side) v = std::uint8_t(kCount + (o.owner.index & 7));
        else if (o.kind == ObjectKind::WormSpot) v = kWorm;
        else if (o.kind == ObjectKind::Bloom) v = kBloom;
        else if (o.kind == ObjectKind::Start) continue;
        const int inset = o.kind == ObjectKind::Building ? 0 : std::max(0, scale / 4);
        for (int q = inset; q < h * scale - inset; ++q)
            for (int p = inset; p < w * scale - inset; ++p) put(o.x * scale + p, o.y * scale + q, v);
        if (o.kind == ObjectKind::Building && scale >= 3)  // an outline tells buildings from units
            for (int p = 0; p < w * scale; ++p) put(o.x * scale + p, o.y * scale, kText), put(o.x * scale + p, (o.y + h) * scale - 1, kText);
    }
    // Starts: a white box with the number.
    const auto st = starts(d);
    const int dig = std::max(1, scale / 2);  // digit pixel size
    for (std::size_t i = 0; i < st.size(); ++i) {
        const int cx = st[i]->x * scale + scale / 2, cy = st[i]->y * scale + scale / 2;
        const int bw = 5 * dig, bh = 7 * dig;
        for (int q = 0; q < bh; ++q)
            for (int p = 0; p < bw; ++p) put(cx - bw / 2 + p, cy - bh / 2 + q, kStart);
        const int n = int(i + 1) % 10;
        for (int r = 0; r < 5; ++r)
            for (int b = 0; b < 3; ++b)
                if (kDigits[n][r] & (4 >> b))
                    for (int q = 0; q < dig; ++q)
                        for (int p = 0; p < dig; ++p) put(cx - bw / 2 + (1 + b) * dig + p, cy - bh / 2 + (1 + r) * dig + q, kText);
    }
    if (outW) *outW = W;
    if (outH) *outH = H;
    return encodePng(W, H, px, pal);
}

// ---- the tool list ----
namespace {
struct ToolDef {
    const char* name;
    const char* description;
    const char* schema;  // inputSchema JSON
    bool write;
};
#define AREA                                                                                                                         \
    "\"rect\":{\"type\":\"object\",\"description\":\"{x,y,w,h} in cells\"},\"ellipse\":{\"type\":\"object\",\"description\":\"{x,y,w,h}: " \
    "the ellipse inside that box\"},\"circle\":{\"type\":\"object\",\"description\":\"{x,y,r}\"},\"cells\":{\"type\":\"array\","            \
    "\"description\":\"[[x,y],...]\"}"
#define SYM \
    "\"symmetry\":{\"type\":\"string\",\"enum\":[\"off\",\"left-right\",\"top-bottom\",\"both\",\"half-turn\"],\"description\":\"repeat the change mirrored (default off)\"}"
const ToolDef kTools[] = {
    {"list_maps",
     "Lists the maps the editor can open: the player's own user maps (editable) and the original game's maps and missions (marked "
     "\"original game data\": they cannot be opened here; the player must first open one in the game's editor and use Save copy).",
     "{\"type\":\"object\",\"properties\":{}}", false},
    {"open_map", "Opens one of the player's user maps (by the name list_maps gives) in the editor. Refused while the open map has unsaved changes (save first, or discard_changes after asking the player).",
     "{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"discard_changes\":{\"type\":\"boolean\"}},\"required\":[\"name\"]}", true},
    {"new_map",
     "Starts a new empty map (plain sand). kind \"mission\" for a single-player mission with events (then: mission_set_sides, "
     "place_base, mission_add_event), \"skirmish\" for a skirmish / multiplayer map (then: set_start for 2-8 players). Sizes 32..128 "
     "work in the original game too; larger maps (up to the build's limit) are OpenD2K only. Tilesets: BLOXBGBS (default desert), "
     "BLOXBASE, BLOXBAT, BLOXICE, BLOXTREE, BLOXWAST, BLOXXMAS (only those the player's game has). Instead of painting by hand, "
     "`generate` makes a whole terrain.",
     "{\"type\":\"object\",\"properties\":{\"width\":{\"type\":\"integer\",\"default\":64},\"height\":{\"type\":\"integer\",\"default\":64},"
     "\"tileset\":{\"type\":\"string\",\"default\":\"BLOXBGBS\"},\"kind\":{\"type\":\"string\",\"enum\":[\"skirmish\",\"mission\"],\"default\":\"skirmish\"},"
     "\"name\":{\"type\":\"string\",\"description\":\"the map's title\"},\"discard_changes\":{\"type\":\"boolean\",\"description\":\"drop unsaved changes of the open map (ask the player first)\"}}}",
     true},
    {"map_info", "Size, tileset, kind, terrain shares, spice, start positions, object counts, undo state and the Check map issues of the open map.",
     "{\"type\":\"object\",\"properties\":{}}", false},
    {"get_region",
     "The open map as text, one letter per cell (at most 64 x 64 per call): '.' sand, '#' rock (buildable), '~' dunes, '^' cliff, "
     "'%' other / rough, 's' thin spice, 'S' thick spice; then the objects inside (kind, name, side, cell). Never the original tile art.",
     "{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},\"w\":{\"type\":\"integer\",\"default\":64},"
     "\"h\":{\"type\":\"integer\",\"default\":64}}}",
     false},
    {"preview",
     "A schematic PNG of the whole map (our own colours, not the game's graphics): sand light tan, rock grey-brown, dunes pale, cliffs dark, "
     "spice orange / dark orange, start positions white boxes with their number, units small squares and buildings outlined blocks in the "
     "side colour (0 blue, 1 red, 2 green, 3 purple, 4 brown, 5 grey, 6 orange, 7 black), worm spots green, spice blooms red.",
     "{\"type\":\"object\",\"properties\":{\"scale\":{\"type\":\"integer\",\"description\":\"pixels per cell (default: fits 512 px)\"}}}", false},
    {"paint_terrain",
     "Paints sand, rock or dunes over an area with the editor's class brush (borders are made automatically; cliffs and special tiles stay "
     "unless overwrite). Rock is where buildings go; vehicles cross sand, rock and dunes; sandworms only travel on sand and dunes. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"class\":{\"type\":\"string\",\"enum\":[\"sand\",\"rock\",\"dunes\"]}," AREA "," SYM
     ",\"overwrite\":{\"type\":\"boolean\",\"default\":false}},\"required\":[\"class\"]}",
     true},
    {"place_spice",
     "Puts spice on the sand cells of an area (rock and dunes get none): kind thin, thick, or none to remove it. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"kind\":{\"type\":\"string\",\"enum\":[\"thin\",\"thick\",\"none\"],\"default\":\"thin\"}," AREA "," SYM "}}",
     true},
    {"set_start",
     "Places a start position (a player's flag) at a cell; `number` (1..8, see map_info) moves that existing start instead. Skirmish maps "
     "need 2..8 starts on buildable rock with room for a base. On a mission a start becomes a base with place_base. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},\"number\":{\"type\":\"integer\"}," SYM
     "},\"required\":[\"x\",\"y\"]}",
     true},
    {"place_base",
     "Missions only: turns a start position into a ready base for a side, using the editor's start kits (kit: 0 MCV + army, 1 outpost, "
     "2 base, 3 full base; army: 0..10 extra starting units). Places the start first when there is none at x,y. Set the side's house "
     "with mission_set_sides first. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},\"side\":{\"type\":\"integer\"},"
     "\"kit\":{\"type\":\"integer\",\"default\":2},\"army\":{\"type\":\"integer\",\"default\":3}},\"required\":[\"x\",\"y\",\"side\"]}",
     true},
    {"place_object",
     "Places one object: a unit or building (by its name in the game data, e.g. \"Light Infantry\", \"Construction Yard\", for side 0..7; a "
     "building's x,y is its top-left cell), a worm_spot (where sandworms appear), a bloom (spice bloom; regrowth 0..4 = 5/10/25/50/unlimited), "
     "or a decoration-free marker. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"kind\":{\"type\":\"string\",\"enum\":[\"unit\",\"building\",\"worm_spot\",\"bloom\"]},"
     "\"name\":{\"type\":\"string\"},\"side\":{\"type\":\"integer\",\"default\":0},\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},"
     "\"facing\":{\"type\":\"integer\",\"description\":\"0..7\"},\"regrowth\":{\"type\":\"integer\"}," SYM "},\"required\":[\"kind\",\"x\",\"y\"]}",
     true},
    {"remove_object", "Removes the object (unit, building, start, worm spot, bloom) whose anchor is at x,y. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"}," SYM "},\"required\":[\"x\",\"y\"]}", true},
    {"generate",
     "Replaces the whole map with the map generator's result (one undo step). `recipe` is a map code (\"OD2K-...\") or key=value text, e.g. "
     "\"size=96x96,players=2,layout=mirror-lr,seed=7,rock=60,spice=50\" (same recipe = same map). Keys: see `generator_options`.",
     "{\"type\":\"object\",\"properties\":{\"recipe\":{\"type\":\"string\"}},\"required\":[\"recipe\"]}", true},
    {"generator_options", "The generator's recipe keys with their ranges and meaning (for `generate`).", "{\"type\":\"object\",\"properties\":{}}", false},
    {"resize", "Changes the map size (32..the build's limit); anchor 0..8 (0 top-left, 4 centre, 8 bottom-right) says where the old map stays. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"width\":{\"type\":\"integer\"},\"height\":{\"type\":\"integer\"},\"anchor\":{\"type\":\"integer\",\"default\":4}},"
     "\"required\":[\"width\",\"height\"]}",
     true},
    {"set_map_info",
     "Sets the map's name, author and description (a mission's briefing), in one language (en default; fr, de, es, ru, uk, zh-CN, nl, ko-KR), and the "
     "number of players of a skirmish map. One undo step per field.",
     "{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"author\":{\"type\":\"string\"},\"description\":{\"type\":\"string\"},"
     "\"language\":{\"type\":\"string\",\"default\":\"en\"},\"players\":{\"type\":\"integer\"}}}",
     true},
    {"mission_get",
     "The mission as readable sentences: the player's side, every side's house / credits / tech / computer player, the events (E1, E2 ...: "
     "\"When <conditions>: <action>\") and the conditions (C0, C1 ...). Events run every tick, in order, while all their conditions hold.",
     "{\"type\":\"object\",\"properties\":{}}", false},
    {"mission_set_sides",
     "Missions: the player's side and each side's house (Atreides, Harkonnen, Ordos, Emperor, Fremen, Smugglers, Mercenaries), credits, tech "
     "level 1..9, computer player on / off and team (equal non-zero teams are allies). A new mission already has the rule \"destroy every "
     "enemy to win, lose when you have nothing left\"; it covers every side that owns objects. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"player_side\":{\"type\":\"integer\"},\"sides\":{\"type\":\"array\",\"items\":{\"type\":\"object\","
     "\"properties\":{\"side\":{\"type\":\"integer\"},\"house\":{\"type\":\"string\"},\"credits\":{\"type\":\"integer\"},\"tech\":{\"type\":\"integer\"},"
     "\"computer\":{\"type\":\"boolean\"},\"team\":{\"type\":\"integer\"}},\"required\":[\"side\"]}}}}",
     true},
    {"mission_add_event",
     "Adds a mission rule: an `action` that runs when all `when` conditions hold. Actions: reinforcements (a carryall brings `units` for "
     "`side` to x,y; deploy guard/attack/retreat/stay, default attack), units_appear, starport_delivery, message, win, lose, reveal_map, "
     "show_timer, hide_timer, berserk, set_credits, set_tech, allegiance, set_flag, nothing. Conditions (`when`, a list; each may have "
     "\"not\": true): {type: interval, start, every, times} = REPEATING: true first after `start`, then every `every`, `times` times in all "
     "(e.g. waves of reinforcements); {type: time, at, compare: at|after|before|every}; {type: base_destroyed, side}; {type: "
     "units_destroyed, side}; {type: has_building, side, building}; {type: has_unit, side, unit}; {type: sees_tile, x, y}; {type: "
     "credits, amount}; {type: casualties, side, amount}; {type: condition, number} reuses an existing condition. Times are \"m:ss\" "
     "game time or seconds. Example, three waves of 4 units for side 1 every 3 minutes from 2:00: {action: reinforcements, side: 1, "
     "units: [..4 names..], x: 10, y: 5, when: [{type: interval, start: \"2:00\", every: \"3:00\", times: 3}]}. One undo step.",
     "{\"type\":\"object\",\"properties\":{\"action\":{\"type\":\"string\"},\"side\":{\"type\":\"integer\"},\"units\":{\"type\":\"array\",\"items\":"
     "{\"type\":\"string\"}},\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},\"deploy\":{\"type\":\"string\"},\"message\":{\"description\":"
     "\"text, or {en, fr, de, es, ru, uk, zh-CN, nl, ko-KR}\"},\"value\":{\"type\":\"integer\"},\"flag\":{\"type\":\"integer\"},\"other_side\":{\"type\":"
     "\"integer\"},\"relation\":{\"type\":\"string\"},\"when\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}},\"position\":{\"type\":\"integer\","
     "\"description\":\"insert as event number (default: last)\"}},\"required\":[\"action\"]}",
     true},
    {"mission_edit_event",
     "Changes event E<number> (see mission_get): any field of mission_add_event; `when` replaces its conditions (conditions nobody uses any "
     "more are removed). One undo step.",
     "{\"type\":\"object\",\"properties\":{\"number\":{\"type\":\"integer\"},\"action\":{\"type\":\"string\"},\"side\":{\"type\":\"integer\"},"
     "\"units\":{\"type\":\"array\"},\"x\":{\"type\":\"integer\"},\"y\":{\"type\":\"integer\"},\"deploy\":{\"type\":\"string\"},\"message\":{},"
     "\"value\":{\"type\":\"integer\"},\"when\":{\"type\":\"array\"}},\"required\":[\"number\"]}",
     true},
    {"mission_remove_event", "Removes event E<number> (and conditions only it used). One undo step.",
     "{\"type\":\"object\",\"properties\":{\"number\":{\"type\":\"integer\"}},\"required\":[\"number\"]}", true},
    {"check_map", "Runs Check map: errors (the map cannot be played or tested) and warnings, with cells.", "{\"type\":\"object\",\"properties\":{}}",
     false},
    {"undo", "Undoes the last change (also the player's own). `steps` default 1.", "{\"type\":\"object\",\"properties\":{\"steps\":{\"type\":\"integer\"}}}", true},
    {"redo", "Redoes an undone change.", "{\"type\":\"object\",\"properties\":{\"steps\":{\"type\":\"integer\"}}}", true},
    {"save",
     "Saves the map as the player's user map (in the user maps folder; never into the game's files). `name` = a title for a NEW map or a "
     "copy; without it a user map saves in place. A playable mission then appears in the game's Custom missions list, a skirmish map in "
     "Skirmish.",
     "{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"copy\":{\"type\":\"boolean\",\"default\":false}}}", true},
    {"test_map",
     "Live link only (the game running with the editor open): starts the editor's Test game on the open map so the player can play it at "
     "once. Back in the editor afterwards. The map must pass Check map.",
     "{\"type\":\"object\",\"properties\":{}}", true},
};
#undef AREA
#undef SYM
const char* const kLinkTools[][3] = {
    {"connect_game",
     "Connects to the running OpenD2K game so every change shows live in its editor (and the player can undo it). Ask the player for the "
     "6-digit code in the game: Editor, \"AI assistant\" (the connection must be switched on there). Without a connection the tools work "
     "on files in the user maps folder.",
     "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\"}},\"required\":[\"code\"]}"},
    {"disconnect_game", "Leaves the running game; the tools work on files again.", "{\"type\":\"object\",\"properties\":{}}"},
};
}  // namespace

bool EditorTools::known(const std::string& name) {
    for (const ToolDef& t : kTools)
        if (name == t.name) return true;
    return false;
}

std::string EditorTools::listJson(bool linkTools) const {
    std::string o = "[";
    bool first = true;
    auto add = [&](const char* name, const char* desc, const char* schema) {
        o += (first ? "" : ",") + std::string("{\"name\":") + quote(name) + ",\"description\":" + quote(desc) + ",\"inputSchema\":" + schema + "}";
        first = false;
    };
    for (const ToolDef& t : kTools) add(t.name, t.description, t.schema);
    if (linkTools)
        for (const auto& t : kLinkTools) add(t[0], t[1], t[2]);
    return o + "]";
}

ToolResult EditorTools::call(const std::string& name, const Value& a) {
    EditorCore& c = host_.core();
    std::string err;
    if (name == "list_maps") {
        std::string s;
        int originals = 0;
        for (const MapEntry& m : host_.listMaps()) {
            if (m.original) {
                ++originals;
                continue;
            }
            s += "\n  " + m.name + ": \"" + m.title + "\", " + std::to_string(m.width) + " x " + std::to_string(m.height) + ", " +
                 (m.mission ? "mission" : std::to_string(m.players) + " players") + (m.playable ? "" : " (draft)");
        }
        std::string o = s.empty() ? "User maps: none yet (new_map or generate makes one; save keeps it)." : "User maps (open_map takes the name):" + s;
        if (originals)
            o += "\nAlso " + std::to_string(originals) + " original game maps / missions and other content the player has: not available to the "
                 "assistant (the player's copy of copyrighted data). The player can open one in the game's editor and use Save copy to make "
                 "it their own user map.";
        return {o};
    }
    // A new document cannot be undone: unsaved work of the player is kept unless the assistant was told to drop it.
    const bool unsaved = c.hasDocument() && c.history().modified() && !argBool(a, "discard_changes", false);
    const char* const kUnsaved = "The open map has unsaved changes. Save it first (save), or ask the player and pass \"discard_changes\": true.";
    if (name == "new_map" && unsaved) return fail(kUnsaved);
    if (name == "open_map") {
        const std::string want = argStr(a, "name");
        for (const MapEntry& m : host_.listMaps())
            if (lower(fs_stem(m.name)) == lower(fs_stem(want)) && m.original)
                return fail("\"" + m.name + "\" is original game data (the player's copy of the original game). It is not sent to an AI "
                            "assistant. The player can open it in the game's editor (Editor, Open) and use Save copy; the copy is then a "
                            "user map that open_map can open.");
        if (unsaved) return fail(kUnsaved);
        if (!host_.openUserMap(want, err)) return fail(err.empty() ? "No user map \"" + want + "\" (list_maps shows them)." : err);
        host_.changed(name, "opened " + want, false);
        return {infoText(c)};
    }
    if (name == "new_map") {
        const int w = argInt(a, "width", 64), h = argInt(a, "height", 64);
        const int maxSide = c.services().maxSide > 0 ? c.services().maxSide : kClassicMax;
        if (w < EditorCore::kNewMin || h < EditorCore::kNewMin || w > maxSide || h > maxSide)
            return fail("Sizes are " + std::to_string(EditorCore::kNewMin) + ".." + std::to_string(maxSide) + " cells per side.");
        std::string ts = argStr(a, "tileset", "BLOXBGBS");
        for (char& ch : ts) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (ts.size() > 4 && ts.substr(ts.size() - 4) == ".R16") ts.resize(ts.size() - 4);
        const bool mission = lower(argStr(a, "kind", "skirmish")) == "mission";
        if (!host_.newMap(w, h, ts, mission, err)) return fail(err);
        if (has(a, "name")) field(c, EditorCore::kFieldName, 0, argStr(a, "name"));
        host_.changed(name, "new map", false);
        return {"New " + std::string(mission ? "mission" : "skirmish map") + " " + std::to_string(w) + " x " + std::to_string(h) + " (" + ts +
                "), plain sand.\n" + checkText(c, 6)};
    }
    if (!c.hasDocument()) return fail("No map is open: new_map, open_map or generate first.");
    const MapDocument& d = c.document();
    const int W = d.width(), H = d.height();

    if (name == "map_info") return {infoText(c)};
    if (name == "check_map") return {checkText(c, 60)};
    if (name == "mission_get") {
        if (d.kind() != MapKind::Mission) return {"This is a skirmish map (no mission events). new_map with kind \"mission\" makes a mission."};
        return {missionText(c)};
    }
    if (name == "get_region") {
        const int x0 = std::clamp(argInt(a, "x", 0), 0, W - 1), y0 = std::clamp(argInt(a, "y", 0), 0, H - 1);
        const int w = std::clamp(argInt(a, "w", 64), 1, 64), h = std::clamp(argInt(a, "h", 64), 1, 64);
        const int x1 = std::min(W, x0 + w), y1 = std::min(H, y0 + h);
        std::string s = "Cells x " + std::to_string(x0) + ".." + std::to_string(x1 - 1) + ", y " + std::to_string(y0) + ".." + std::to_string(y1 - 1) +
                        " (map " + std::to_string(W) + " x " + std::to_string(H) + "; '.' sand '#' rock '~' dunes '^' cliff '%' other 's'/'S' spice):\n";
        for (int y = y0; y < y1; ++y) {
            char b[8];
            std::snprintf(b, sizeof b, "%4d ", y);
            s += b;
            for (int x = x0; x < x1; ++x) s.push_back(cellLetter(c, x, y));
            s.push_back('\n');
        }
        std::string objs;
        const auto st = starts(d);
        for (const MapObject& o : d.objects()) {
            if (o.x < x0 || o.y < y0 || o.x >= x1 || o.y >= y1) continue;
            std::string label = kindName(o.kind);
            if (o.kind == ObjectKind::Start)
                for (std::size_t i = 0; i < st.size(); ++i)
                    if (st[i] == &o) label = "start #" + std::to_string(i + 1);
            const std::string nm = c.objectName(o);
            objs += "\n  " + label + (nm.empty() ? "" : " \"" + nm + "\"") + ownerText(o) + " at " + std::to_string(o.x) + "," + std::to_string(o.y);
        }
        return {s + (objs.empty() ? "Objects: none." : "Objects:" + objs)};
    }
    if (name == "preview") {
        int scale = argInt(a, "scale", 0);
        if (scale <= 0) scale = std::clamp(512 / std::max(W, H), 1, 8);
        scale = std::clamp(scale, 1, 8);
        int pw = 0, ph = 0;
        ToolResult r;
        r.png = schematicPng(c, scale, &pw, &ph);
        r.text = "Schematic preview " + std::to_string(pw) + " x " + std::to_string(ph) + " px (" + std::to_string(scale) + " px per cell).";
        return r;
    }
    if (name == "generator_options") {
        std::string s = "Recipe keys for generate (key=value, comma separated; or a map code):\n  size=WxH (32..the build's limit)";
        for (const mapgen::OptionRow& r : mapgen::optionRows()) {
            if (std::string(r.id) == "size") continue;
            s += "\n  " + std::string(r.id) + "=";
            if (r.kind == mapgen::OptionKind::Choice) {
                for (std::size_t i = 0; i < r.choices.size(); ++i) s += (i ? "|" : "") + std::string(r.choices[i]);
            } else if (r.kind == mapgen::OptionKind::Switch) {
                s += "0|1";
            } else {
                s += std::to_string(r.min) + ".." + std::to_string(r.max);
            }
            s += " (default " + std::to_string(r.def) + "): " + r.label + (r.hint && *r.hint ? std::string(". ") + r.hint : std::string());
        }
        return {s};
    }

    // ---- writes ----
    ready(c);
    const std::size_t steps = c.history().size();
    const std::uint32_t rev = d.revision();
    auto done = [&](std::string summary, bool mission = false) -> ToolResult {
        if (d.revision() == rev) return {summary + "\n(Nothing changed.)"};
        host_.changed(name, summary, mission);
        return {summary + " Undo: \"" + c.history().undoLabel() + "\".\n" + checkText(c, 8)};
    };
    (void)steps;

    if (name == "paint_terrain") {
        const std::string k = lower(argStr(a, "class"));
        const TerrainClass cls = k == "rock" ? TerrainClass::Rock : k == "dunes" || k == "dune" ? TerrainClass::Dunes : k == "sand" ? TerrainClass::Sand : TerrainClass::Other;
        if (cls == TerrainClass::Other) return fail("class: sand, rock or dunes");
        const TilesetKit* kit = c.services().kit;
        if (!kit) return fail("The tileset's data is not loaded.");
        int group = -1;
        for (std::size_t i = 0; i < kit->paintGroups().size(); ++i)
            if (kit->paintGroups()[i].cls == cls) group = int(i);
        if (group < 0) return fail("This tileset has no plain " + k + " tiles.");
        std::vector<std::pair<int, int>> cells;
        if (!areaCells(a, W, H, cells, err)) return fail(err);
        const int sym = symmetryOf(argStr(a, "symmetry"));
        if (sym < 0) return fail("symmetry: off, left-right, top-bottom, both, half-turn");
        ToolScope scope(c, sym);
        c.apply({EditorAction::PaletteItem, ItemId(1) << 16 | ItemId(group)});  // (the palette shows the class)
        c.paintArea(cells, cls, argBool(a, "overwrite", false));
        return done("Painted " + k + " over " + std::to_string(cells.size()) + " cells.");
    }
    if (name == "place_spice") {
        const std::string k = lower(argStr(a, "kind", "thin"));
        const int kind = k == "thick" ? 2 : k == "none" || k == "erase" || k == "remove" ? 0 : 1;
        std::vector<std::pair<int, int>> cells;
        if (!areaCells(a, W, H, cells, err)) return fail(err);
        const int sym = symmetryOf(argStr(a, "symmetry"));
        if (sym < 0) return fail("symmetry: off, left-right, top-bottom, both, half-turn");
        ToolScope scope(c, sym);
        c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Spice)});
        field(c, EditorCore::kFieldSpiceKind, kind);
        stroke(c, cells);
        int thin = 0, thick = 0;
        for (const auto& [x, y] : cells) thin += d.cell(x, y).spice == 1, thick += d.cell(x, y).spice == 2;
        return done(kind ? "Spice: " + std::to_string(thin + thick) + " of the " + std::to_string(cells.size()) + " cells now hold spice (only sand takes it)."
                         : "Removed spice from " + std::to_string(cells.size()) + " cells.");
    }
    if (name == "set_start" || name == "place_object" || name == "remove_object") {
        const int x = argInt(a, "x", -1), y = argInt(a, "y", -1);
        if (!d.inside(x, y)) return fail("x,y must be inside the map (0.." + std::to_string(W - 1) + ", 0.." + std::to_string(H - 1) + ").");
        const int sym = symmetryOf(argStr(a, "symmetry"));
        if (sym < 0) return fail("symmetry: off, left-right, top-bottom, both, half-turn");
        ToolScope scope(c, sym);
        if (name == "remove_object") {
            const MapObject* o = d.objectAt(x, y);
            if (!o) return fail("No object has its anchor at " + std::to_string(x) + "," + std::to_string(y) + " (get_region lists them).");
            const std::string what = kindName(o->kind);
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Unit)});
            stroke(c, {{x, y}}, 3);
            return done("Removed the " + what + " at " + std::to_string(x) + "," + std::to_string(y) + ".");
        }
        if (name == "set_start") {
            const int n = argInt(a, "number", 0);
            if (n > 0) {
                const auto st = starts(d);
                if (n > int(st.size())) return fail("There is no start #" + std::to_string(n) + " (map_info lists them).");
                // Move: one step (remove + place in one stroke would be two tools): remove, place, then merge is not
                // possible in History - so the move is two steps, said in the summary.
                const int ox = st[std::size_t(n - 1)]->x, oy = st[std::size_t(n - 1)]->y;
                c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
                stroke(c, {{ox, oy}}, 3);
            }
            if (const MapObject* o = d.objectAt(x, y); o && o->kind != ObjectKind::Start)
                return fail("Cell " + std::to_string(x) + "," + std::to_string(y) + " holds a " + kindName(o->kind) + "; remove it first.");
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
            stroke(c, {{x, y}});
            if (!c.message().empty() && c.message().find("At most 8") != std::string::npos && !(d.objectAt(x, y) && d.objectAt(x, y)->kind == ObjectKind::Start))
                return fail("At most 8 start positions.");
            const auto st = starts(d);
            std::string list;
            for (std::size_t i = 0; i < st.size(); ++i) list += " #" + std::to_string(i + 1) + " (" + std::to_string(st[i]->x) + "," + std::to_string(st[i]->y) + ")";
            return done("Start positions now:" + list + "." + (n > 0 ? " (A move is two undo steps.)" : ""));
        }
        // place_object
        const std::string kind = lower(argStr(a, "kind"));
        const int side = std::clamp(argInt(a, "side", 0), 0, 7);
        field(c, EditorCore::kFieldSide, side);
        if (has(a, "facing")) field(c, EditorCore::kFieldFacing, argInt(a, "facing", 0) & 7);
        if (kind == "unit" || kind == "building") {
            std::string known;
            const int g = kind == "unit" ? unitGroupByName(c, argStr(a, "name"), side, &known) : buildingGroupByName(c, argStr(a, "name"), side, &known);
            if (g < 0) return fail("Unknown " + kind + " \"" + argStr(a, "name") + "\" for side " + std::to_string(side) + " (" + kHouses[c.sideHouse(side)] + "). It has: " + known);
            c.apply({EditorAction::PaletteItem, (kind == "unit" ? ItemId(21) : ItemId(22)) << 16 | ItemId(g)});
            field(c, EditorCore::kFieldSide, side);  // (the palette may reset it)
        } else if (kind == "worm_spot" || kind == "worm" || kind == "wormspot") {
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Worm)});
        } else if (kind == "bloom" || kind == "spice_bloom") {
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Bloom)});
            field(c, EditorCore::kFieldBloomKind, std::clamp(argInt(a, "regrowth", 4), 0, 4));
        } else if (kind == "start") {
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
        } else {
            return fail("kind: unit, building, worm_spot or bloom");
        }
        stroke(c, {{x, y}});
        const MapObject* o = d.objectAt(x, y);
        if (!c.message().empty() && d.revision() == rev) return fail(c.message());
        return done("Placed " + std::string(o ? kindName(o->kind) : kind.c_str()) + (o && !c.objectName(*o).empty() ? " \"" + c.objectName(*o) + "\"" : "") +
                    (o ? ownerText(*o) : "") + " at " + std::to_string(x) + "," + std::to_string(y) + ".");
    }
    if (name == "place_base") {
        if (d.kind() != MapKind::Mission) return fail("place_base is for missions (on a skirmish map the game builds the bases from the starts).");
        const int x = argInt(a, "x", -1), y = argInt(a, "y", -1), side = std::clamp(argInt(a, "side", 0), 0, 7);
        const int kit = std::clamp(argInt(a, "kit", 2), 0, game::kStartKitLevels - 1), army = std::clamp(argInt(a, "army", 3), 0, 10);
        if (!d.inside(x, y)) return fail("x,y must be inside the map.");
        if (!game::skirmishHouseValid(c.sideHouse(side)))
            return fail("Side " + std::to_string(side) + " is " + kHouses[c.sideHouse(side)] + ": start kits exist for Atreides, Harkonnen, Ordos and Emperor (mission_set_sides).");
        ToolScope scope(c, 0);
        if (!(d.objectAt(x, y) && d.objectAt(x, y)->kind == ObjectKind::Start)) {
            if (d.objectAt(x, y)) return fail("Cell " + std::to_string(x) + "," + std::to_string(y) + " holds another object.");
            c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
            stroke(c, {{x, y}});
        }
        const MissionKitPlan plan = planMissionKit(d, c.services(), x, y, side, kit, army);
        if (!plan.valid()) {
            if (d.revision() != rev) c.apply({EditorAction::Undo});  // (the flag placed above)
            return fail(std::string("No base fits here: ") + (*plan.error ? plan.error : "the start kit has no room (buildable rock around the start).") +
                        " Bases need buildable rock around the cell (paint_terrain rock, about 12 x 12).");
        }
        c.apply({EditorAction::PaletteItem, ItemId(23) << 16 | ItemId(kit)});
        field(c, EditorCore::kFieldKitSide, side);
        field(c, EditorCore::kFieldArmy, army);
        PointerEvent e;
        e.phase = PointerEvent::Down, e.cellX = x, e.cellY = y, e.button = 1;
        c.pointer(e);
        e.phase = PointerEvent::Up;
        c.pointer(e);
        c.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Select)});  // (leave the kit stamp)
        int bl = 0, un = 0;
        for (const MapObject& o : plan.objects) bl += o.kind == ObjectKind::Building, un += o.kind == ObjectKind::Unit;
        return done("Base for side " + std::to_string(side) + " (" + kHouses[c.sideHouse(side)] + ", kit " + game::startKit(kit).name + "): " +
                    std::to_string(bl) + " buildings, " + std::to_string(un) + " units around " + std::to_string(x) + "," + std::to_string(y) + ".");
    }
    if (name == "generate") {
        if (!c.generator.available()) return fail("The map generator is not available with this game data.");
        const std::string recipe = argStr(a, "recipe");
        mapgen::Recipe r;
        std::string why;
        if (!mapgen::parseRecipe(recipe, r, &why)) return fail("Not a recipe: " + why + " (generator_options lists the keys).");
        const bool mission = d.kind() == MapKind::Mission;
        c.generator.set(1993 /* MapgenBackend::kFieldCode */, 0, mapgen::mapCode(r));
        c.generator.accept(d);
        host_.finishGenerator();
        c.tick();
        if (d.revision() == rev) return fail("The generator did not finish: " + (c.generator.report().empty() ? std::string("unknown reason") : c.generator.report()[0]));
        if (mission) field(c, EditorCore::kFieldKind, 1);  // (keep a mission a mission: one more step)
        std::string rep;
        for (const std::string& l : c.generator.report()) rep += "\n  " + l;
        return done("Generated " + std::to_string(c.document().width()) + " x " + std::to_string(c.document().height()) + ":" + rep + "\n");
    }
    if (name == "resize") {
        c.apply({EditorAction::Resize});
        field(c, EditorCore::kFieldResizeWidth, argInt(a, "width", W));
        field(c, EditorCore::kFieldResizeHeight, argInt(a, "height", H));
        field(c, EditorCore::kFieldResizeAnchor, argInt(a, "anchor", 4));
        c.apply({EditorAction::DialogButton, EditorCore::kBtnOk});
        return done("Resized to " + std::to_string(c.document().width()) + " x " + std::to_string(c.document().height()) + ". " + c.message());
    }
    if (name == "set_map_info") {
        const std::string l = argStr(a, "language", "en");
        const int lang = textLanguageIndex(l);
        if (lang < 0) return fail("Unknown map language: " + l);
        const int old = c.textLanguage;
        c.textLanguage = lang;
        std::string what;
        if (has(a, "name")) field(c, EditorCore::kFieldName, 0, argStr(a, "name")), what += " name";
        if (has(a, "author")) field(c, EditorCore::kFieldAuthor, 0, argStr(a, "author")), what += " author";
        if (has(a, "description")) field(c, EditorCore::kFieldDescription, 0, argStr(a, "description")), what += d.kind() == MapKind::Mission ? " briefing" : " description";
        if (has(a, "players")) field(c, EditorCore::kFieldPlayers, argInt(a, "players", 2)), what += " players";
        c.textLanguage = old;
        return done("Set" + (what.empty() ? std::string(" nothing") : what) + " (" + textLanguageCode(lang) + ").");
    }
    if (name == "mission_set_sides") {
        if (d.kind() != MapKind::Mission) return fail("Sides belong to missions (new_map kind \"mission\").");
        BasicMission bm = readBasicMission(d);
        if (has(a, "player_side")) bm.playerSide = std::clamp(argInt(a, "player_side", 0), 0, 7);
        if (const Value* l = arg(a, "sides"); l && l->kind == Value::Array)
            for (const Value& sv : l->arr) {
                const int s = argInt(sv, "side", -1);
                if (s < 0 || s > 7) return fail("Each side needs \"side\": 0..7.");
                BasicSide& b = bm.sides[std::size_t(s)];
                if (const Value* h = arg(sv, "house")) {
                    const int hv = houseByName(h);
                    if (hv < 0) return fail("Unknown house \"" + h->str + "\": Atreides, Harkonnen, Ordos, Emperor, Fremen, Smugglers, Mercenaries.");
                    b.house = hv;
                }
                if (has(sv, "credits")) b.credits = std::uint32_t(std::clamp(argInt(sv, "credits", 0), 0, 1000000));
                if (has(sv, "tech")) b.tech = std::clamp(argInt(sv, "tech", 1), 1, 9);
                if (has(sv, "computer")) b.computer = argBool(sv, "computer", false);
                if (has(sv, "team")) b.team = std::clamp(argInt(sv, "team", 0), 0, 4);
            }
        DocumentMeta after = writeBasicMission(d, bm, missionSidesInUse(d));
        after.hadIni = true;
        c.changeMeta("Mission", std::move(after));
        return done(missionText(c), true);
    }
    if (name == "mission_add_event" || name == "mission_edit_event" || name == "mission_remove_event") {
        if (d.kind() != MapKind::Mission) return fail("Events belong to missions (new_map kind \"mission\").");
        MissionScript s = c.script();
        std::vector<std::pair<int, std::string>> texts;
        int at = -1;
        const char* label = "Add event";
        if (name == "mission_add_event") {
            const ActionDef* ad = actionByName(argStr(a, "action"));
            if (!ad) {
                std::string list;
                for (const ActionDef& x : kActions) list += std::string(list.empty() ? "" : "; ") + x.name + ": " + x.help;
                return fail("Unknown action. Actions: " + list);
            }
            if (int(s.events.size()) >= s.maxEvents()) {
                if (s.extended) return fail("The mission holds no more events.");
                s.extended = true;
            }
            const int player = readBasicMission(d).playerSide;
            EventRaw r = newEvent(ad->type, has(a, "side") ? argInt(a, "side", player) : player, W, H);
            if (!buildEvent(c, a, s, r, texts, true, err)) return fail(err);
            at = std::clamp(argInt(a, "position", int(s.events.size()) + 1) - 1, 0, int(s.events.size()));
            s.events.insert(s.events.begin() + at, r);
        } else {
            const int n = argInt(a, "number", 0);
            if (n < 1 || n > int(s.events.size())) return fail("No event E" + std::to_string(n) + " (mission_get lists them).");
            at = n - 1;
            const std::vector<std::pair<int, bool>> oldConds = EventView{s.events[std::size_t(at)]}.conditions();
            std::vector<int> cand;
            for (const auto& [ci, neg] : oldConds) cand.push_back(ci);
            if (name == "mission_remove_event") {
                if (s.extended && at + 1 != int(s.events.size())) return fail("In the extended format only the last event can be removed (others are referenced by number).");
                deleteEvent(s, at);
                dropOrphans(s, cand);
                label = "Delete event";
                at = -1;
            } else {
                EventRaw r = s.events[std::size_t(at)];
                if (has(a, "action")) {
                    const ActionDef* ad = actionByName(argStr(a, "action"));
                    if (!ad) return fail("Unknown action.");
                    if (ad->type != EventView{r}.type()) {
                        EventRaw fresh = newEvent(ad->type, EventView{r}.side(), W, H);
                        EventView{fresh}.setConditions(EventView{r}.conditions());
                        r = fresh;
                    }
                }
                if (!buildEvent(c, a, s, r, texts, false, err)) return fail(err);
                s.events[std::size_t(at)] = r;
                if (has(a, "when")) dropOrphans(s, cand);
                label = "Edit event";
            }
        }
        auto extra = [texts, mid = at >= 0 ? EventView{s.events[std::size_t(at)]}.messageId() : 0u](DocumentMeta& meta) {
            for (const auto& [lang, text] : texts) setMessageText(lang == 0 ? meta.ini : meta.overlays[std::size_t(lang)], mid, text);
        };
        if (!c.changeScript(label, s, extra)) return fail(c.message().empty() ? "The mission could not take the change." : c.message());
        if (at >= 0) c.apply({EditorAction::ScriptRow, kScriptEventRow | ItemId(at)});
        const MissionScript after = c.script();
        const ScriptNames nm = englishNames(c);
        std::string sum = at >= 0 ? "E" + std::to_string(at + 1) + ": " + describeRule(after, at, nm) : "Event removed.";
        return done(sum + "\n(mission_get shows the whole mission.)", true);
    }
    if (name == "undo" || name == "redo") {
        const int n = std::clamp(argInt(a, "steps", 1), 1, 100);
        std::string labels;
        for (int i = 0; i < n; ++i) {
            const bool can = name == "undo" ? c.history().canUndo() : c.history().canRedo();
            if (!can) break;
            labels += std::string(labels.empty() ? "" : ", ") + (name == "undo" ? c.history().undoLabel() : c.history().redoLabel());
            c.apply({name == "undo" ? EditorAction::Undo : EditorAction::Redo});
        }
        if (labels.empty()) return {std::string("Nothing to ") + name + "."};
        host_.changed(name, labels, false);
        return {(name == "undo" ? "Undone: " : "Redone: ") + labels + ".\n" + checkText(c, 6)};
    }
    if (name == "save") {
        std::string stem;
        c.revalidate(true);
        if (!host_.save(argStr(a, "name"), argBool(a, "copy", false), stem, err)) return fail(err);
        const bool playable = c.validation().playable();
        host_.changed(name, "saved as " + stem, false);
        return {"Saved as user map " + stem + (playable ? (d.kind() == MapKind::Mission ? ": it appears in the game's Custom missions list."
                                                                                       : ": it appears in the game's Skirmish map list.")
                                                       : " as a DRAFT (Check map has errors; it is not listed for play until they are fixed).") +
                "\n" + checkText(c, 8)};
    }
    if (name == "test_map") {
        if (!host_.live())
            return fail("test_map needs the live link: the player opens the game's editor, switches on \"AI assistant\" and gives you the code "
                        "for connect_game. Without it: save, then the player starts the map from Custom missions / Skirmish.");
        c.revalidate(true);
        if (!c.validation().playable()) return fail("The map cannot be tested yet:\n" + checkText(c, 12));
        if (!host_.test(err)) return fail(err);
        return {"The Test game is starting in the player's window. When it ends the editor comes back with the map as it was."};
    }
    return fail("Unknown tool \"" + name + "\".");
}

}  // namespace d2k::editor::mcp
