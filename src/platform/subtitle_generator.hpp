#pragma once
// Desktop only. A job uses installed local tools and the player's own
// cutscenes. Model installation is a separate, explicit action.
#include "platform/subtitle_tracks.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace d2k::platform::captions {
enum class Phase { Idle, Checking, Fetching, Decoding, Listening, Translating, Saving, Done, Failed, Cancelled };
enum class Problem { None, Tools, Models, Offline, Space, Verify, Folder, Movie, Speech, Translation, Exists, NoVoice };
struct Tools {
    std::filesystem::path whisper, llama, models;
};
Tools tools(const std::filesystem::path& folder);
std::uint64_t neededBytes(const Tools& tools, bool translation);

struct Request {
    std::filesystem::path folder;
    Tools tools;
    std::string language;
    std::vector<Source> films;
    bool fetch = false; // model installation only. No film files are opened.
};
struct Progress {
    Phase phase = Phase::Idle;
    Problem problem = Problem::None;
    int index = 0, total = 0, saved = 0, existing = 0, silent = 0, failed = 0;
    std::uint64_t bytes = 0, expected = 0;
    bool busy() const { return phase >= Phase::Checking && phase <= Phase::Saving; }
};

class Generator {
  public:
    ~Generator();
    bool begin(Request request);
    Progress status() const;
    void cancel() { cancelled_ = true; }
    void join();

  private:
    void run(Request request);
    std::thread thread_;
    std::atomic<bool> cancelled_{false};
    mutable std::mutex mutex_;
    Progress progress_;
};
} // namespace d2k::platform::captions
