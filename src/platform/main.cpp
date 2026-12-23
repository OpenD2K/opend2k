// Native Dune 2000 (d2k-mac). Without --map it opens the main menu; with --map NAME it goes
// straight into that mission. Command-line options: see platform/options.hpp; modules:
//   app.*        window, settings, data folder, menu <-> session state machine
//   menu.*       front-end pages (campaign, skirmish, options, data folder)
//   session.*    one running game (world, camera, input, rendering, sound, pause menu)
//   game_data.*  loading the original data for a mission / skirmish map
//   sim_test.*   the headless --simtest checks

#include "platform/app.hpp"
#include "platform/options.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <mach-o/dyld.h>
#include <unistd.h>

#include <climits>
#include <cstdint>
#include <cstdlib>
// macOS's malloc keeps freed large blocks (MBs each) in a cache for reuse and counts them in the process's
// footprint; a game's load (glTF parsing, decoded images, model vertices, the 3D terrain's build) frees
// ~0.5 GB of them that malloc_zone_pressure_relief does not return. MallocLargeCache=0 turns the cache off
// (no measurable frame-time cost) but is read before main(), so the process starts itself again with it
// set (docs/memory.md). D2K_MALLOC_CACHE=1 keeps it (and the single process, e.g. for a debugger).
static void restartWithoutMallocLargeCache(char** argv) {
    if (std::getenv("MallocLargeCache") || std::getenv("D2K_MALLOC_CACHE")) return;
    char path[PATH_MAX];
    std::uint32_t n = sizeof path;
    if (_NSGetExecutablePath(path, &n) != 0) return;
    setenv("MallocLargeCache", "0", 1);
    execv(path, argv);  // returns only on failure: carry on with the cache
}
#endif
#endif

#ifdef __ANDROID__
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
// Measuring on a phone (docs/android.md "Test switches"): an app there gets no command line and no environment, so they are
// read from test-args.txt in its external files folder, one per line: D2K_NAME=value, or one word of the command line.
static std::vector<char*> testArgs(int argc, char** argv) {
    std::vector<char*> out(argv, argv + argc);
    static std::vector<std::string> words;
    const char* dir = SDL_GetAndroidExternalStoragePath();
    std::ifstream in(std::string(dir ? dir : "") + "/test-args.txt");
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (line.rfind("D2K_", 0) == 0 && eq != std::string::npos) SDL_setenv_unsafe(line.substr(0, eq).c_str(), line.c_str() + eq + 1, 1);
        else words.push_back(line);
    }
    if (!words.empty()) SDL_Log("Test switches: %zu words from test-args.txt", words.size());
    for (std::string& w : words) out.push_back(w.data());
    out.push_back(nullptr);
    return out;
}
#endif

int main(int argc, char** argv) {
#ifdef __ANDROID__
    std::vector<char*> all = testArgs(argc, argv);
    argc = int(all.size()) - 1;
    argv = all.data();
#endif
#if defined(__APPLE__) && TARGET_OS_OSX
    restartWithoutMallocLargeCache(argv);
#endif
    d2k::platform::App app(d2k::platform::parseArgs(argc, argv));
    return app.run();
}
