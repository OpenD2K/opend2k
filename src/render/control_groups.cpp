#include "render/control_groups.hpp"

#include "render/selection.hpp"

namespace d2k::render {

void ControlGroups::setUseWorld(bool on) {
    if (on != useWorld_) clear();
    useWorld_ = on;
}

void ControlGroups::clear() {
    for (auto& t : table_) t.clear();
}

int ControlGroups::groupOf(const game::Unit& u) const {
    if (useWorld_) return u.groupId;
    if (!u.alive || u.side < 0 || u.side >= game::kMaxSides || u.index < 0) return kNone;
    const auto& t = table_[std::size_t(u.side)];
    if (std::size_t(u.index) >= t.size()) return kNone;
    const Entry& e = t[std::size_t(u.index)];
    return e.group != kNone && e.born == u.bornTick ? e.group : kNone;
}

void ControlGroups::set(const game::Unit& u, int grp) {
    auto& t = table_[std::size_t(u.side)];
    if (std::size_t(u.index) >= t.size()) {
        if (grp == kNone) return;
        t.resize(std::size_t(u.index) + 1);
    }
    t[std::size_t(u.index)] = Entry{static_cast<std::uint8_t>(grp), u.bornTick};
}

void ControlGroups::assign(game::World& w, int side, int grp) {
    if (side < 0 || side >= game::kMaxSides) return;
    auto& me = w.sides()[side];
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
        auto& u = me.units[i];
        if (!u.alive || unitNeverSelectable(w, u)) continue;  // (a carryall never joins a group)
        if (useWorld_) {  // SetUnitGroup 0x44b170 (single player)
            if (u.selected) u.groupId = static_cast<std::uint8_t>(grp);
            else if (u.groupId == grp) u.groupId = kNone;
        } else if (u.selected) {
            set(u, grp);
        } else if (groupOf(u) == grp) {
            set(u, kNone);
        }
    }
}

void ControlGroups::select(game::World& w, int side, int grp, bool add) const {
    if (side < 0 || side >= game::kMaxSides) return;
    auto& me = w.sides()[side];
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
        auto& u = me.units[i];
        if (!u.alive) continue;
        if (unitNeverSelectable(w, u)) {  // a carryall, ornithopter...: never (also one grouped by an older build)
            if (!add) u.selected = false;
            continue;
        }
        if (add) u.selected = u.selected || groupOf(u) == grp;  // Shift+N (not original): the group joins the selection
        else u.selected = groupOf(u) == grp;
    }
}

bool ControlGroups::used(const game::World& w, int side, int grp) const {
    if (side < 0 || side >= game::kMaxSides) return false;
    const auto& me = w.sides()[side];
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
        if (me.units[i].alive && groupOf(me.units[i]) == grp) return true;
    return false;
}

}  // namespace d2k::render
