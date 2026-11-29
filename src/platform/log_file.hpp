#pragma once
// opend2k.log (0.0.4): every SDL_Log line of a normal run is also written to <prefPath>/opend2k.log, so a player can
// attach it to a bug report (Options -> Open data folder). The previous run's log is kept as opend2k.prev.log.
// Lines are flushed one by one (a crash keeps everything before it); a crash (fatal signal / unhandled Windows
// exception) appends one last "CRASH" line. One-frame, test and recording runs never write it.
#include <string>

namespace d2k::platform {

// Starts the log in `dir` (rotating the old one) and installs the SDL log hook + crash handlers. `header`: the
// first lines (version, platform, command line). Safe to call once; later calls do nothing.
void startLogFile(const std::string& dir, const std::string& header);

}  // namespace d2k::platform
