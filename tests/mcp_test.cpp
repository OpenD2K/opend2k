// The editor's MCP server for AI assistants (docs/editor-mcp.md): the JSON-RPC protocol, the tools on a synthetic
// tileset (no game data needed), the IP rule (original maps refused, paths confined to the user maps folder), the live
// link (pairing, one change applied and undone over a real 127.0.0.1 socket), and - with the player's game data - the
// owner's acceptance scenario: "a mission where House Harkonnen fights against the Emperor, who gets a few waves of
// Sardaukar reinforcements", saved as a user mission and played headless until the waves have landed.
#include "editor/mcp/encode.hpp"
#include "editor/mcp/headless_host.hpp"
#include "editor/mcp/server.hpp"
#include "editor/mission_basic.hpp"
#include "formats/bintables.hpp"
#include "formats/io.hpp"
#include "formats/map.hpp"
#include "formats/mis.hpp"
#include "formats/templates.hpp"
#include "formats/tileatr.hpp"
#include "game/world.hpp"
#include "net/local_link.hpp"
#include "platform/editor_link.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#ifndef D2K_GAME_DATA_DIR
#define D2K_GAME_DATA_DIR ""
#endif

namespace fs = std::filesystem;
using namespace d2k;
using namespace d2k::editor;
using formats::json::Value;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        ++checks;                                                                         \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

// The editor tests' synthetic tables (tests/editor_test.cpp): sand / rock / dune tiles of the kit's plain sets.
formats::TileAtr syntheticAtr() {
    formats::TileAtr a{};
    for (int t = 0; t < 800; ++t) a.flags[std::size_t(t)] = 0x2000 | 0x4000;
    for (int t : {48, 49, 50, 51, 52, 68, 69, 70, 71, 72}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x10000;
    for (int t : {63, 64, 65, 66, 81, 83, 84, 103, 104}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x10000;
    for (int t : {552, 553, 554, 555, 556, 572, 573, 574, 575, 576, 592, 593, 594, 595, 596}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x8000;
    return a;
}
formats::TileData syntheticTileData() {
    formats::TileData td{};
    for (auto& e : td) e = {0xFFFF, 0xFF, formats::SpecialType::Nothing};
    td[20] = {9, 7, formats::SpecialType::Unit};
    return td;
}

fs::path tempDir(const char* name) {
    const fs::path p = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p;
}

// One JSON-RPC exchange.
struct Session {
    mcp::Server& server;
    int id = 0;
    Value last;
    std::string raw;
    std::string request(const std::string& method, const std::string& params = "{}") {
        raw = server.handle("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(++id) + ",\"method\":" + mcp::quote(method) + ",\"params\":" + params + "}");
        std::string err;
        last = {};
        formats::json::parse(raw, last, err);
        return raw;
    }
    // tools/call: the text; `isError` out.
    std::string call(const std::string& name, const std::string& args, bool* isError = nullptr) {
        request("tools/call", "{\"name\":" + mcp::quote(name) + ",\"arguments\":" + args + "}");
        const Value* r = formats::json::field(last, "result");
        if (!r) return "<no result: " + raw + ">";
        const Value* e = formats::json::field(*r, "isError");
        if (isError) *isError = e && e->b;
        const Value* c = formats::json::field(*r, "content");
        return c && !c->arr.empty() ? formats::json::str(c->arr[0], "text") : std::string();
    }
    bool ok(const std::string& name, const std::string& args) {
        bool e = true;
        const std::string t = call(name, args, &e);
        if (e) std::fprintf(stderr, "  %s failed: %s\n", name.c_str(), t.c_str());
        return !e;
    }
};

bool contains(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
int countFiles(const fs::path& dir) {
    int n = 0;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) n += it->is_regular_file();
    return n;
}

void testProtocol() {
    const fs::path um = tempDir("d2k-mcp-test-protocol");
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    mcp::HeadlessHost host("", um.string(), 1024);
    host.setTestServices(&kit, &st, nullptr, &atr);
    mcp::EditorTools tools(host);
    mcp::Server server(tools, true);
    Session s{server};

    s.request("initialize", "{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"test\",\"version\":\"1\"}}");
    CHECK(contains(s.raw, "\"protocolVersion\":\"2025-06-18\"") && contains(s.raw, "\"tools\""));
    CHECK(server.handle("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}").empty());  // a notification: no answer
    s.request("ping");
    CHECK(contains(s.raw, "\"result\":{}"));
    s.request("tools/list");
    for (const char* t : {"new_map", "paint_terrain", "set_start", "generate", "mission_add_event", "check_map", "save", "undo", "test_map",
                          "connect_game", "preview", "get_region", "mission_set_sides", "place_base"})
        CHECK(contains(s.raw, (std::string("\"name\":\"") + t + "\"").c_str()));
    CHECK(contains(s.raw, "REPEATING"));  // mission_add_event documents repeating reinforcements (Interval)
    s.request("no/such/method");
    CHECK(contains(s.raw, "-32601"));
    CHECK(contains(server.handle("{not json"), "-32700"));
    s.request("tools/call", "{\"name\":\"no_such_tool\",\"arguments\":{}}");
    CHECK(contains(s.raw, "-32602"));
    bool err = false;
    CHECK(contains(s.call("map_info", "{}", &err), "No map is open") && err);

    // A new map, painting with symmetry, starts, undo / redo.
    CHECK(s.ok("new_map", "{\"width\":48,\"height\":48,\"kind\":\"skirmish\",\"name\":\"Test map\"}"));
    const MapDocument& d = host.core().document();
    CHECK(d.width() == 48 && d.height() == 48 && d.name() == "Test map");
    CHECK(s.ok("paint_terrain", "{\"class\":\"rock\",\"rect\":{\"x\":4,\"y\":4,\"w\":12,\"h\":12},\"symmetry\":\"half-turn\"}"));
    CHECK(mcp::cellLetter(host.core(), 9, 9) == '#');
    CHECK(mcp::cellLetter(host.core(), 47 - 9, 47 - 9) == '#');  // the half-turn image
    CHECK(mcp::cellLetter(host.core(), 30, 5) == '.');
    CHECK(host.core().symmetry() == Symmetry::Off);  // the editor's own setting is put back
    CHECK(s.ok("set_start", "{\"x\":9,\"y\":9}"));
    CHECK(s.ok("set_start", "{\"x\":38,\"y\":38}"));
    int starts = 0;
    for (const MapObject& o : d.objects()) starts += o.kind == ObjectKind::Start;
    CHECK(starts == 2);
    const std::string region = s.call("get_region", "{\"x\":0,\"y\":0,\"w\":20,\"h\":20}");
    CHECK(contains(region, "#") && contains(region, "start #1 at 9,9"));
    CHECK(s.ok("place_spice", "{\"kind\":\"thick\",\"circle\":{\"x\":24,\"y\":24,\"r\":3}}"));
    CHECK(d.cell(24, 24).spice == 2);
    CHECK(s.ok("place_spice", "{\"kind\":\"thin\",\"rect\":{\"x\":9,\"y\":10,\"w\":2,\"h\":1}}"));
    CHECK(d.cell(10, 10).spice == 0);  // spice lies on sand only
    const std::uint64_t before = d.contentHash();
    CHECK(s.ok("paint_terrain", "{\"class\":\"dunes\",\"ellipse\":{\"x\":20,\"y\":30,\"w\":8,\"h\":6}}"));
    CHECK(d.contentHash() != before);
    CHECK(contains(s.call("undo", "{}"), "Undone: Paint"));
    CHECK(d.contentHash() == before);
    CHECK(contains(s.call("redo", "{}"), "Redone"));
    CHECK(d.contentHash() != before);
    s.call("undo", "{}");
    // The preview: a PNG image block, schematic colours.
    s.request("tools/call", "{\"name\":\"preview\",\"arguments\":{\"scale\":4}}");
    CHECK(contains(s.raw, "\"type\":\"image\"") && contains(s.raw, "\"mimeType\":\"image/png\"") && contains(s.raw, "iVBORw0KGgo"));
    // Check, then save as a user map: it lands under the user maps folder only.
    CHECK(contains(s.call("check_map", "{}"), "Check map:"));
    CHECK(s.ok("save", "{\"name\":\"Test map\"}"));
    CHECK(fs::exists(um / "TEST_MAP" / "data" / "Missions" / "TEST_MAP.MAP"));
    const auto pk = listPackages(um.string());
    CHECK(pk.size() == 1 && pk[0].stem == "TEST_MAP" && pk[0].starts == 2);
    // Reopen it by name; a second save writes in place.
    CHECK(s.ok("new_map", "{\"width\":32,\"height\":32}"));
    CHECK(s.ok("open_map", "{\"name\":\"TEST_MAP\"}"));
    CHECK(host.core().document().width() == 48 && host.core().document().cell(24, 24).spice == 2);
    CHECK(s.ok("save", "{}"));
    CHECK(listPackages(um.string()).size() == 1);
    // test_map is the live link's: headless, a clear message.
    CHECK(contains(s.call("test_map", "{}", &err), "live link") && err);
    // resize
    CHECK(s.ok("resize", "{\"width\":64,\"height\":40,\"anchor\":0}"));
    CHECK(host.core().document().width() == 64 && host.core().document().height() == 40);

    // The mission layer (synthetic: unit types by number; no Templates.bin).
    CHECK(contains(s.call("new_map", "{\"width\":40,\"height\":40}", &err), "unsaved changes") && err);  // (the resize)
    CHECK(s.ok("new_map", "{\"width\":40,\"height\":40,\"kind\":\"mission\",\"discard_changes\":true}"));
    CHECK(s.ok("mission_set_sides",
               "{\"player_side\":0,\"sides\":[{\"side\":0,\"house\":\"Harkonnen\",\"credits\":3000},{\"side\":1,\"house\":\"Emperor\",\"computer\":true}]}"));
    const BasicMission bm = readBasicMission(host.core().document());
    CHECK(bm.sides[0].house == 1 && bm.sides[1].house == 3 && bm.sides[1].computer && bm.sides[0].credits == 3000);
    const std::string add = s.call("mission_add_event",
                                   "{\"action\":\"reinforcements\",\"side\":1,\"units\":[5,5,5],\"x\":30,\"y\":5,\"when\":[{\"type\":\"interval\","
                                   "\"start\":\"1:00\",\"every\":\"2:00\",\"times\":3}]}",
                                   &err);
    CHECK(!err && contains(add, "every 2:00") && contains(add, "3 times"));
    MissionScript sc = host.core().script();
    CHECK(!sc.events.empty());
    {
        EventView e{sc.events.back()};
        CHECK(e.type() == event_type::Reinforcement && e.side() == 1 && e.units().size() == 3 && e.arg4() == 1);
        const auto cs = e.conditions();
        CHECK(cs.size() == 1);
        ConditionView c{sc.conditions[std::size_t(cs[0].first)]};
        CHECK(c.type() == condition_type::Interval && c.val1() == 60u * kTicksPerGameSecond && c.val2() == 120u * kTicksPerGameSecond && c.value() == 3);
    }
    const int nEvents = int(sc.events.size());
    CHECK(s.ok("set_map_info", R"({"language":"ko","description":"전선을 지켜라."})"));
    CHECK(host.core().document().description(8) == "전선을 지켜라.");
    CHECK(contains(s.call("set_map_info", R"({"language":"invalid","name":"bad"})", &err), "Unknown map language") && err);
    CHECK(s.ok("mission_add_event", R"({"action":"message","message":{"en":"Hold the line","de":"Haltet die Stellung","ko-KR":"전선을 지켜라."},"when":[{"type":"time","at":"0:30"}]})"));
    sc = host.core().script();
    CHECK(int(sc.events.size()) == nEvents + 1);
    {
        const std::uint32_t mid = EventView{sc.events.back()}.messageId();
        CHECK(mid > 0 && messageText(host.core().document().ini(), mid) == "Hold the line");
        CHECK(messageText(host.core().document().overlay(2), mid) == "Haltet die Stellung");
        CHECK(messageText(host.core().document().overlay(8), mid) == "전선을 지켜라.");
    }
    CHECK(contains(s.call("mission_get", "{}"), "Hold the line"));
    // Edit (new conditions replace the old; orphans go) and remove.
    const int condsBefore = int(host.core().script().conditions.size());
    CHECK(s.ok("mission_edit_event", "{\"number\":" + std::to_string(nEvents) + ",\"when\":[{\"type\":\"time\",\"at\":\"3:00\"}],\"deploy\":\"guard\"}"));
    sc = host.core().script();
    CHECK(int(sc.conditions.size()) == condsBefore);  // one added, the orphaned interval removed
    CHECK(EventView{sc.events[std::size_t(nEvents - 1)]}.arg4() == 0);
    CHECK(s.ok("mission_remove_event", "{\"number\":" + std::to_string(nEvents + 1) + "}"));
    CHECK(int(host.core().script().events.size()) == nEvents);
    CHECK(contains(s.call("mission_add_event", "{\"action\":\"fly to the moon\"}", &err), "Unknown action") && err);
    CHECK(contains(s.call("mission_add_event", "{\"action\":\"reinforcements\",\"side\":1}", &err), "needs \"units\"") && err);
    // Undo takes a mission step back like any other.
    CHECK(contains(s.call("undo", "{}"), "Delete event"));
    CHECK(int(host.core().script().events.size()) == nEvents + 1);

    // Generate from a recipe (the synthetic tables: the generator still makes a map of that size).
    if (host.core().generator.available()) {
        const std::string g = s.call("generate", "{\"recipe\":\"size=64x48,seed=7,players=2\"}", &err);
        if (err) std::fprintf(stderr, "  generate: %s\n", g.c_str());
        CHECK(!err && host.core().document().width() == 64 && host.core().document().height() == 48);
        CHECK(host.core().document().kind() == MapKind::Mission);  // a mission stays a mission
        CHECK(contains(s.call("undo", "{\"steps\":2}"), "Undone"));
        CHECK(host.core().document().width() == 40);
        CHECK(contains(s.call("generate", "{\"recipe\":\"not a recipe!!\"}", &err), "Not a recipe") && err);
    }
    std::printf("mcp protocol + tools: ok\n");
}

void testIpRule() {
    // A fake data folder with an "original" map: listed only as a count, refused by open_map, never written.
    const fs::path root = tempDir("d2k-mcp-test-ip");
    const fs::path data = root / "data", um = root / "usermaps";
    fs::create_directories(data / "maps");
    fs::create_directories(data / "Missions");
    {
        std::FILE* f = std::fopen((data / "maps" / "ORIG1.MAP").string().c_str(), "wb");
        std::fputs("x", f);
        std::fclose(f);
    }
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    mcp::HeadlessHost host(data.string(), um.string(), 128);
    host.setTestServices(&kit, &st, nullptr, &atr);
    mcp::EditorTools tools(host);
    mcp::Server server(tools, true);
    Session s{server};
    bool err = false;
    const std::string list = s.call("list_maps", "{}");
    CHECK(contains(list, "1 original game maps") && !contains(list, "ORIG1"));  // the name is not even sent
    CHECK(contains(s.call("open_map", "{\"name\":\"ORIG1\"}", &err), "original game data") && err);
    CHECK(contains(s.call("open_map", "{\"name\":\"orig1.map\"}", &err), "original game data") && err);
    // Paths are confined to the user maps folder.
    CHECK(contains(s.call("open_map", "{\"name\":\"../../etc/passwd\"}", &err), "No user map") && err);
    CHECK(contains(s.call("open_map", "{\"name\":\"/etc/hosts\"}", &err), "No user map") && err);
    CHECK(s.ok("new_map", "{\"width\":32,\"height\":32}"));
    const int dataFiles = countFiles(data);
    CHECK(s.ok("save", "{\"name\":\"../../../evil/ORIG1\"}"));
    const auto pk = listPackages(um.string());
    CHECK(pk.size() == 1 && pk[0].stem != "ORIG1" && pk[0].stem.find('.') == std::string::npos && pk[0].stem.find('/') == std::string::npos);
    CHECK(countFiles(data) == dataFiles);              // nothing written into the game data
    CHECK(!fs::exists(root / "evil") && !fs::exists(root.parent_path() / "evil"));
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(root, ec)) CHECK(e.path().filename() == "data" || e.path().filename() == "usermaps");
    std::printf("mcp IP rule + path confinement: ok\n");
}

// The live link: the game side (platform::EditorLink over a host) and the client (net::LinkClient) on 127.0.0.1.
void testLiveLink() {
    const fs::path um = tempDir("d2k-mcp-test-link");
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    auto hostOwned = std::make_unique<mcp::HeadlessHost>("", um.string(), 128);
    mcp::HeadlessHost& host = *hostOwned;
    host.setTestServices(&kit, &st, nullptr, &atr);
    std::string e;
    CHECK(host.newMap(40, 40, "BLOXBGBS", false, e));
    const fs::path linkFile = um / "editor-link.txt";
    platform::EditorLink link(std::move(hostOwned), linkFile.string(), "test");
    if (!link.setEnabled(true, e)) {
        std::printf("mcp live link: skipped (%s)\n", e.c_str());
        return;
    }
    CHECK(fs::exists(linkFile) && link.code().size() == 6 && link.port() >= net::kEditorLinkPort);
    int paired = 0;
    link.onPaired = [&] { ++paired; };
    // The game polls once per frame; the client blocks: poll on another thread meanwhile (the game's main loop).
    std::atomic<bool> stop{false};
    std::atomic<int> applied{0};
    std::thread frames([&] {
        while (!stop) {
            if (link.poll()) ++applied;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    auto exchange = [&](net::LinkClient& c, const std::string& line) {
        std::string r;
        c.sendLine(line);
        c.readLine(r, 5000);
        return r;
    };
    // A wrong code is refused and the connection dropped.
    net::LinkClient bad;
    CHECK(bad.connect(link.port(), e));
    CHECK(exchange(bad, "{\"hello\":\"000000x\"}") == "{\"ok\":false}");
    std::string r;
    CHECK(!bad.readLine(r, 300));
    bad.close();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    // The right code: then a change, applied in the "game" and undone through the link.
    net::LinkClient c;
    CHECK(c.connect(link.port(), e));
    CHECK(exchange(c, "{\"hello\":\"" + link.code() + "\"}") == "{\"ok\":true}");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(paired == 1);
    const std::uint64_t h0 = host.core().document().contentHash();
    const std::string paint = exchange(c, "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"paint_terrain\","
                                          "\"arguments\":{\"class\":\"rock\",\"rect\":{\"x\":5,\"y\":5,\"w\":10,\"h\":10}}}}");
    CHECK(contains(paint, "\"id\":7") && contains(paint, "Painted rock") && contains(paint, "\"isError\":false"));
    stop = true;
    frames.join();
    CHECK(host.core().document().contentHash() != h0 && mcp::cellLetter(host.core(), 9, 9) == '#');
    CHECK(host.core().history().canUndo() && std::string(host.core().history().undoLabel()) == "Paint");
    stop = false;
    std::thread frames2([&] {
        while (!stop) {
            link.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    const std::string undo = exchange(c, "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"undo\",\"arguments\":{}}}");
    CHECK(contains(undo, "Undone: Paint"));
    // test_map in the game: the host decides (this headless host says no).
    const std::string test = exchange(c, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"test_map\",\"arguments\":{}}}");
    CHECK(contains(test, "\"id\":9") && contains(test, "\"isError\":true"));
    stop = true;
    frames2.join();
    CHECK(host.core().document().contentHash() == h0);
    CHECK(applied >= 1 && link.requests() == 3);
    std::printf("  (port %u)\n", unsigned(link.port()));
    link.setEnabled(false, e);
    CHECK(!fs::exists(linkFile));
    std::printf("mcp live link: ok\n");
}

// The owner's acceptance scenario with the player's game data (skipped without it): the tool calls an assistant makes
// for "I want to create a mission where House Harkonnen fights against the Emperor. The Emperor should receive a few
// waves of Sardaukar reinforcements during the battle." The saved mission is then played headless: Sardaukar must
// land for the Emperor more than once.
void testAcceptanceScenario() {
    const std::string data = D2K_GAME_DATA_DIR;
    if (data.empty() || formats::findFileNoCase(data + "/bin", "Templates.bin").empty()) {
        std::printf("mcp acceptance scenario: skipped (no game data)\n");
        return;
    }
    const fs::path um = tempDir("d2k-mcp-test-scenario");
    mcp::HeadlessHost host(data, um.string(), 128);
    mcp::EditorTools tools(host);
    mcp::Server server(tools, true);
    Session s{server};
    s.request("initialize", "{}");
    CHECK(s.ok("new_map", "{\"width\":64,\"height\":64,\"kind\":\"mission\",\"tileset\":\"BLOXBGBS\",\"name\":\"Harkonnen against the Emperor\"}"));
    CHECK(s.ok("paint_terrain", "{\"class\":\"rock\",\"ellipse\":{\"x\":2,\"y\":40,\"w\":22,\"h\":22}}"));
    CHECK(s.ok("paint_terrain", "{\"class\":\"rock\",\"ellipse\":{\"x\":40,\"y\":2,\"w\":22,\"h\":22}}"));
    CHECK(s.ok("paint_terrain", "{\"class\":\"dunes\",\"ellipse\":{\"x\":26,\"y\":26,\"w\":12,\"h\":12}}"));
    CHECK(s.ok("place_spice", "{\"kind\":\"thick\",\"circle\":{\"x\":20,\"y\":22,\"r\":5}}"));
    CHECK(s.ok("place_spice", "{\"kind\":\"thin\",\"circle\":{\"x\":44,\"y\":42,\"r\":6}}"));
    CHECK(s.ok("mission_set_sides", "{\"player_side\":0,\"sides\":[{\"side\":0,\"house\":\"Harkonnen\",\"credits\":5000,\"tech\":5},"
                                    "{\"side\":1,\"house\":\"Emperor\",\"credits\":8000,\"tech\":6,\"computer\":true}]}"));
    CHECK(s.ok("place_base", "{\"x\":12,\"y\":51,\"side\":0,\"kit\":1,\"army\":4}"));
    CHECK(s.ok("place_base", "{\"x\":51,\"y\":12,\"side\":1,\"kit\":3,\"army\":3}"));
    const std::string wave = s.call("mission_add_event",
                                    "{\"action\":\"reinforcements\",\"side\":1,\"units\":[\"Sardaukar\",\"Sardaukar\",\"Sardaukar\",\"Sardaukar\"],"
                                    "\"x\":50,\"y\":14,\"deploy\":\"attack\",\"when\":[{\"type\":\"interval\",\"start\":\"0:30\",\"every\":\"0:40\",\"times\":3}]}");
    CHECK(contains(wave, "every 0:40") && contains(wave, "Emperor"));
    CHECK(s.ok("mission_add_event", "{\"action\":\"message\",\"message\":{\"en\":\"The Emperor's Sardaukar are coming. Hold the line!\"},"
                                    "\"when\":[{\"type\":\"time\",\"at\":\"0:30\"}]}"));
    CHECK(s.ok("set_map_info", "{\"description\":\"Destroy the Emperor's base. Sardaukar will arrive in waves.\"}"));
    const std::string mission = s.call("mission_get", "{}");
    CHECK(contains(mission, "wins the mission") && contains(mission, "loses the mission"));  // the basic rule covers win / lose
    const std::string check = s.call("check_map", "{}");
    CHECK(contains(check, "0 error(s)"));
    const std::string saved = s.call("save", "{\"name\":\"Harkonnen against the Emperor\"}");
    CHECK(contains(saved, "Custom missions"));
    const auto pk = listPackages(um.string());
    CHECK(pk.size() == 1 && pk[0].mission && pk[0].playable);
    if (pk.empty()) return;

    // Play it headless (the saved files, as the game loads a user mission) and count the Emperor's Sardaukar.
    const std::string dir = packageMissionsDir(pk[0].dir), stem = pk[0].stem;
    const auto map = formats::loadMap(formats::findFileNoCase(dir, stem + ".MAP"));
    const auto mis = formats::loadMis(formats::findFileNoCase(dir, "_" + stem + ".MIS"));
    const std::string bin = data + "/bin";
    auto templates = std::make_unique<formats::Templates>(formats::loadTemplates(formats::findFileNoCase(bin, "Templates.bin")));
    const auto speed = formats::loadSpeed(formats::findFileNoCase(bin, "SPEED.BIN"));
    const auto armour = formats::loadArmour(formats::findFileNoCase(bin, "ARMOUR.BIN"));
    const auto builexp = formats::readFile(formats::findFileNoCase(bin, "BUILEXP.BIN"));
    const auto tileData = formats::loadTileData(formats::findFileNoCase(bin, "TILEDATA.BIN"));
    const auto tileAtr = formats::loadTileAtr(formats::findFileNoCase(bin, mis.tileAttributes + ".BIN"));
    int sardaukar = -1;
    for (int t = 0; t < int(templates->bin.unitCount); ++t)
        if (std::string(templates->bin.unitNames[t]) == "Sardaukar" || std::string(templates->bin.unitNames[t]) == "SARDAUKAR") sardaukar = t;
    CHECK(sardaukar >= 0);
    game::World w(map, mis, tileAtr, tileData, {templates.get(), &speed, &armour, nullptr, &builexp}, 0);
    auto count = [&] {
        int n = 0;
        const auto& sd = w.sides()[1];
        for (int i = sd.firstUnit; i != -1; i = sd.nextObject(i)) n += sd.units[std::size_t(i)].type == sardaukar;
        return n;
    };
    // A wave = Sardaukar arriving after a quiet spell (a carryall drops them one by one within a few seconds).
    int waves = 0, last = count(), peak = last, lastArrival = -100000, arrived = 0;
    const int start = last;
    for (int t = 0; t < 25 * 160 && !w.gameOver(); ++t) {
        w.tick();
        const int n = count();
        if (n > last) {
            if (t - lastArrival > 250) ++waves;
            lastArrival = t;
            arrived += n - last;
        }
        last = n;
        peak = std::max(peak, n);
    }
    std::printf("mcp acceptance scenario: saved %s, Emperor Sardaukar %d at start, %d waves landed (%d units), peak %d\n", stem.c_str(), start, waves,
                arrived, peak);
    CHECK(start == 0 && waves >= 2 && arrived >= 8);
}

}  // namespace

int main() {
    testProtocol();
    testIpRule();
    testLiveLink();
    testAcceptanceScenario();
    std::printf("mcp_test: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
