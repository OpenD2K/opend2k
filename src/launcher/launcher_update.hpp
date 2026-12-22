#pragma once
// The OpenD2K Launcher's work on one worker thread (docs/launcher.md):
//   check()   the latest release (GitHub REST API, the same request as the game's Updates page,
//             formats/release_info.hpp) and what it offers this platform (launcher_core chooseAssets)
//   update()  1. the game build: only the changed files when the release has the archive's per-file list
//                and a build is installed (Range requests, platform/pack_update.*), else the whole archive
//                (resumed, sha256 checked); assembled in <root>/versions/.new-<v>, every file checked, then
//                renamed to <root>/versions/<v> and only then made current (state.ini written beside and
//                renamed); the previous build stays for one more update
//             2. every art pack / 3D extra / AI voice set the game's download installed (installed.ini in the
//                game's per-user folder) that the release's artpack-manifest.json has a newer copy of: only
//                the changed files, as the game itself does (docs/art-pipeline.md "Incremental updates")
// Nothing here draws; launcher_main.cpp shows status().

#include "formats/artpack_manifest.hpp"
#include "formats/file_list.hpp"
#include "formats/release_info.hpp"
#include "launcher/launcher_core.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace d2k::launcher {

struct Config {
    std::string root;        // the launcher's folder (versions/, state.ini), or with inPlace the game's own folder
    bool inPlace = false;    // a portable game folder, updated in place (launcher_place.hpp)
    std::string releaseUrl;  // GitHub API latest release (or a local test JSON)
    std::string prefDir;     // the game's per-user folder (artpacks/, Voices/); "" = do not update packs
    formats::PlatformId platform;
};

class Updater {
public:
    enum class State { Idle, Checking, Checked, Offline, Working, Done, Failed, Cancelled };
    enum class Phase { None, Plan, Download, Verify, Install, Packs };
    struct Status {
        State state = State::Idle;
        Phase phase = Phase::None;
        std::string installed;  // current version ("" = none)
        bool haveRelease = false;
        formats::ReleaseInfo release;
        std::string latest;     // release version
        ReleaseChoice choice;
        Action action = Action::None;
        bool delta = false;     // the build update fetches changed files only
        std::vector<std::string> notes;
        std::uint64_t done = 0, total = 0;
        double bytesPerSec = 0;
        std::string item;   // the art pack being updated
        std::string error;
        int packsUpdated = 0;
    };

    explicit Updater(Config cfg);
    ~Updater();
    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    void check();
    void update();  // check first when there is no answer yet
    void cancel();
    bool busy() const { return running_.load(); }
    Status status() const;

    // The build Play starts ("" = none installed or incomplete).
    std::string currentDir() const;
    const Config& config() const { return cfg_; }

    // Blocking variants for the command line (--check / --update): log lines; 0 = success.
    int runBlocking(bool doUpdate, const std::function<void(const std::string&)>& log);

private:
    void start(bool doUpdate);
    void work(bool doUpdate);
    bool fetchRelease();
    bool updateBuild(const Status& s);
    bool updatePacks(const Status& s);
    bool updatePack(const formats::ArtPackManifest& item, const std::string& dest);
    bool downloadWhole(const std::string& url, const std::string& part, std::uint64_t size, const std::string& sha256);
    void setPhase(Phase p, std::uint64_t total = 0);
    bool progress(std::uint64_t done, std::uint64_t total);
    void fail(const std::string& error);
    InstallState readStateFile() const;
    std::string installedVersion() const;  // "" = none, "?" = a game folder that doesn't tell
    bool writeStateFile(const InstallState& s, std::string& error) const;

    Config cfg_;
    mutable std::mutex m_;
    Status st_;
    std::thread worker_;
    std::atomic<bool> cancel_{false}, running_{false};
    double speedT0_ = 0;
};

}  // namespace d2k::launcher
