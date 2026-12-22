#pragma once
// Multiplayer game starts on the platform side (docs/multiplayer.md): the host's settings become
// the lobby rules ONCE, here; during a multiplayer game the session reads the rules from the
// GameStart / World, never from settings.ini.

#include "game/lockstep.hpp"
#include "platform/game_data.hpp"
#include "platform/settings.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace d2k::platform {

// The host's gameplay options as mp_rules bits (cheats are never a rule: always off).
std::uint32_t lobbyRulesOf(const Settings& s);
// The second rules word (game::mp_rules2) from the host's settings.
std::uint32_t lobbyRules2Of(const Settings& s);
// A hot-seat / debug multiplayer start (--mp-local-sides): `players[k]` = the side player k
// commands (equal sides = co-op shared command; skirmish human sides are 0..n-1), then
// base.sk.aiPlayers computer players; lobby values from base.sk, rules from the host's settings.
game::MpStart hotSeatStart(const GameStart& base, const std::vector<int>& players, const Settings& host,
                           std::uint32_t seed, const std::vector<std::uint32_t>& freeColours = {});
// A split screen game (docs/split-screen.md section 9): players 1 and 2 on this machine, then base.sk's computer players; no
// input delay, no limits on pauses, the rules from the host's settings (`base` decides movement and the AI when it sets
// them). names: "Player 1", "Player 2" in the player's language.
game::MpStart splitStartOf(const GameStart& base, const Settings& host, std::uint32_t seed, std::uint64_t dataHash,
                           const std::array<std::string, 2>& names);

}  // namespace d2k::platform
