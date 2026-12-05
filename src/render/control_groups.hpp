#pragma once
// The local player's control groups (Ctrl+N assigns the selection to group N, N selects it; 0 = group 10).
// Pure (no SDL), tested by game_test; docs/multiplayer.md §2 "Control groups".
//
// The original keeps a unit's group in the Unit's +0x28 byte (SetUnitGroup 0x44b170) - the same field the
// computer player uses for its teams (Unit::groupId, read by ai.cpp, saved and part of worldSyncHash).
// - Single player: that field, as the original does (saved with the game).
// - Multiplayer (World::multiplayer()): the UI never writes World state outside the order stream, and in
//   co-op shared command two players give orders to the same units, each with their own groups. The groups
//   live here only: per side and pool slot, with the unit's Unit::bornTick, so a unit that later takes over
//   a freed slot does not inherit the old one's group.
// Selection (Unit::selected) is per-peer presentation state (excluded from worldSyncHash) in both modes.

#include "game/world.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace d2k::render {

class ControlGroups {
public:
    static constexpr int kNone = 0xFF;  // Unit::groupId's "no group"

    // true: Unit::groupId (single player); false: this table (multiplayer). Changing it clears the table.
    void setUseWorld(bool on);
    bool usesWorld() const { return useWorld_; }
    void clear();

    // The unit's group 1..10, or kNone.
    int groupOf(const game::Unit& u) const;
    // Ctrl+N: the side's selected units join group `grp` (1..10); its other units leave it.
    void assign(game::World& w, int side, int grp);
    // N: selects exactly the side's units in group `grp` (other selections are the caller's).
    void select(game::World& w, int side, int grp, bool add = false) const;  // add: keep the current selection
    // Any live unit of the side in group `grp`.
    bool used(const game::World& w, int side, int grp) const;

private:
    struct Entry {
        std::uint8_t group = kNone;
        std::uint32_t born = 0;  // Unit::bornTick when the group was set
    };
    void set(const game::Unit& u, int grp);
    bool useWorld_ = true;
    std::array<std::vector<Entry>, game::kMaxSides> table_;
};

}  // namespace d2k::render
