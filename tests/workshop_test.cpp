// Community workshop. Synthetic files only, no game data or public network.
#include "editor/workshop.hpp"
#include "editor/workshop_store.hpp"
#include "editor/workshop_text.hpp"
#include "formats/deflate.hpp"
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
        CHECK(encode(p, bytes, err) && bytes.size() < 8000);  // compressed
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
        bytes.resize(16);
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
        if (i == 4) f.map[4 + 4 * (5 * 20 + 4) + 2] = 0;   // only one start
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
    CHECK(readPackage(s.directory(id, 1), s.stem(id, 1)).map == unpack(p.chapters[1]).map);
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
    CHECK(s.open(id, copy, err) && unpack(copy.chapters[0]).map == unpack(p.chapters[0]).map);
    CHECK(s.ready(id, copy, 0, err) && s.ready(id, copy, 1, err) && !s.ready(id, copy, 2, err));
    // Changed on disk: never played.
    const auto played = fs::path(s.directory(id, 1)) / "data/Missions" / (s.stem(id, 1) + ".ini");
    { std::ofstream(played, std::ios::app) << "[Data]\nModsFolder=x\n"; }
    CHECK(s.ready(id, copy, 0, err) && !s.ready(id, copy, 1, err));

    // The list reads each file once. A damaged one stays in it until the player removes it.
    const auto file = fs::path(s.archive(id)), card = file.parent_path() / "card.json";
    CHECK(fs::exists(card));
    const std::string other(64, 'c');
    fs::create_directories(root / ".workshop" / other);
    { std::ofstream(root / ".workshop" / other / "item.d2kwork") << "D2KWORK2 rubbish"; }
    fs::create_directories(root / ".workshop" / ("not-" + other.substr(4)));
    for (int i = 0; i < 2; ++i) {
        const auto list = s.entries();
        CHECK(list.size() == 2 && list[0].damaged && list[0].id == other && !list[1].damaged && list[1].preview.cells.size() == 400);
    }
    CHECK(fs::exists(root / ".workshop" / other / "card.json"));
    { std::ofstream(card) << "{\"version\":1,\"cols\":64}"; }  // a broken card is made again
    CHECK(s.entries()[1].title == p.title && s.identify(s.stem(id, 1) + ".MAP").chapter == 1);
    CHECK(!s.remove("..", err) && !s.remove("", err) && !s.remove("not-" + other.substr(4), err));
    CHECK(s.remove(other, err) && !fs::exists(root / ".workshop" / other) && fs::exists(file) && fs::exists(root / stem2));
    const auto before = s.entries().size();
    Bytes truncated(b.begin(), b.end() - 3);
    CHECK(!s.install(truncated, packageId(truncated), err) && s.entries().size() == before);
    CHECK(!Store("").install(b, id, err));
    // Sharing checks every chapter. The synthetic PC reference exists only under the test folder.
    fs::create_directories(root / "testdata" / "maps");
    const auto orig = unpack(p.chapters[1]).map;
    {
        std::ofstream out(root / "testdata" / "maps" / "2PLAY1.MAP", std::ios::binary);
        out.write(reinterpret_cast<const char*>(orig.data()), std::streamsize(orig.size()));
    }
    const auto data = (root / "testdata").string();
    auto change = [&](int n, int cells) {
        auto r = unpack(p.chapters[std::size_t(n)]);
        for (int i = 0; i < cells; ++i) r.map[std::size_t(4 + 4 * i)] = 50;
        CHECK(pack(p.chapters[std::size_t(n)], p.kind, r.map, r.mis, err));
    };
    change(0, 20);
    change(1, 19);
    CHECK(!canShare(p, data, err));
    change(1, 20);
    CHECK(canShare(p, data, err));  // exactly 95% identical
    std::error_code ec;
    fs::remove_all(root, ec);
}

static void testStreams() {
    std::uint32_t seed = 7;
    const auto next = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 16; };
    std::vector<ws::Bytes> samples{{}, {1}, ws::Bytes(300000, 0), sample(false).mis};
    for (const unsigned values : {2u, 9u, 60u, 256u}) {
        ws::Bytes b(100000 + next() % 5000);
        for (std::size_t i = 0; i < b.size(); ++i) b[i] = i > 700 && next() % 8 ? b[i - 1 - next() % 700] : std::uint8_t(next() % values);
        samples.push_back(b);
    }
    for (const auto& s : samples) {
        const auto packed = formats::packZlib(s);
        ws::Bytes back;
        CHECK(formats::unpackZlib(packed, s.size(), back) && back == s);
        CHECK(!formats::unpackZlib(packed, s.size() + 1, back) && back.empty());
        if (!s.empty()) CHECK(!formats::unpackZlib(packed, s.size() - 1, back));  // more data than stated
        auto longer = packed;
        longer.push_back(0);
        CHECK(!formats::unpackZlib(longer, s.size(), back));
        for (std::size_t cut = 1; cut < 9 && cut < packed.size(); ++cut)
            CHECK(!formats::unpackZlib(std::span(packed).first(packed.size() - cut), s.size(), back));
        auto sum = packed;
        sum.back() ^= 1;
        CHECK(!formats::unpackZlib(sum, s.size(), back));
        // Damaged anywhere: refused by the checksum at the latest, or without any effect (another way to say the same).
        for (int i = 0; i < 300; ++i) {
            auto bad = packed;
            const auto at = next() % bad.size();
            bad[at] ^= std::uint8_t(1 + next() % 255);
            CHECK(!formats::unpackZlib(bad, s.size(), back) || back == s);
        }
    }
    // Empty blocks cost time and give nothing. Exactly as many as the rule allows pass, one more does not.
    const auto padded = [](std::size_t extra) {
        const ws::Bytes text(4000, 'a');
        ws::Bytes out{0x78, 0x9c};
        std::uint64_t bits = 0;
        int n = 0;
        const auto put = [&](std::uint32_t v, int k) {
            bits |= std::uint64_t(v) << n;
            for (n += k; n >= 8; n -= 8, bits >>= 8) out.push_back(std::uint8_t(bits));
        };
        for (std::size_t i = 0; i < extra; ++i) put(2, 10);  // not the last, fixed codes, end of block
        put(1, 3);  // the last: stored
        if (n) put(0, 8 - n);
        for (const int b : {4000 & 255, 4000 >> 8, ~4000 & 255, (~4000 >> 8) & 255}) out.push_back(std::uint8_t(b));
        out.insert(out.end(), text.begin(), text.end());
        std::uint32_t a = 1, b = 0;
        for (const auto c : text) a = (a + c) % 65521, b = (b + a) % 65521;
        for (const auto v : {b >> 8, b & 255, a >> 8, a & 255}) out.push_back(std::uint8_t(v));
        return out;
    };
    ws::Bytes some;
    CHECK(formats::maxDeflateBlocks(4000) == 56);
    CHECK(formats::unpackZlib(padded(0), 4000, some) && formats::unpackZlib(padded(55), 4000, some) && some.size() == 4000);
    CHECK(!formats::unpackZlib(padded(56), 4000, some) && !formats::unpackZlib(padded(2000000), 4000, some));
    // A stored block and a fixed one, as other programs write them.
    ws::Bytes back;
    const ws::Bytes stored{0x78, 0x01, 0x01, 0x02, 0x00, 0xfd, 0xff, 'h', 'i', 0x01, 0x3b, 0x00, 0xd2};
    CHECK(formats::unpackZlib(stored, 2, back) && back == ws::Bytes({'h', 'i'}));
    const ws::Bytes fixed{0x78, 0x9c, 0xcb, 0xc8, 0x04, 0x00, 0x01, 0x3b, 0x00, 0xd2};
    CHECK(formats::unpackZlib(fixed, 2, back) && back == ws::Bytes({'h', 'i'}));
    CHECK(!formats::unpackZlib(fixed, 100u << 20, back));  // asks for memory it can't fill
}

// The 0.0.8 test versions wrote this format. Same header without the packed sizes, then the plain records.
static ws::Bytes oldFile(const ws::Package& p, const ws::Bytes& now) {
    const std::size_t n = now[8] | now[9] << 8 | now[10] << 16;
    std::string json(now.begin() + 16, now.begin() + 16 + std::ptrdiff_t(n));
    for (const auto& c : p.chapters) {
        const auto text = ",\"packed\":" + std::to_string(c.packed.size());
        json.erase(json.find(text), text.size());
    }
    ws::Bytes out{'D', '2', 'K', 'W', 'O', 'R', 'K', '1'};
    for (int i = 0; i < 4; ++i) out.push_back(std::uint8_t(json.size() >> (8 * i)));
    out.insert(out.end(), json.begin(), json.end());
    for (const auto& c : p.chapters) {
        auto r = ws::unpack(c);
        r.mis[67400] = 9;  // the areas that must be empty now were kept then
        out.insert(out.end(), r.map.begin(), r.map.end());
        out.insert(out.end(), r.mis.begin(), r.mis.end());
    }
    return out;
}

static void testFormat() {
    using namespace ws;
    std::string err;
    auto p = make(true);
    p.kind = Kind::Campaign;
    CHECK(append(p, make(true).chapters[0]));
    Bytes good;
    Package q;
    CHECK(encode(p, good, err) && decode(good, q, err));
    CHECK(std::string(good.begin(), good.begin() + 8) == "D2KWORK2");
    // Every single damaged byte of the header or the streams is refused or gives a valid package. None may crash.
    for (std::size_t i = 0; i < good.size(); i += 7) {
        auto bad = good;
        bad[i] ^= 0x15;
        Bytes again;
        if (decode(bad, q, err)) CHECK(encode(q, again, err));
        else CHECK(!err.empty());
    }
    const auto lie = [&](const std::string& from, const std::string& to) {
        const std::size_t n = good[8] | good[9] << 8 | good[10] << 16;
        std::string json(good.begin() + 16, good.begin() + 16 + std::ptrdiff_t(n));
        const auto at = json.find(from);
        CHECK(at != std::string::npos);
        json.replace(at, from.size(), to);
        Bytes out(good.begin(), good.begin() + 16);
        for (int i = 0; i < 4; ++i) out[std::size_t(8 + i)] = std::uint8_t(json.size() >> (8 * i));
        out.insert(out.end(), json.begin(), json.end());
        out.insert(out.end(), good.begin() + 16 + std::ptrdiff_t(n), good.end());
        return decode(out, q, err);
    };
    CHECK(lie("Lin", "Bob"));
    CHECK(!lie("\"mis\":68066", "\"mis\":68070"));
    CHECK(!lie("\"map\":1604", "\"map\":4194308"));
    CHECK(!lie("\"packed\":", "\"packed\":9"));
    CHECK(!lie("\"side\":2", "\"side\":2,\"file\":\"x\""));
    CHECK(!lie("\"side\":2", "\"side\":2,\"side\":2,\"x\":1"));
    CHECK(!lie("Lin", "a\u202eb"));
    CHECK(!lie("Lin", "www.example.org"));
    // Large maps stay compressed in memory. 24 of the largest fit into a campaign, 25 don't.
    Package big;
    CHECK(fromEditor(sample(true, 1024), big, err));
    CHECK(big.chapters[0].mapBytes == 4 + 4u * 1024 * 1024 && big.chapters[0].packed.size() < 100000);
    big.kind = Kind::Campaign;
    const auto chapter = big.chapters[0];
    while (big.chapters.size() < 24) CHECK(append(big, chapter));
    CHECK(encode(big, good, err) && decode(good, q, err) && q.chapters.size() == 24);
    CHECK(append(big, chapter) && !encode(big, good, err) && err == "This file is too large.");

    // Format 1: a file of a test version opens, plays and is written as format 2.
    CHECK(encode(p, good, err));
    const auto old = oldFile(p, good);
    CHECK(isOldFormat(old) && !isOldFormat(good));
    CHECK(decode(old, q, err));
    Bytes now;
    CHECK(encode(q, now, err) && now == good);
    auto cut = old;
    cut.pop_back();
    CHECK(!decode(cut, q, err));
    const auto root = fs::temp_directory_path() / ("d2k-workshop-old-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Store s(root.string());
    CHECK(s.install(old, packageId(old), err) && s.open(packageId(old), q, err) && s.entries().size() == 1);
    // As the test version installed it: with the bytes behind the messages.
    auto f = readPackage(s.directory(packageId(old), 0), s.stem(packageId(old), 0));
    f.mis[67400] = 9;
    CHECK(savePackage(WriteGate(root.string()), ".workshop/" + packageId(old) + "/maps", s.stem(packageId(old), 0), f, err));
    CHECK(s.open(packageId(old), q, err));
    std::error_code ec;
    fs::remove_all(root, ec);
}

static void testExport() {
    using namespace ws;
    std::string err;
    Place place;
    Package p;
    auto f = sample(true);
    for (const std::size_t at : {std::size_t(41), std::size_t(88 + 7608 + 44), std::size_t(88 + 7 * 7608 + 3851), std::size_t(61016 + 72 * 3),
                                 std::size_t(65624 + 5), std::size_t(66968 + 60), std::size_t(67168 + 199), std::size_t(67374), std::size_t(68065)})
        f.mis[at] = 0x5a;
    f.mis[88 + 7608 + 43] = f.mis[88 + 7608 + 3852] = 0x5a;  // used by the game
    CHECK(fromEditor(f, p, err));
    const auto mis = unpack(p.chapters[0]).mis;
    CHECK(std::count(mis.begin(), mis.end(), 0x5a) == 2);
    CHECK(mis[88 + 7608 + 43] == 0x5a && mis[88 + 7608 + 3852] == 0x5a);
    // Extended records keep what is used, and nothing else.
    auto image = formats::MisImage(sample(true).mis);
    image.makeExtended();
    f = sample(true);
    f.mis = image.bytes();
    f.mis[68066] = 70;  // events
    f.mis[68068] = 50;  // conditions
    const std::size_t conditions = 68070, events = conditions + 208 * 28;
    f.mis[conditions + 27] = f.mis[events + 6 * 72 - 1] = 0x5a;
    f.mis[conditions + 2 * 28] = f.mis[events + 6 * 72] = 0x5b;
    CHECK(fromEditor(f, p, err));
    const auto ext = unpack(p.chapters[0]).mis;
    CHECK(std::count(ext.begin(), ext.end(), 0x5a) == 2 && std::count(ext.begin(), ext.end(), 0x5b) == 0);

    // A start without room for a base, with its place.
    f = sample(false);
    f.map[4 + 4 * (4 * 20 + 3)] = 48;
    f.map[4 + 4 * (4 * 20 + 3) + 1] = 0;
    CHECK(!fromEditor(f, p, err, &place) && place.x == 4 && place.y == 5);
    f = sample(true);
    f.ini.replace(f.ini.find("Lin"), 3, "a\xE2\x80\x8B" "b");
    CHECK(!fromEditor(f, p, err, &place) && std::string(place.field) == "Author" && place.chapter == -1);
    f = sample(true);
    f.overlays[4] = "[Basic]\nName=Ветер\nBriefing=\xE2\x80\xAE" "abc\n";
    CHECK(!fromEditor(f, p, err, &place) && std::string(place.field) == "Briefing" && place.chapter == 0 && place.language == 4);
}

static void testTexts() {
    using enum ws::TextFault;
    const auto of = [](std::string_view s) { return ws::checkText(s, 200, true); };
    for (const char* s : {"", "Two\nlines", "می\u200Cخواهم", "👩\u200D🚀", "❤\uFE0F\u200D🔥", "é", "e\u0301\u0302\u0303\u0304", "沙漠", "a\u00A0b"}) CHECK(of(s) == None);
    for (const char* s : {"a\tb", "a\rb", "\x7f", "a\u200Bb", "\u200Da", "a\u200D", "a\u200D\u200Db", "\u202Eabc", "\uFEFFa", "\u3164", "\u2800", "\u00AD",
                          "\uE000", "\u2028", "e\u0301\u0301\u0301\u0301\u0301", "\xC0\x80", "\xED\xA0\x80", "\xF5\x80\x80\x80", "\xE2\x82"}) CHECK(of(s) == Hidden);
    CHECK(ws::checkText("a\nb", 9) == Hidden && ws::checkText("abcd", 3) == Long);
    CHECK(ws::checkTitle("  ") == Empty && ws::checkTitle("\u00A0") == Empty && ws::checkTitle("?") == None && ws::checkTitle("Dune") == None);
    for (const char* s : {"https://a", "see WWW.x", "opend2k.com", "a.COM, b", "x.io/", "t.me/abc", "д.ru"}) CHECK(ws::hasLink(s));
    for (const char* s : {"Hold on...go", "v1.5", "e.g. this", "awww. nice", "a.community", "End.Then more", "1.2/3", "x.ab/ c"}) CHECK(!ws::hasLink(s));
}

int main() {
    testStreams();
    testFormat();
    testExport();
    testTexts();
    testEnvelope();
    testCampaign();
    testInstallAndCopy();
    if (failures) return 1;
    std::puts("Workshop tests passed");
    return 0;
}
