#pragma once
// A hang watcher for opend2k.log (issues #3 / #7: a game that freezes and then crashes leaves no trace). The main loop
// calls beat() once per frame and phase("...") before the steps that could block (events, draw, present, window
// changes); a thread notes in the log when no frame has finished for a while: the last phase and the last GPU call.
// It never touches the game (log lines only), so it is safe everywhere.

#include <string>

namespace d2k::platform::watchdog {
void start();
void stop();
void beat();                  // a frame finished
void phase(const char* what); // a string literal (the pointer is stored)
// The settings a hang report names (AMD test build 2: resizeFlush / presentMode in effect).
void setInfo(const std::string& info);

}  // namespace d2k::platform::watchdog
