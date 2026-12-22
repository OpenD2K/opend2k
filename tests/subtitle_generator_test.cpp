// No external tools, user data or network are needed for these checks.
#include "platform/subtitle_generator.hpp"
#include "platform/settings.hpp"
#include <sstream>

#include <chrono>
#include <cstdio>
#include <fstream>

namespace cc = d2k::platform::captions;
namespace fs = std::filesystem;
int main() {
    const auto dir = fs::temp_directory_path() /
                     ("opend2k-subjob-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 2;
    int bad = 0;
    auto check = [&](bool yes, int line) {
        if (!yes) {
            std::fprintf(stderr, "subtitle generator test failed at %d\n", line);
            ++bad;
        }
    };
#define CHECK(c) check(c, __LINE__)
    using d2k::platform::Settings;
    for (auto line : {"", "cutscenes=1\n", "subtitleLanguage=../../x\n", "subtitleLanguage=xx\n"}) {
        std::istringstream in(line);
        CHECK(Settings::read(in).subtitleLanguage.empty());
    }
    for (auto language : {"en", "fr", "de", "es", "ru", "nl", "uk", "zh-CN", ""}) {
        Settings s;
        s.subtitleLanguage = language;
        std::stringstream in;
        s.write(in);
        const auto loaded = Settings::read(in);
        CHECK(loaded.subtitleLanguage == language && loaded.cutscenes == s.cutscenes);
    }
    cc::Generator g;
    CHECK(!g.status().busy() && g.status().phase == cc::Phase::Idle);
    g.cancel();
    g.join();
    cc::Request p;
    p.folder = dir / "Tracks";
    p.tools.models = dir / "models";
    CHECK(cc::neededBytes(p.tools, false) == 487601967ULL + 885098);
    CHECK(cc::neededBytes(p.tools, true) == 487601967ULL + 885098 + 2497281120ULL);
    p.language = "en";
    CHECK(!g.begin(p)); // no movies
    auto data = dir / "movie.vqa";
    std::ofstream(data) << "Test data only";
    p.films.push_back({data.string(), {}});
    p.language = "../fr";
    CHECK(!g.begin(p));
    p.language = "fr";
    CHECK(g.begin(p));
    g.join();
    CHECK(g.status().phase == cc::Phase::Failed && g.status().problem == cc::Problem::Tools);
    CHECK(!fs::exists(p.tools.models));
    CHECK(!fs::exists(p.folder));
    // Local generation can never start a download. These files are
    // deliberately not executables. A failed preflight must not use them.
    p.tools.whisper = p.tools.llama = data;
    CHECK(g.begin(p));
    g.join();
    CHECK(g.status().phase == cc::Phase::Failed && g.status().problem == cc::Problem::Models);
    CHECK(!fs::exists(p.tools.models));
    CHECK(cc::store(p.folder, cc::key(p.films.front()), p.language, {{1, 800, "Local edit"}}));
    CHECK(g.begin(p));
    g.join();
    CHECK(g.status().phase == cc::Phase::Done && g.status().existing == 1 && g.status().saved == 0);
    CHECK(cc::load(p.folder, cc::key(p.films.front()), p.language).front().text == "Local edit");
    // Requests to install models and read private files are mutually exclusive.
    p.fetch = true;
    CHECK(!g.begin(p));
    p.fetch = false;
    p.folder.clear();
    CHECK(!g.begin(p));
    fs::remove_all(dir);
    if (!bad) std::puts("subtitle generation preflight, separation and edit protection passed");
    return bad ? 1 : 0;
}
