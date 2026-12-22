// Community workshop. Synthetic files only, no game data or public network.
#include "editor/workshop.hpp"
#include "editor/workshop_store.hpp"
#include "formats/ini_doc.hpp"
#include "workshop_fixture.hpp"
#include "formats/sha256.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace d2k;
using namespace d2k::editor;
namespace ws = d2k::editor::workshop;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (false)

using d2k::editor::fixture::sample;
using d2k::editor::fixture::make;

static void testEnvelope() {
    using namespace ws;
    std::string err;
    for (bool mission : {false, true}) {
        auto p = make(mission);
        CHECK(p.kind == (mission ? Kind::Mission : Kind::Map));
        CHECK(p.chapters.size() == 1 && p.author == "Lin");
        if (p.chapters.empty()) return;
        CHECK(p.chapters[0].terrain == "BLOXBGBS");
        CHECK(p.chapters[0].width == 20 && p.chapters[0].height == 20);
        CHECK(p.chapters[0].texts[4].title == "Ветер");
        CHECK(p.chapters[0].texts[4].messages.at(14) == "На север!");
        Bytes bytes;
        CHECK(encode(p, bytes, err) && bytes.size() > 68066);
        Package copy;
        CHECK(decode(bytes, copy, err));
        if (copy.chapters.empty()) return;
        const auto f = gameFiles(copy, 0);
        const auto orig = sample(mission);
        CHECK(f.map == orig.map && f.mis == orig.mis);
        CHECK(formats::IniDoc(f.ini).get("Basic", "Name") == "Crosswind");
        CHECK(formats::IniDoc(f.ini).get("OpenD2K", "Playable") == "Yes");
        CHECK(formats::IniDoc(f.overlays[4]).get("Text", "14") == "На север!");
        CHECK(formats::IniDoc(f.ini).get("Basic", "Briefing") == (mission ? "Save_the outpost" : ""));
        Bytes again;
        CHECK(encode(copy, again, err) && again == bytes);
        CHECK(!decode(std::span<const std::uint8_t>(bytes).first(7), copy, err));
        CHECK(!decode(std::span<const std::uint8_t>(bytes).first(bytes.size() - 1), copy, err));
        bytes.push_back(1);
        CHECK(!decode(bytes, copy, err));
        bytes.resize(12);
        std::fill(bytes.begin() + 8, bytes.end(), 255);
        CHECK(!decode(bytes, copy, err));
    }
    auto p = make(true);
    Bytes b;
    p.title = "name\n[Data]";
    CHECK(!encode(p, b, err));
    p.title = "Campaign";
    p.chapters[0].texts[0].briefing = "Hello\n[Data]\nModsFolder=Test";
    CHECK(encode(p, b, err));
    CHECK(!formats::IniDoc(gameFiles(p, 0).ini).hasSection("Data"));
    p.chapters[0].texts[0].messages[8] = "\n[Data]\nTextUib=File";
    CHECK(!encode(p, b, err));
    for (int i = 0; i < 7; ++i) {
        auto f = sample(false);
        if (i == 0) f.ini.replace(f.ini.find("Playable=Yes"), 12, "Playable=No");
        if (i == 1) f.map.resize(13);
        if (i == 2) f.mis.resize(400);
        if (i == 3) f.mis[formats::MisImage::kTilesetOff] = '/';
        if (i == 4) f.map[10] = 0;   // only one start
        if (i == 5) f.map.push_back(1);  // no untyped trailer
        if (i == 6) f.ini += "[Data]\nModsFolder=RequiresAMod\n";
        CHECK(!fromEditor(f, p, err));
    }
}

static void testCampaign() {
    using namespace ws;
    auto p = make(true);
    p.kind = Kind::Campaign;
    for (int i = 1; i < 4; ++i) {
        auto m = make(true);
        m.chapters[0].texts[0].title += std::to_string(i);
        append(p, m.chapters.front());
    }
    CHECK((p.chapters[1].next == std::vector<int>{2}));
    p.cover = 2;
    p.palette = 3;
    p.chapters[0].next = {1, 2};
    p.chapters[1].next = {3};
    auto& t = p.chapters[2].texts;
    for (int lang = 0; lang < kTextLanguages; ++lang)
        t[lang].briefing = "West\nSecond line " + std::to_string(lang);
    Bytes raw;
    std::string e;
    CHECK(encode(p, raw, e));
    Package q;
    CHECK(decode(raw, q, e) && q.cover == 2 && q.palette == 3);
    if (q.chapters.size() < 4) return;
    CHECK(unlocked(q, 0, {}) && !unlocked(q, 1, {}));
    CHECK(unlocked(q, 1, {0}) && unlocked(q, 2, {0}) && !unlocked(q, 3, {0}));
    CHECK(unlocked(q, 3, {0, 1}) && unlocked(q, 3, {0, 2}));
    CHECK(!unlocked(q, 3, {2}));  // a stale record cannot skip the opening
    CHECK(briefing(q.chapters[2], 7) == "West\nSecond line 7");
    CHECK(briefing(q.chapters[0], 7) == "Save\nthe outpost");
    for (int i = 0; i < kTextLanguages; ++i)
        CHECK(q.chapters[2].texts[i].briefing == p.chapters[2].texts[i].briefing);
    CHECK(encode(q, raw, e));
    q.chapters[2].next = {1};
    CHECK(!encode(q, raw, e));  // only forward connections
    q = p;
    q.chapters[0].next = {2};
    CHECK(!encode(q, raw, e));  // orphan
    q = p;
    q.chapters[0].next = {1, 2, 1};
    CHECK(!encode(q, raw, e));  // duplicate
    q = p;
    CHECK(move(q, 2, 1) && q.cover == 1 && q.chapters[1].texts[7].briefing == "West\nSecond line 7");
    // Connections are between story slots. Moving changes which mission occupies a slot.
    CHECK(q.chapters[0].next == p.chapters[0].next && q.chapters[1].next == p.chapters[1].next);
    CHECK(remove(q, 2) && q.chapters.size() == 3 && q.cover == 1);
    CHECK(encode(q, raw, e));
    CHECK(remove(q, 1) && q.cover == 0 && encode(q, raw, e));
    CHECK(!move(q, 0, 9));
}

static void testInstallAndCopy() {
    using namespace ws;
    const auto root = fs::temp_directory_path() / ("d2k-workshop-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto p = make(true);
    p.kind = Kind::Campaign;
    CHECK(append(p, make(true).chapters[0]));
    std::string err;
    Bytes b;
    CHECK(encode(p, b, err));
    const auto id = packageId(b);
    CHECK(validId(id) && !validId("../OTHER") && !validId(std::string(64, 'G')));
    Store s(root.string());
    CHECK(s.entries().empty());
    CHECK(!s.install(b, std::string(64, 'a'), err));
    CHECK(s.entries().empty());
    CHECK(s.install(b, id, err) && s.install(b, id, err));
    const auto rows = s.entries();
    CHECK(rows.size() == 1 && rows[0].id == id && rows[0].title == p.title && rows[0].count == 2);
    CHECK(listPackages(root.string()).empty());
    CHECK(s.stem(id, 1) != s.stem(id, 0) && validStem(s.stem(id, 1)));
    CHECK(s.stem(id, -1).empty() && s.stem("bad", 0).empty());
    CHECK(s.directory("BAD", 0).empty());
    CHECK(fs::is_regular_file(s.archive(id)));
    CHECK(!s.archive(id).empty() && s.archive("../../").empty());
    Package copy;
    CHECK(!s.open("garbage", copy, err));
    CHECK(s.open(id, copy, err));
    if (copy.chapters.size() != 2) { CHECK(false); return; }
    CHECK(readPackage(s.directory(id, 1), s.stem(id, 1)).map == p.chapters[1].map);
    const auto pic = overview(copy.chapters[0], 10);
    CHECK(pic.width == 10 && pic.height == 10 && pic.cells.size() == 100);
    CHECK(std::count(pic.cells.begin(), pic.cells.end(), 'x') == 2);
    const auto hit = s.identify(s.stem(id, 1) + ".MAP");
    CHECK(hit.id == id && hit.chapter == 1);
    CHECK(s.identify("A1V1.MAP").id.empty() && s.identify(s.stem(id, 42) + ".MAP").id.empty());
    std::string stem1, stem2;
    CHECK(s.editCopy(copy, 0, {}, stem1, err) && s.editCopy(copy, 0, {}, stem2, err));
    CHECK(stem1 != stem2 && listPackages(root.string()).size() == 2);
    auto edited = readPackage((root / stem1).string(), stem1);
    edited.map[4] ^= 1;
    CHECK(savePackage(WriteGate(root.string()), "", stem1, edited, err));
    CHECK(readPackage(s.directory(id, 0), s.stem(id, 0)).map != edited.map);
    CHECK(readPackage((root / stem2).string(), stem2).map != edited.map);
    CHECK(s.open(id, copy, err) && copy.chapters[0].map == p.chapters[0].map);
    const auto before = s.entries().size();
    Bytes truncated(b.begin(), b.end() - 3);
    CHECK(!s.install(truncated, packageId(truncated), err) && s.entries().size() == before);
    CHECK(!Store("").install(b, id, err));
    // Sharing checks every chapter. The synthetic PC reference exists only under the test folder.
    fs::create_directories(root / "testdata" / "maps");
    const auto orig = p.chapters[1].map;
    {
        std::ofstream out(root / "testdata" / "maps" / "2PLAY1.MAP", std::ios::binary);
        out.write(reinterpret_cast<const char*>(orig.data()), std::streamsize(orig.size()));
    }
    const auto data = (root / "testdata").string();
    auto change = [&](int n, int cells) {
        for (int i = 0; i < cells; ++i) p.chapters[n].map[4 + 4 * i] = 50;
    };
    change(0, 20);
    change(1, 19);
    CHECK(!canShare(p, data, err));
    change(1, 20);
    CHECK(canShare(p, data, err));  // exactly 95% identical
    std::error_code ec;
    fs::remove_all(root, ec);
}

int main() {
    testEnvelope();
    testCampaign();
    testInstallAndCopy();
    if (failures) return 1;
    std::puts("Workshop tests passed");
    return 0;
}
