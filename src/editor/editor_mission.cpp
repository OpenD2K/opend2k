// The map editor's Mission tab (the mission layer, creator tools track 2; docs/map-editor.md "Mission events"): the
// EditorCore side of it - the rows, the selected record's controls, the buttons, picking a place on the map, and the
// undoable changes. The script logic itself is in mission_script.*.

#include "editor/editor_core.hpp"

#include <algorithm>
#include <cstdlib>

namespace d2k::editor {

namespace {
using namespace event_type;
using namespace condition_type;

struct TypeChoice {
    int type;
    const char* label;
};
// The original game's event types, in the order a mission maker looks for them.
constexpr TypeChoice kEventChoices[] = {
    {Reinforcement, "Reinforcements (carryall)"}, {UnitSpawn, "Units appear"},       {StarportDelivery, "Starport delivery"},
    {ShowMessage, "Show a message"},             {Win, "Win the mission"},           {Lose, "Lose the mission"},
    {RevealMap, "Reveal the map"},               {SetTimer, "Show the mission timer"}, {HideTimer, "Hide the mission timer"},
    {Allegiance, "Change allegiance"},           {Berserk, "Computer goes berserk"},  {SetFlag, "Set a flag"},
    {SetCash, "Set starting credits"},           {SetTech, "Set tech level"},         {SetBuildRate, "Set unit build rate"},
    {SetAttackRate, "Set building attack rate"}, {Nothing, "Do nothing"},
};
constexpr TypeChoice kConditionChoices[] = {
    {BaseDestroyed, "Side has no buildings left"}, {UnitsDestroyed, "Side has no units left"}, {Timer, "Game time"},
    {Interval, "Repeating interval"},              {TileRevealed, "Player sees a tile"},      {BuildingExists, "Side has a building"},
    {UnitExists, "Side has a unit"},               {SpiceHarvested, "Player has credits"},    {Casualties, "Side's losses"},
    {Flag, "Flag"},                                {CheckUnits, "Units in an area (community patch)"},
    {CheckBuildings, "Buildings in an area (community patch)"},
};
int choiceOf(const TypeChoice* list, std::size_t n, int type) {
    for (std::size_t i = 0; i < n; ++i)
        if (list[i].type == type) return int(i);
    return -1;
}
std::vector<std::string> labels(const TypeChoice* list, std::size_t n) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < n; ++i) out.push_back(list[i].label);
    return out;
}
const char* const kTimerCompare[] = {"after (every tick)", "before", "exactly at (once)", "every"};
const char* const kRelations[] = {"an ally", "an enemy", "neutral"};
const char* const kDeploys[] = {"Guard", "Attack", "Retreat", "Stay"};

Field field(ItemId id, const char* label, Field::Kind k, int v = 0, int lo = 0, int hi = 0, std::vector<std::string> choices = {},
            std::string text = {}, const char* help = "") {
    Field f;
    f.id = id;
    f.label = label;
    f.kind = k;
    f.value = v;
    f.lo = lo;
    f.hi = hi;
    f.choices = std::move(choices);
    f.text = std::move(text);
    f.help = help;
    return f;
}
std::string hexBytes(const std::uint8_t* p, int n) {
    static const char* const d = "0123456789ABCDEF";
    std::string s;
    for (int i = 0; i < n; ++i) {
        if (i) s.push_back(' ');
        s.push_back(d[p[i] >> 4]);
        s.push_back(d[p[i] & 15]);
    }
    return s;
}
bool parseHex(const std::string& s, std::uint8_t* out, int n) {
    std::vector<std::uint8_t> v;
    int nib = -1;
    for (char c : s) {
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) {
            if (c == ' ' || c == ',') continue;
            return false;
        }
        if (nib < 0) nib = d;
        else v.push_back(std::uint8_t(nib * 16 + d)), nib = -1;
    }
    if (nib >= 0 || int(v.size()) != n) return false;
    std::copy(v.begin(), v.end(), out);
    return true;
}
int e_condCount(const MissionScript& s, int ei) { return ei >= 0 && ei < int(s.events.size()) ? std::min<int>(s.events[std::size_t(ei)][12], 12) : 0; }
}  // namespace

ScriptNames EditorCore::scriptNames() const {
    ScriptNames n;
    n.tr = svc_.translate;
    if (svc_.templates) {
        const auto& T = svc_.templates->bin;
        for (int t = 0; t < int(T.unitCount) && t < formats::kMaxUnitTypes; ++t) n.unitNames.push_back(T.unitNames[t]);
        for (int t = 0; t < int(T.buildingCount) && t < formats::kMaxBuildingTypes; ++t) n.buildingNames.push_back(T.buildingNames[t]);
    }
    for (int s = 0; s < 8; ++s) n.sideHouse[std::size_t(s)] = sideHouse(s);
    n.playerSide = readBasicMission(doc_).playerSide;
    const int lang = std::clamp(textLanguage, 0, kTextLanguages - 1);
    const MapDocument* d = &doc_;
    n.message = [d, lang](std::uint32_t id) {
        std::string t = lang > 0 ? messageText(d->overlay(lang), id) : std::string();
        return t.empty() ? messageText(d->ini(), id) : t;
    };
    return n;
}

std::vector<ScriptMarkerModel> EditorCore::missionMarkers() const {
    std::vector<ScriptMarkerModel> out;
    if (!doc_.hasMissionFile()) return out;
    for (const ScriptMarker& mk : scriptMarkers(script())) {
        ScriptMarkerModel m;
        m.kind = ScriptMarkerModel::Kind(mk.kind);
        m.x = mk.x, m.y = mk.y, m.w = mk.w, m.h = mk.h;
        m.label = mk.label;
        m.selected = mk.event ? selectedEvent() == mk.index : selectedCondition() == mk.index;
        out.push_back(std::move(m));
    }
    return out;
}

void EditorCore::scriptChange(const char* label, const MissionScript& s, const std::function<void(DocumentMeta&)>& extra) {
    DocumentMeta meta = metaOf(doc_);
    if (meta.mis.empty()) meta.mis = formats::MisImage::blank("BLOXBGBS", "TILEATR3");
    if (!writeScript(meta.mis, s)) {
        message_ = "The mission holds no more events or conditions.";
        return;
    }
    // Our own rule template is rewritten by the basic mission (mission_basic.cpp) only while it is ours: a script the
    // player edited is the player's.
    if (meta.ini.get("OpenD2K", "Script") == "Basic") meta.ini.set("OpenD2K", "Script", "Custom");
    if (extra) extra(meta);
    meta.hadIni = meta.hadIni || !meta.ini.empty();
    metaChange(label, std::move(meta));
}

// ---- the model ----------------------------------------------------------------------------------------------

void EditorCore::scriptModel(EditorModel& m) const {
    const ScriptNames names = scriptNames();
    if (doc_.kind() != MapKind::Mission) {
        m.scriptSummary = names.tr ? names.tr("Events belong to missions: set the map kind to Mission in the Map tab.")
                                   : "Events belong to missions: set the map kind to Mission in the Map tab.";
        return;
    }
    const MissionScript s = script();
    auto T = [&](const char* k) { return names.tr ? names.tr(k) : std::string(k); };
    {
        std::string sum = T(s.extended ? "%s events, %s conditions (community patch format)" : "%s events, %s conditions (original format)");
        for (const std::string& a : {std::to_string(s.events.size()), std::to_string(s.conditions.size())}) {
            const auto p = sum.find("%s");
            if (p != std::string::npos) sum.replace(p, 2, a);
        }
        m.scriptSummary = sum;
    }
    // Which rows have errors (the checks name "Event N" / "Condition #N" in their first argument).
    std::vector<bool> evBad(s.events.size(), false), condBad(s.conditions.size(), false);
    for (const Issue& i : validation_.issues) {
        if (i.severity != Issue::Error || i.args.empty()) continue;
        const std::string t = i.text;
        const int n = std::atoi(i.args[0].c_str());
        if (t.rfind("Event ", 0) == 0 && n >= 1 && n <= int(evBad.size())) evBad[std::size_t(n - 1)] = true;
        if (t.rfind("Condition #", 0) == 0 && n >= 0 && n < int(condBad.size())) condBad[std::size_t(n)] = true;
    }
    ScriptRow h;
    h.header = true;
    h.text = T("Rules (run in this order)");
    m.scriptRows.push_back(h);
    for (std::size_t i = 0; i < s.events.size(); ++i) {
        ScriptRow r;
        r.id = kScriptEventRow | ItemId(i);
        r.tag = "E" + std::to_string(i + 1);
        r.text = describeRule(s, int(i), names);
        r.selected = scriptSel_ == r.id;
        const int t = s.events[i][13];
        r.generic = !originalEventType(t);
        r.problem = evBad[i];
        m.scriptRows.push_back(std::move(r));
    }
    h.text = T("Conditions");
    m.scriptRows.push_back(h);
    for (std::size_t i = 0; i < s.conditions.size(); ++i) {
        ScriptRow r;
        r.id = kScriptConditionRow | ItemId(i);
        r.tag = "C" + std::to_string(i);
        r.text = describeCondition(s.conditions[i], int(i), names);
        r.selected = scriptSel_ == r.id;
        const int t = s.conditions[i][25];
        r.generic = !originalConditionType(t) && t != CheckUnits && t != CheckBuildings;
        r.problem = condBad[i];
        m.scriptRows.push_back(std::move(r));
    }
    // The selected record's controls.
    std::vector<Field>& f = m.scriptFields;
    const int ei = selectedEvent(), ci = selectedCondition();
    std::vector<std::string> unitChoices;
    for (std::size_t t = 0; t < names.unitNames.size(); ++t) unitChoices.push_back(names.unitNames[t]);
    std::vector<std::string> buildingChoices(names.buildingNames.begin(), names.buildingNames.end());
    std::vector<std::string> condChoices;
    for (std::size_t c = 0; c < s.conditions.size(); ++c) condChoices.push_back("C" + std::to_string(c) + ": " + describeCondition(s.conditions[c], int(c), names));
    if (ei >= 0 && ei < int(s.events.size())) {
        EventRaw raw = s.events[std::size_t(ei)];
        EventView e{raw};
        const int t = e.type();
        const int tc = choiceOf(kEventChoices, std::size(kEventChoices), t);
        if (tc >= 0) {
            f.push_back(field(kFieldEvType, "Event", Field::Choice, tc, 0, int(std::size(kEventChoices)) - 1, labels(kEventChoices, std::size(kEventChoices))));
        } else {
            const char* name = extendedEventName(t);
            f.push_back(field(0, "Event", Field::Info, 0, 0, 0, {}, "#" + std::to_string(t) + (*name ? std::string(" ") + name : std::string())));
            f.back().help = "A community patch event: shown with its raw values, kept as it is unless you change them.";
        }
        const bool sided = t == Reinforcement || t == StarportDelivery || t == Allegiance || t == Berserk || t == SetBuildRate ||
                           t == SetAttackRate || t == SetCash || t == SetTech || t == UnitSpawn;
        if (sided) f.push_back(field(kFieldEvSide, "Side", Field::Side, std::clamp(e.side(), 0, 7), 0, 7));
        if (t == Reinforcement || t == UnitSpawn || t == RevealMap) {
            f.push_back(field(kFieldEvX, "X", Field::Int, e.x(), 0, std::max(0, doc_.width() - 1)));
            f.push_back(field(kFieldEvY, "Y", Field::Int, e.y(), 0, std::max(0, doc_.height() - 1)));
        }
        if (t == RevealMap) f.push_back(field(kFieldEvRadius, "Radius", Field::Int, e.amount(), 1, 7));
        if (t == Reinforcement) f.push_back(field(kFieldEvDeploy, "Then", Field::Choice, std::min(e.arg4(), 3), 0, 3, {std::begin(kDeploys), std::end(kDeploys)},
                                                  {}, "What the units do after landing (computer sides only)."));
        if (t == Reinforcement || t == StarportDelivery || t == UnitSpawn) {
            const auto us = e.units();
            for (std::size_t k = 0; k < us.size(); ++k) {
                std::vector<std::string> ch = unitChoices;
                if (us[k] >= int(ch.size())) ch.resize(std::size_t(us[k]) + 1, "?");
                ch.push_back("(remove)");
                f.push_back(field(kFieldEvUnit + ItemId(k), "Unit", Field::Choice, us[k], 0, int(ch.size()) - 1, ch));
            }
            if (!unitChoices.empty() && us.size() < 25)
                f.push_back(field(kFieldEvAddUnit, "Unit to add", Field::Choice, std::clamp(addUnitType_, 0, int(unitChoices.size()) - 1), 0,
                                  int(unitChoices.size()) - 1, unitChoices));
        }
        if (t == Allegiance) {
            f.push_back(field(kFieldEvRelation, "Becomes", Field::Choice, std::min(e.arg3(), 2), 0, 2, {std::begin(kRelations), std::end(kRelations)}));
            f.push_back(field(kFieldEvTarget, "Towards", Field::Side, std::clamp(e.arg2(), 0, 7), 0, 7));
        }
        if (t == SetCash || t == SetBuildRate || t == SetAttackRate) f.push_back(field(kFieldEvValue, "Value", Field::Int, int(e.value()), 0, 100000));
        if (t == SetTech) f.push_back(field(kFieldEvValue, "Tech level", Field::Int, int(e.value()), 1, 9));
        if (t == SetTimer) f.push_back(field(kFieldEvTime, "Time (m:ss)", Field::Text, 0, 0, 0, {}, formatGameTime(e.value())));
        if (t == ShowMessage) {
            const int lang = std::clamp(textLanguage, 0, kTextLanguages - 1);
            std::string text = lang > 0 ? messageText(doc_.overlay(lang), e.messageId()) : messageText(doc_.ini(), e.messageId());
            Field mf = field(kFieldEvMessage, "Message", Field::LocalizedText, lang, 0, kTextLanguages - 1, {}, text,
                             "Written to the mission's .ini [Text] (other languages: the <stem>.<lang>.ini files).");
            f.push_back(std::move(mf));
            f.push_back(field(kFieldEvMessageId, "Message number", Field::Int, int(std::min<std::uint32_t>(e.messageId(), 9999)), 0, 9999, {}, {},
                              "Without a text of the mission the game shows its own text with this number."));
        }
        if (t == SetFlag) {
            std::vector<std::string> flags;
            for (std::size_t c = 0; c < s.conditions.size(); ++c) flags.push_back(condChoices[c]);
            if (!flags.empty())
                f.push_back(field(kFieldEvFlag, "Flag", Field::Choice, std::clamp(e.side(), 0, int(flags.size()) - 1), 0, int(flags.size()) - 1, flags));
            f.push_back(field(kFieldEvFlagOn, "Turn on", Field::Toggle, e.value() != 0, 0, 1));
        }
        if (tc < 0) {  // generic (community) record: its raw values
            f.push_back(field(kFieldEvRawType, "Type", Field::Int, t, 0, 255));
            f.push_back(field(kFieldEvSide, "Side", Field::Int, e.side(), 0, 255));
            f.push_back(field(kFieldEvX, "X", Field::Int, e.x(), 0, 255));
            f.push_back(field(kFieldEvY, "Y", Field::Int, e.y(), 0, 255));
            f.push_back(field(kFieldEvValue, "Value", Field::Int, int(e.value()), -1000000, 1000000));
            f.push_back(field(kFieldEvRawAmount, "Amount", Field::Int, e.amount(), 0, 255));
            f.push_back(field(kFieldEvRawArg2, "Argument 2", Field::Int, e.arg2(), 0, 255));
            f.push_back(field(kFieldEvRawArg3, "Argument 3", Field::Int, e.arg3(), 0, 255));
            f.push_back(field(kFieldEvRawArg4, "Argument 4", Field::Int, e.arg4(), 0, 255));
            f.push_back(field(kFieldEvRawData, "Data (25 bytes, hex)", Field::Text, 0, 0, 0, {}, hexBytes(raw.data() + 47, 25)));
        }
        // When: the attached conditions.
        const auto cs = e.conditions();
        for (std::size_t k = 0; k < cs.size(); ++k) {
            std::vector<std::string> ch = condChoices;
            if (cs[k].first >= int(ch.size())) ch.resize(std::size_t(cs[k].first) + 1, "?");
            ch.push_back("(detach)");
            f.push_back(field(kFieldEvCondition + ItemId(k), "When", Field::Choice, cs[k].first, 0, int(ch.size()) - 1, ch));
            f.push_back(field(kFieldEvConditionNot + ItemId(k), "NOT", Field::Toggle, cs[k].second, 0, 1));
        }
        if (!condChoices.empty() && cs.size() < 12)
            f.push_back(field(kFieldEvAddCondition, "Condition to attach", Field::Choice, std::clamp(attachCondition_, 0, int(condChoices.size()) - 1), 0,
                              int(condChoices.size()) - 1, condChoices));
        if (s.extended) {
            f.push_back(field(kFieldEvOnce, "Only once", Field::Toggle, (e.flags() & 1) != 0, 0, 1));
            f.push_back(field(kFieldEvAnyCondition, "Any condition is enough", Field::Toggle, (e.flags() & 4) != 0, 0, 1));
        }
    } else if (ci >= 0 && ci < int(s.conditions.size())) {
        CondRaw raw = s.conditions[std::size_t(ci)];
        ConditionView c{raw};
        const int t = c.type();
        const int tc = choiceOf(kConditionChoices, std::size(kConditionChoices), t);
        const bool simpleArea = (t == CheckUnits || t == CheckBuildings) && c.areaUsed() && (raw[4] & 0xF2) == 0 && raw[5] == 0 &&
                                std::all_of(raw.begin() + 8, raw.begin() + 24, [](std::uint8_t b) { return b == 0; });
        if (tc >= 0 && (t != CheckUnits && t != CheckBuildings ? true : simpleArea)) {
            f.push_back(field(kFieldCondType, "Condition", Field::Choice, tc, 0, int(std::size(kConditionChoices)) - 1,
                              labels(kConditionChoices, std::size(kConditionChoices))));
        } else {
            const char* name = extendedConditionName(t);
            f.push_back(field(0, "Condition", Field::Info, 0, 0, 0, {}, "#" + std::to_string(t) + (*name ? std::string(" ") + name : std::string())));
        }
        const bool sided = t == BuildingExists || t == UnitExists || t == Casualties || t == BaseDestroyed || t == UnitsDestroyed;
        if (sided) f.push_back(field(kFieldCondSide, "Side", Field::Side, std::clamp(c.side(), 0, 7), 0, 7));
        if (t == BuildingExists && !buildingChoices.empty())
            f.push_back(field(kFieldCondBuilding, "Building", Field::Choice, std::min<int>(c.arg1(), int(buildingChoices.size()) - 1), 0,
                              int(buildingChoices.size()) - 1, buildingChoices));
        if (t == UnitExists && !unitChoices.empty())
            f.push_back(field(kFieldCondUnit, "Unit", Field::Choice, std::min<int>(c.arg2(), int(unitChoices.size()) - 1), 0, int(unitChoices.size()) - 1,
                              unitChoices));
        if (t == Timer) {
            f.push_back(field(kFieldCondCompare, "True", Field::Choice, std::min(c.arg2(), 3), 0, 3, {std::begin(kTimerCompare), std::end(kTimerCompare)}));
            f.push_back(field(kFieldCondTime, "Time (m:ss)", Field::Text, 0, 0, 0, {}, formatGameTime(c.val2())));
        }
        if (t == Interval) {
            f.push_back(field(kFieldCondDelay, "First after (m:ss)", Field::Text, 0, 0, 0, {}, formatGameTime(c.val1())));
            f.push_back(field(kFieldCondTime, "Then every (m:ss)", Field::Text, 0, 0, 0, {}, formatGameTime(c.val2())));
            f.push_back(field(kFieldCondRuns, "Times", Field::Int, int(std::min<std::uint32_t>(c.value(), 1000)), 0, 1000));
        }
        if (t == TileRevealed) {
            f.push_back(field(kFieldCondX, "X", Field::Int, c.x(), 0, std::max(0, doc_.width() - 1)));
            f.push_back(field(kFieldCondY, "Y", Field::Int, c.y(), 0, std::max(0, doc_.height() - 1)));
            f.push_back(field(kFieldCondRuns, "Times", Field::Int, int(std::min<std::uint32_t>(c.value(), 1000)), 0, 1000));
        }
        if (t == SpiceHarvested) f.push_back(field(kFieldCondCredits, "Credits", Field::Int, int(c.value()), 0, 100000));
        if (t == Casualties) {
            f.push_back(field(kFieldCondCredits, "Units lost", Field::Int, int(c.value()), 0, 1000));
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.2f", double(c.ratio()));
            f.push_back(field(kFieldCondRatio, "Loss ratio", Field::Text, 0, 0, 0, {}, buf));
        }
        if (t == Flag) f.push_back(field(kFieldCondFlagOn, "On at the start", Field::Toggle, c.value() != 0, 0, 1));
        if (simpleArea) {
            std::vector<std::string> sides;
            for (int sd = 1; sd <= 8; ++sd) sides.push_back("Side " + std::to_string(sd));
            sides.push_back("any side");
            f.push_back(field(kFieldCondSide, "Side", Field::Choice, std::min(c.side(), 8), 0, 8, sides));
            f.push_back(field(kFieldCondX, "Area left", Field::Int, c.areaX0(), 0, std::max(0, doc_.width() - 1)));
            f.push_back(field(kFieldCondY, "Area top", Field::Int, c.areaY0(), 0, std::max(0, doc_.height() - 1)));
            f.push_back(field(kFieldCondX1, "Area right", Field::Int, c.areaX1(), 0, std::max(0, doc_.width() - 1)));
            f.push_back(field(kFieldCondY1, "Area bottom", Field::Int, c.areaY1(), 0, std::max(0, doc_.height() - 1)));
            f.push_back(field(kFieldCondExactly, "Exactly", Field::Toggle, c.exactly(), 0, 1, {}, {}, "Off: at least that many."));
            f.push_back(field(kFieldCondAmount, "How many", Field::Int, c.areaAmount(), 1, 255));
        }
        if (tc < 0 || ((t == CheckUnits || t == CheckBuildings) && !simpleArea)) {
            f.push_back(field(kFieldCondRawType, "Type", Field::Int, t, 0, 255));
            f.push_back(field(kFieldCondRawSide, "Side", Field::Int, c.side(), 0, 255));
            f.push_back(field(kFieldCondRawArg1, "Argument 1", Field::Int, c.arg1(), 0, 255));
            f.push_back(field(kFieldCondRawArg2, "Argument 2", Field::Int, c.arg2(), 0, 255));
            f.push_back(field(kFieldCondRawVal1, "Value 1", Field::Int, int(c.val1()), -1000000, 1000000));
            f.push_back(field(kFieldCondRawVal2, "Value 2", Field::Int, int(c.val2()), -1000000, 1000000));
            f.push_back(field(kFieldCondRawValue, "Value 3", Field::Int, int(c.value()), -1000000, 1000000));
        }
        // Who uses it.
        std::string users;
        for (std::size_t i = 0; i < s.events.size(); ++i) {
            const EventView e = ConstEventView{s.events[i]}.v();
            bool uses = false;
            for (auto [c2, neg] : e.conditions()) uses = uses || c2 == ci;
            if (uses) users += (users.empty() ? "" : ", ") + std::string("E") + std::to_string(i + 1);
        }
        f.push_back(field(0, "Used by", Field::Info, 0, 0, 0, {}, users.empty() ? T("no event") : users));
    }
    // Buttons.
    auto button = [&](ItemId id, const char* label, bool enabled = true) { m.scriptButtons.push_back({id, label, {}, "", false, enabled}); };
    const bool ext = s.extended;
    f.push_back(field(kFieldNewEventType, "New event", Field::Choice, newEventType_, 0, int(std::size(kEventChoices)) - 1,
                      labels(kEventChoices, std::size(kEventChoices))));
    f.push_back(field(kFieldNewConditionType, "New condition", Field::Choice, newConditionType_, 0, int(std::size(kConditionChoices)) - 1,
                      labels(kConditionChoices, std::size(kConditionChoices))));
    button(kBtnAddEvent, "Add event", int(s.events.size()) < s.maxEvents() || !ext);
    button(kBtnAddCondition, "Add condition", int(s.conditions.size()) < s.maxConditions() || !ext);
    if (ei >= 0) {
        button(kBtnAttachNew, "Add condition to this event", e_condCount(s, ei) < 12);
        button(kBtnAttachCondition, "Attach the chosen condition", !s.conditions.empty() && e_condCount(s, ei) < 12);
        const int t = s.events[std::size_t(ei)][13];
        if (t == Reinforcement || t == StarportDelivery || t == UnitSpawn) button(kBtnAddUnit, "Add the chosen unit", s.events[std::size_t(ei)][14] < 25);
        if (t == Reinforcement || t == UnitSpawn || t == RevealMap) button(kBtnPickPlace, "Pick the place on the map");
        button(kBtnMoveUp, "Move up", ei > 0);
        button(kBtnMoveDown, "Move down", ei + 1 < int(s.events.size()));
        button(kBtnDuplicate, "Duplicate");
        button(kBtnDeleteRow, "Delete", !ext || ei + 1 == int(s.events.size()));
    } else if (ci >= 0) {
        const int t = s.conditions[std::size_t(ci)][25];
        if (t == TileRevealed) button(kBtnPickPlace, "Pick the tile on the map");
        if (t == CheckUnits || t == CheckBuildings) button(kBtnPickArea, "Drag the area on the map");
        button(kBtnDuplicate, "Duplicate");
        button(kBtnDeleteRow, "Delete", !ext || ci + 1 == int(s.conditions.size()));
    }
    if (pick_ != Pick::None) button(kBtnCancelPick, "Cancel picking");
    if (!ext) button(kBtnMakeExtended, "Use the community patch format");
    button(kBtnTestMission, "Test the mission", hasDocument() && validation_.errors == 0);
    m.pickHint = pick_ == Pick::Point ? "Click the map to place it (Esc cancels)." : pick_ == Pick::Area ? "Drag a rectangle on the map (Esc cancels)." : "";
    m.scriptMarkers = missionMarkers();
}


// ---- changes ------------------------------------------------------------------------------------------------

void EditorCore::scriptField(ItemId id, int value, const std::string& text) {
    // Choices that only remember something (no change to the document).
    if (id == kFieldNewEventType) { newEventType_ = std::clamp(value, 0, int(std::size(kEventChoices)) - 1); return; }
    if (id == kFieldNewConditionType) { newConditionType_ = std::clamp(value, 0, int(std::size(kConditionChoices)) - 1); return; }
    if (id == kFieldEvAddUnit) { addUnitType_ = std::max(0, value); return; }
    if (id == kFieldEvAddCondition) { attachCondition_ = std::max(0, value); return; }
    MissionScript s = script();
    const int ei = selectedEvent(), ci = selectedCondition();
    if (id >= kFieldEvType && id < kFieldCondType) {
        if (ei < 0 || ei >= int(s.events.size())) return;
        EventRaw& raw = s.events[std::size_t(ei)];
        EventView e{raw};
        const EventRaw before = raw;
        std::function<void(DocumentMeta&)> extra;
        if (id == kFieldEvType) {
            const int t = kEventChoices[std::size_t(std::clamp(value, 0, int(std::size(kEventChoices)) - 1))].type;
            if (t == e.type()) return;
            // A new record of that type, keeping the side, the place and the conditions.
            EventRaw n = newEvent(t, e.side() & 7, doc_.width(), doc_.height());
            EventView nv{n};
            if (t != SetFlag) nv.setSide(e.side() & 7);
            nv.setPos(e.x(), e.y());
            nv.setConditions(e.conditions());
            nv.setFlags(e.flags());
            if (t == ShowMessage) nv.setMessageId(freeMessageId(s, doc_.ini()));
            raw = n;
        } else if (id == kFieldEvSide) {
            e.setSide(std::clamp(value, 0, 255));
        } else if (id == kFieldEvX || id == kFieldEvY) {
            const int v = std::clamp(value, 0, 255);
            e.setPos(id == kFieldEvX ? v : e.x(), id == kFieldEvY ? v : e.y());
        } else if (id == kFieldEvRadius) {
            e.setAmount(std::clamp(value, 1, 7));
        } else if (id == kFieldEvValue) {
            e.setValue(std::uint32_t(e.type() == SetTech ? std::clamp(value, 1, 9) : value));
        } else if (id == kFieldEvTime) {
            const auto t = parseGameTime(text);
            if (!t) { message_ = "Write a time as m:ss (for example 5:00)."; return; }
            e.setValue(*t);
        } else if (id == kFieldEvTarget) {
            e.setArg2(value & 7);
        } else if (id == kFieldEvRelation) {
            e.setArg3(std::clamp(value, 0, 2));
        } else if (id == kFieldEvDeploy) {
            e.setArg4(std::clamp(value, 0, 3));
        } else if (id == kFieldEvMessageId) {
            e.setMessageId(std::uint32_t(std::max(0, value)));
        } else if (id == kFieldEvMessage) {
            const int lang = std::clamp(textLanguage, 0, kTextLanguages - 1);
            std::uint32_t mid = e.messageId();
            if (mid == 0) {
                mid = freeMessageId(s, doc_.ini());
                e.setMessageId(mid);
            }
            extra = [lang, mid, text](DocumentMeta& meta) {
                setMessageText(lang == 0 ? meta.ini : meta.overlays[std::size_t(lang)], mid, text);
            };
            scriptChange("Message", s, extra);
            return;
        } else if (id == kFieldEvFlag) {
            e.setSide(std::clamp(value, 0, 255));
        } else if (id == kFieldEvFlagOn) {
            e.setValue(value ? 1 : 0);
        } else if (id == kFieldEvOnce || id == kFieldEvAnyCondition) {
            const int bit = id == kFieldEvOnce ? 1 : 4;
            e.setFlags(value ? (e.flags() | bit) : (e.flags() & ~bit));
        } else if (id >= kFieldEvUnit && id < kFieldEvUnit + 25) {
            auto us = e.units();
            const std::size_t k = id - kFieldEvUnit;
            if (k >= us.size()) return;
            const int types = svc_.templates ? int(svc_.templates->bin.unitCount) : 256;
            if (value >= std::max(types, us[k] + 1)) us.erase(us.begin() + std::ptrdiff_t(k));  // "(remove)"
            else us[k] = std::clamp(value, 0, 255);
            e.setUnits(us);
        } else if (id >= kFieldEvCondition && id < kFieldEvCondition + 12) {
            auto cs = e.conditions();
            const std::size_t k = id - kFieldEvCondition;
            if (k >= cs.size()) return;
            if (value >= std::max<int>(int(s.conditions.size()), cs[k].first + 1)) cs.erase(cs.begin() + std::ptrdiff_t(k));  // "(detach)"
            else cs[k].first = std::clamp(value, 0, 255);
            e.setConditions(cs);
        } else if (id >= kFieldEvConditionNot && id < kFieldEvConditionNot + 12) {
            auto cs = e.conditions();
            const std::size_t k = id - kFieldEvConditionNot;
            if (k >= cs.size()) return;
            cs[k].second = value != 0;
            e.setConditions(cs);
        } else if (id == kFieldEvRawType) {
            e.setType(std::clamp(value, 0, 255));
        } else if (id == kFieldEvRawAmount) {
            e.setAmount(std::clamp(value, 0, 255));
        } else if (id == kFieldEvRawArg2) {
            e.setArg2(std::clamp(value, 0, 255));
        } else if (id == kFieldEvRawArg3) {
            e.setArg3(std::clamp(value, 0, 255));
        } else if (id == kFieldEvRawArg4) {
            e.setArg4(std::clamp(value, 0, 255));
        } else if (id == kFieldEvRawData) {
            if (!parseHex(text, raw.data() + 47, 25)) { message_ = "Write 25 bytes in hex (00 to FF)."; return; }
        } else {
            return;
        }
        if (raw == before) return;
        scriptChange("Event", s, extra);
        return;
    }
    if (id >= kFieldCondType) {
        if (ci < 0 || ci >= int(s.conditions.size())) return;
        CondRaw& raw = s.conditions[std::size_t(ci)];
        ConditionView c{raw};
        const CondRaw before = raw;
        if (id == kFieldCondType) {
            const int t = kConditionChoices[std::size_t(std::clamp(value, 0, int(std::size(kConditionChoices)) - 1))].type;
            if (t == c.type()) return;
            raw = newCondition(t, c.side() & 7, doc_.width(), doc_.height());
            if ((t == CheckUnits || t == CheckBuildings) && !s.extended) {
                s.extended = true;
                message_ = "The mission now uses the community patch format (areas need it).";
            }
        } else if (id == kFieldCondSide) {
            c.setSide(std::clamp(value, 0, 8));
        } else if (id == kFieldCondBuilding) {
            c.setArg1(std::clamp(value, 0, 255));
        } else if (id == kFieldCondUnit) {
            c.setArg2(std::clamp(value, 0, 255));
        } else if (id == kFieldCondCompare) {
            c.setArg2(std::clamp(value, 0, 3));
        } else if (id == kFieldCondTime || id == kFieldCondDelay) {
            const auto t = parseGameTime(text);
            if (!t) { message_ = "Write a time as m:ss (for example 5:00)."; return; }
            if (id == kFieldCondTime) c.setVal2(*t);
            else c.setVal1(*t);
        } else if (id == kFieldCondRuns || id == kFieldCondCredits) {
            c.setValue(std::uint32_t(std::max(0, value)));
        } else if (id == kFieldCondRatio) {
            c.setRatio(float(std::atof(text.c_str())));
        } else if (id == kFieldCondFlagOn) {
            c.setValue(value ? 1 : 0);
        } else if (id == kFieldCondX || id == kFieldCondY || id == kFieldCondX1 || id == kFieldCondY1) {
            const int v = std::clamp(value, 0, 255);
            if (c.type() == TileRevealed) {
                c.setTile(id == kFieldCondX ? v : c.x(), id == kFieldCondY ? v : c.y());
            } else {
                int x0 = c.areaX0(), y0 = c.areaY0(), x1 = c.areaX1(), y1 = c.areaY1();
                (id == kFieldCondX ? x0 : id == kFieldCondY ? y0 : id == kFieldCondX1 ? x1 : y1) = v;
                c.setArea(x0, y0, x1, y1);
            }
        } else if (id == kFieldCondExactly) {
            c.setArg1(value ? (c.arg1() | 1) : (c.arg1() & ~1));
        } else if (id == kFieldCondAmount) {
            c.setArg2(std::clamp(value, 1, 255));
        } else if (id == kFieldCondRawType) {
            c.setType(std::clamp(value, 0, 255));
        } else if (id == kFieldCondRawSide) {
            c.setSide(std::clamp(value, 0, 255));
        } else if (id == kFieldCondRawArg1) {
            c.setArg1(std::clamp(value, 0, 255));
        } else if (id == kFieldCondRawArg2) {
            c.setArg2(std::clamp(value, 0, 255));
        } else if (id == kFieldCondRawVal1) {
            c.setVal1(std::uint32_t(value));
        } else if (id == kFieldCondRawVal2) {
            c.setVal2(std::uint32_t(value));
        } else if (id == kFieldCondRawValue) {
            c.setValue(std::uint32_t(value));
        } else {
            return;
        }
        if (raw == before && !(id == kFieldCondType)) return;
        scriptChange("Condition", s);
    }
}

void EditorCore::scriptButton(ItemId id) {
    if (id == kBtnCancelPick) { pick_ = Pick::None; pickDrag_ = false; return; }
    if (id == kBtnTestMission) { apply({EditorAction::Test}); return; }
    if (doc_.kind() != MapKind::Mission) {
        message_ = "Events belong to missions: set the map kind to Mission in the Map tab.";
        return;
    }
    MissionScript s = script();
    const int player = readBasicMission(doc_).playerSide;
    const int ei = selectedEvent(), ci = selectedCondition();
    switch (id) {
    case kBtnAddEvent: {
        if (int(s.events.size()) >= s.maxEvents()) {
            if (s.extended) { message_ = "The mission holds no more events or conditions."; return; }
            s.extended = true;
            message_ = "The mission now uses the community patch format (more than 64 events).";
        }
        const int t = kEventChoices[std::size_t(std::clamp(newEventType_, 0, int(std::size(kEventChoices)) - 1))].type;
        EventRaw r = newEvent(t, player, doc_.width(), doc_.height());
        if (t == ShowMessage) EventView{r}.setMessageId(freeMessageId(s, doc_.ini()));
        s.events.push_back(r);
        scriptChange("Add event", s);
        scriptSel_ = kScriptEventRow | ItemId(s.events.size() - 1);
        return;
    }
    case kBtnAddCondition:
    case kBtnAttachNew: {
        if (int(s.conditions.size()) >= s.maxConditions()) {
            if (s.extended) { message_ = "The mission holds no more events or conditions."; return; }
            s.extended = true;
        }
        const int t = kConditionChoices[std::size_t(std::clamp(newConditionType_, 0, int(std::size(kConditionChoices)) - 1))].type;
        if ((t == CheckUnits || t == CheckBuildings) && !s.extended) {
            s.extended = true;
            message_ = "The mission now uses the community patch format (areas need it).";
        }
        s.conditions.push_back(newCondition(t, player, doc_.width(), doc_.height()));
        const int nc = int(s.conditions.size()) - 1;
        if (id == kBtnAttachNew && ei >= 0 && ei < int(s.events.size())) {
            EventView e{s.events[std::size_t(ei)]};
            auto cs = e.conditions();
            if (cs.size() < 12) cs.push_back({nc, false});
            e.setConditions(cs);
            scriptChange("Add condition", s);
            return;  // (the event stays selected)
        }
        scriptChange("Add condition", s);
        scriptSel_ = kScriptConditionRow | ItemId(nc);
        return;
    }
    case kBtnAttachCondition: {
        if (ei < 0 || ei >= int(s.events.size()) || s.conditions.empty()) return;
        EventView e{s.events[std::size_t(ei)]};
        auto cs = e.conditions();
        if (cs.size() >= 12) return;
        cs.push_back({std::clamp(attachCondition_, 0, int(s.conditions.size()) - 1), false});
        e.setConditions(cs);
        scriptChange("Attach condition", s);
        return;
    }
    case kBtnAddUnit: {
        if (ei < 0 || ei >= int(s.events.size())) return;
        EventView e{s.events[std::size_t(ei)]};
        auto us = e.units();
        if (us.size() >= 25) return;
        us.push_back(std::max(0, addUnitType_));
        e.setUnits(us);
        scriptChange("Add unit", s);
        return;
    }
    case kBtnDeleteRow:
        if (ei >= 0 && ei < int(s.events.size())) {
            if (s.extended && ei + 1 != int(s.events.size())) return;  // (references by number in community missions)
            deleteEvent(s, ei);
            scriptChange("Delete event", s);
            scriptSel_ = s.events.empty() ? 0 : kScriptEventRow | ItemId(std::min<int>(ei, int(s.events.size()) - 1));
        } else if (ci >= 0 && ci < int(s.conditions.size())) {
            if (s.extended && ci + 1 != int(s.conditions.size())) return;
            deleteCondition(s, ci);
            scriptChange("Delete condition", s);
            scriptSel_ = s.conditions.empty() ? 0 : kScriptConditionRow | ItemId(std::min<int>(ci, int(s.conditions.size()) - 1));
        }
        return;
    case kBtnMoveUp:
    case kBtnMoveDown: {
        const int d = id == kBtnMoveUp ? -1 : 1;
        if (moveEvent(s, ei, d)) {
            scriptChange("Move event", s);
            scriptSel_ = kScriptEventRow | ItemId(ei + d);
        }
        return;
    }
    case kBtnDuplicate:
        if (ei >= 0 && ei < int(s.events.size()) && int(s.events.size()) < s.maxEvents()) {
            s.events.push_back(s.events[std::size_t(ei)]);
            scriptChange("Duplicate event", s);
            scriptSel_ = kScriptEventRow | ItemId(s.events.size() - 1);
        } else if (ci >= 0 && ci < int(s.conditions.size()) && int(s.conditions.size()) < s.maxConditions()) {
            s.conditions.push_back(s.conditions[std::size_t(ci)]);
            scriptChange("Duplicate condition", s);
            scriptSel_ = kScriptConditionRow | ItemId(s.conditions.size() - 1);
        }
        return;
    case kBtnPickPlace: pick_ = Pick::Point; pickDrag_ = false; return;
    case kBtnPickArea: pick_ = Pick::Area; pickDrag_ = false; return;
    case kBtnMakeExtended:
        if (!s.extended) {
            s.extended = true;
            scriptChange("Community patch format", s);
        }
        return;
    default: return;
    }
}

bool EditorCore::pickPointer(const PointerEvent& e) {
    if (pick_ == Pick::None) return false;
    if (e.button != 1 && e.phase == PointerEvent::Down) {  // the secondary button cancels
        pick_ = Pick::None;
        pickDrag_ = false;
        return true;
    }
    if (e.phase == PointerEvent::Hover || e.phase == PointerEvent::Cancel) {
        if (e.phase == PointerEvent::Cancel) pickDrag_ = false;
        return e.phase == PointerEvent::Cancel;
    }
    if (!doc_.inside(e.cellX, e.cellY) && e.phase == PointerEvent::Down) return true;
    const int x = std::clamp(e.cellX, 0, doc_.width() - 1), y = std::clamp(e.cellY, 0, doc_.height() - 1);
    MissionScript s = script();
    const int ei = selectedEvent(), ci = selectedCondition();
    if (pick_ == Pick::Point) {
        if (e.phase != PointerEvent::Down) return true;
        if (ei >= 0 && ei < int(s.events.size())) EventView{s.events[std::size_t(ei)]}.setPos(x, y);
        else if (ci >= 0 && ci < int(s.conditions.size())) ConditionView{s.conditions[std::size_t(ci)]}.setTile(x, y);
        else { pick_ = Pick::None; return true; }
        pick_ = Pick::None;
        scriptChange("Place", s);
        return true;
    }
    // Area: down starts, drag grows, up commits.
    if (e.phase == PointerEvent::Down) {
        pickDrag_ = true;
        pickX0_ = x, pickY0_ = y;
        pickRect_ = {x, y, 1, 1};
        return true;
    }
    if (!pickDrag_) return true;
    pickRect_ = {std::min(pickX0_, x), std::min(pickY0_, y), std::abs(x - pickX0_) + 1, std::abs(y - pickY0_) + 1};
    if (e.phase == PointerEvent::Up) {
        pickDrag_ = false;
        pick_ = Pick::None;
        if (ci >= 0 && ci < int(s.conditions.size())) {
            ConditionView{s.conditions[std::size_t(ci)]}.setArea(pickRect_.x, pickRect_.y, pickRect_.x + pickRect_.w - 1, pickRect_.y + pickRect_.h - 1);
            scriptChange("Area", s);
        }
    }
    return true;
}

}  // namespace d2k::editor
