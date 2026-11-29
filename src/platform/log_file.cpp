#include "platform/log_file.hpp"

#include "platform/safe_fs.hpp"

#include <SDL3/SDL_log.h>

#include <csignal>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <mutex>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace d2k::platform {
namespace {

std::FILE* gLog = nullptr;
std::mutex gMutex;
SDL_LogOutputFunction gPrevFn = nullptr;
void* gPrevData = nullptr;

const char* priorityName(SDL_LogPriority p) {
    switch (p) {
        case SDL_LOG_PRIORITY_VERBOSE: return "VERBOSE";
        case SDL_LOG_PRIORITY_DEBUG: return "DEBUG";
        case SDL_LOG_PRIORITY_INFO: return "INFO";
        case SDL_LOG_PRIORITY_WARN: return "WARN";
        case SDL_LOG_PRIORITY_ERROR: return "ERROR";
        case SDL_LOG_PRIORITY_CRITICAL: return "CRITICAL";
        default: return "LOG";
    }
}

void logHook(void* userdata, int category, SDL_LogPriority priority, const char* message) {
    (void)userdata;
    if (gPrevFn) gPrevFn(gPrevData, category, priority, message);  // the console / system log as before
    std::lock_guard lock(gMutex);
    if (!gLog) return;
    const std::time_t t = std::time(nullptr);
    char ts[16] = "";
    if (const std::tm* lt = std::localtime(&t)) std::strftime(ts, sizeof ts, "%H:%M:%S", lt);
    if (priority == SDL_LOG_PRIORITY_INFO) std::fprintf(gLog, "%s %s\n", ts, message);
    else std::fprintf(gLog, "%s %s: %s\n", ts, priorityName(priority), message);
    std::fflush(gLog);
}

// Crash: one line through the already open stream (best effort; the process is going down anyway).
void writeCrash(const char* what) {
    if (!gLog) return;
    std::fputs("CRASH: ", gLog);
    std::fputs(what, gLog);
    std::fputs("\n", gLog);
    std::fflush(gLog);
}

void onSignal(int sig) {
    const char* name = sig == SIGSEGV ? "SIGSEGV (invalid memory access)"
                     : sig == SIGABRT ? "SIGABRT (abort)"
                     : sig == SIGFPE  ? "SIGFPE (arithmetic error)"
                     : sig == SIGILL  ? "SIGILL (illegal instruction)"
                                      : "fatal signal";
    writeCrash(name);
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

#if defined(_WIN32)
LONG WINAPI onUnhandled(EXCEPTION_POINTERS* ep) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "unhandled exception 0x%08lX at %p",
                  ep && ep->ExceptionRecord ? static_cast<unsigned long>(ep->ExceptionRecord->ExceptionCode) : 0ul,
                  ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr);
    writeCrash(buf);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

}  // namespace

void startLogFile(const std::string& dir, const std::string& header) {
    namespace fs = std::filesystem;
    if (gLog || dir.empty()) return;
    std::error_code ec;
    const fs::path d = safefs::u8(dir);  // UTF-8 -> wide path (Windows 7 has no UTF-8 code page)
    safefs::ensureDir(d);
    const fs::path cur = d / "opend2k.log", prev = d / "opend2k.prev.log";
    if (safefs::exists(cur)) {
        fs::remove(prev, ec);
        std::string why;
        safefs::movePath(cur, prev, why);
    }
#if defined(_WIN32)
    gLog = _wfopen(cur.c_str(), L"w");  // wide: right on Windows 7 too (no UTF-8 code page there)
#else
    gLog = std::fopen(cur.string().c_str(), "w");
#endif
    if (!gLog) return;
    std::fputs(header.c_str(), gLog);
    if (!header.empty() && header.back() != '\n') std::fputc('\n', gLog);
    std::fflush(gLog);
    SDL_GetLogOutputFunction(&gPrevFn, &gPrevData);
    SDL_SetLogOutputFunction(logHook, nullptr);
    for (int sig : {SIGSEGV, SIGABRT, SIGFPE, SIGILL}) std::signal(sig, onSignal);
#if defined(_WIN32)
    SetUnhandledExceptionFilter(onUnhandled);
#endif
}

}  // namespace d2k::platform
