#include "platform/subtitle_tracks.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
namespace fs = std::filesystem;
using namespace d2k;
int main() {
    namespace cc = platform::captions;
    const auto dir = fs::temp_directory_path() /
                     ("opend2k-subtitles-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 2;
    int bad = 0;
    auto check = [&](bool yes, int line) {
        if (!yes) {
            std::fprintf(stderr, "subtitle store test failed at %d\n", line);
            ++bad;
        }
    };
#define CHECK(c) check(c, __LINE__)
    const fs::path data = dir / "test.vqa";
    const auto folder = dir / "Subtitles";
    const cc::Source ref{data.string(), {}};
    CHECK(cc::key(ref).empty());
    CHECK(cc::key({"ps1:TEST.STR", data.string()}).empty());
    auto write = [&](char ch) {
        std::ofstream f(data, std::ios::binary);
        f << std::string(500000, 'a') << ch << std::string(500000, 'b');
    };
    write('X');
    const auto id = cc::key(ref);
    CHECK(!id.empty());
    write('Y');
    CHECK(cc::key(ref) != id);
    write('X');
    CHECK(cc::key(ref) == id);
    const formats::subtitles::Track t{{110, 1000, "Morning"}, {1550, 2040, "Door seven."}};
    CHECK(cc::load(folder, id, "en").empty());
    CHECK(!cc::store(folder, id, "", t));
    CHECK(!cc::store(folder, "../bad", "en", t));
    CHECK(!cc::store(folder, id, "en", {}));
    CHECK(!fs::exists(dir / "bad.en.srt"));
    CHECK(cc::store(folder, id, "en", t));
    CHECK(cc::load(folder, id, "en") == t);
    CHECK(cc::load(folder, id, "fr").empty());
    CHECK(cc::load(folder, "", "en").empty());
    CHECK(cc::store(folder, id, "fr", t));
    CHECK(!cc::store(folder, id, "fr", {{1, 50, "New"}}));
    CHECK(cc::load(folder, id, "fr") == t);
    const auto where = cc::trackPath(folder, id, "fr");
    if (!where.empty()) {
        std::ofstream f(where, std::ios::trunc);
        f << std::string(formats::subtitles::kMaxFile + 1, ' ');
        f.close();
        CHECK(cc::load(folder, id, "fr").empty());
        CHECK(!cc::store(folder, id, "fr", t));
    }
    const auto source = dir / "from-computer.tmp";
    const auto name = formats::subtitles::fileName(id, "zh-CN");
    CHECK(cc::importTrack(folder, name, source) == cc::Import::Invalid);
    std::ofstream(source) << "a note";
    CHECK(cc::importTrack(folder, name, source) == cc::Import::Invalid);
    std::ofstream(source) << formats::subtitles::encode(t);
    for (const std::string& badName : {std::string("test.en.srt"), "../" + name, id + ".zz.srt", id + ".en.srt.exe",
                                       id + ".en.srt.srt", id + "b.en.srt", "pc-x-eeeeeeeeeeeeeeeeeeeg.en.srt" + std::string{}}) {
        CHECK(cc::importTrack(folder, badName, source) == cc::Import::Invalid);
    }
    CHECK(cc::importTrack(folder, name, source) == cc::Import::Added);
    CHECK(cc::load(folder, id, "zh-CN") == t);
    std::ofstream(source) << formats::subtitles::encode({t.data(), 1});
    CHECK(cc::importTrack(folder, name, source) == cc::Import::Kept);
    CHECK(cc::load(folder, id, "zh-CN") == t);
    CHECK(!fs::exists(dir / name));
    const auto console = "ps1-example-0123456789abcdefabcd.nl.srt";
    CHECK(cc::importTrack(folder, console, source) == cc::Import::Added);
    CHECK(cc::load(folder, "ps1-example-0123456789abcdefabcd", "nl").size() == 1);
    fs::remove_all(dir);
    if (!bad) std::puts("subtitle cache keys, local files and edit preservation passed");
    return bad ? 1 : 0;
}
