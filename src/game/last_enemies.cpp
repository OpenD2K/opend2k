// "Show last enemies" (not original; owner 2026-12-09): the frontend's query for the last few units of a computer
// side that has lost its base (it had buildings, buildingsLost > 0, and has none left). Read-only: nothing here changes the model or consumes the RNG.
#include "game/world.hpp"

namespace d2k::game {

std::vector<World::LastEnemyUnit> World::lastEnemyUnits(int viewer, int maxUnits) const {
    std::vector<LastEnemyUnit> out;
    const auto& T = rules_.templates->bin;
    for (int s = 0; s < kMaxSides; ++s) {
        if (s == (viewer & 7) || isHuman(s) || diplomacy(s, viewer) == 0) continue;  // never human opponents
        const Side& sd = sides_[s];
        bool base = false;
        for (int i = sd.firstBuilding; i != -1 && !base; i = sd.nextObject(i))
            base = sd.buildings[i].alive && !isSite(sd.buildings[i]) && T.buildings[sd.buildings[i].type].specialBehavior != building_behaviour::kWall;
        // Only after the side has lost a base (owner 2026-12-11): a mission whose enemy never had buildings (A1V1's
        // few troopers) or hides a small force by design is not given away from the start.
        if (base || sd.buildingsLost <= 0) continue;
        const std::size_t first = out.size();
        int n = 0;
        for (int i = sd.firstUnit; i != -1; i = sd.nextObject(i)) {
            const Unit& u = sd.units[i];
            if (!u.alive || (u.flags & unit_flags::kFlying) || T.units[u.type].specialBehavior == behaviour::kSandworm) continue;
            if (++n > maxUnits) break;
            out.push_back({s, i, float(u.posX >> 16), float(u.posY >> 16)});
        }
        if (n > maxUnits) out.resize(first);  // too many left: not a straggler hunt yet
    }
    return out;
}

}  // namespace d2k::game
