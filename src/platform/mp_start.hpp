#pragma once
// Multiplayer game starts on the platform side (docs/multiplayer.md): the host's settings become
// the lobby rules ONCE, here; during a multiplayer game the session reads the rules from the
// GameStart / World, never from settings.ini.

#include "game/lockstep.hpp"
#include "platform/game_data.hpp"
#include "platform/settings.hpp"

#include <cstdint>
#include <vector>

namespace d2k::platform {

// The host's gameplay options as mp_rules bits (cheats are never a rule: always off).
std::uint32_t lobbyRulesOf(const Settings& s);
// A hot-seat / debug multiplayer start (--mp-local-sides): `players[k]` = the side player k
// commands (equal sides = co-op shared command; skirmish human sides are 0..n-1), then
// base.sk.aiPlayers computer players; lobby values from base.sk, rules from the host's settings.
game::MpStart hotSeatStart(const GameStart& base, const std::vector<int>& players, const Settings& host,
                           std::uint32_t seed, const std::vector<std::uint32_t>& freeColours = {});

}  // namespace d2k::platform
