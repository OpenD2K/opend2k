// Test the asynchronous browser on every platform without opening a socket. The real HTTP backends
// have a separate end-to-end loopback check (docs/workshop.md).
#include "platform/workshop_client.hpp"
#include "platform/http_client.hpp"
#include "formats/map.hpp"
#include "formats/mis_image.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace d2k;
namespace ws = d2k::editor::workshop;
namespace wc = d2k::platform::workshop;
namespace fs = std::filesystem;
static int failures;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (false)

namespace {
struct Wire {
    std::string url, reply;
    ws::Bytes sent;
    int status = 200;
    bool wait = false;
};
Wire wire;
}

namespace d2k::platform::http {
static Response reply(const Request& req, const Callbacks& cb, const std::atomic<bool>& cancel) {
    wire.url = req.url;
    while (wire.wait && !cancel.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Response r;
    r.status = wire.status;
    r.cancelled = cancel.load();
    if (r.cancelled || r.status != 200) return r;
    if (cb.onStart && !cb.onStart(r.status, false, std::int64_t(wire.reply.size()))) return r;
    for (std::size_t p = 0; p < wire.reply.size(); p += 17)
        if (!cb.onData(wire.reply.data() + p, std::min<std::size_t>(17, wire.reply.size() - p))) return r;
    r.ok = true;
    return r;
}
Response get(const Request& req, const Callbacks& cb, const std::atomic<bool>& cancel) {
    return reply(req, cb, cancel);
}
Response postBinary(const Request& req, std::span<const std::uint8_t> body, const Callbacks& cb,
                    const std::atomic<bool>& cancel) {
    wire.sent.assign(body.begin(), body.end());
    return reply(req, cb, cancel);
}
}  // namespace d2k::platform::http

static wc::Reply finish(wc::Client& client) {
    wc::Reply out;
    for (int i = 0; i < 5000; ++i) {
        if (client.poll(out)) {
            CHECK(!client.pending());
            return out;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(false);
    std::abort();
}

int main() {
    const std::string id(64, 'b');
    wc::Client c;
    CHECK(wire.url.empty() && !c.pending());
    wc::Query q;
    q.search = "one & two?#\xC3\xA9";
    q.kind = "map";
    q.popular = true;
    q.page = 3;
    q.players = 2;
    q.terrain = "BLOXBGBS";
    auto page = [&](const std::string& code, const std::string& cells) {
        return "{\"more\":true,\"items\":[{\"id\":\"" + code + "\",\"title\":\"Windward\",\"author\":\"S\","
            "\"description\":\"A\\nB\",\"kind\":\"map\",\"terrain\":\"BLOXBGBS\",\"count\":1,\"players\":2,"
            "\"width\":96,\"height\":96,\"bytes\":119000,\"downloads\":11,\"palette\":1,\"votes\":7,\"tenths\":39,"
            "\"preview\":{\"width\":48,\"height\":48,\"cells\":\"" + cells + "\"}}]}";
    };
    const std::string cells(48 * 48, 's');
    wire.reply = page(id, cells);
    CHECK(c.browse(q) && c.pending() && !c.browse(q));
    auto a = finish(c);
    CHECK(a.ok() && a.items.size() == 1 && a.more && a.operation == wc::Operation::Browse);
    if (!a.items.empty()) {
        CHECK(a.items[0].id == id && a.items[0].description == "A\nB" && a.items[0].preview.cells == cells);
        CHECK(a.items[0].tenths == 39 && a.items[0].downloads == 11);
    }
    for (const char* s : {"q=one%20%26%20two%3F%23%C3%A9", "kind=map", "terrain=BLOXBGBS", "page=3", "sort=popular", "players=2"})
        CHECK(wire.url.find(s) != std::string::npos);
    for (const auto& bad : {page(id, "x"), page("../file", cells), page(id, std::string(cells.size(), '?')),
                            std::string("{\"items\":[]}"), std::string(1200000, 'x')}) {
        wire.reply = bad;
        CHECK(c.browse({}));
        auto b = finish(c);
        CHECK(!b.ok() && b.items.empty());
    }
    wire.status = 503;
    wire.reply.clear();
    CHECK(c.browse({}) && !finish(c).ok());
    wire = {};
    wire.wait = true;
    CHECK(c.browse({}));
    c.cancel();
    CHECK(finish(c).cancelled);
    wire = {};
    CHECK(!c.download("../x") && wire.url.empty());
    ws::Package story;
    story.kind = ws::Kind::Mission;
    story.title = "Evening";
    auto& ch = story.chapters.emplace_back();
    ch.texts[0].title = "Begin";
    ch.players = 1;
    formats::MapFile map;
    map.width = map.height = 32;
    map.cells.assign(1024, {48,0});
    ch.map = formats::writeMap(map);
    ch.mis = formats::MisImage::blank("BLOXBGBS", "TILEATR3").bytes();
    ws::Bytes bytes;
    std::string error;
    CHECK(ws::encode(story,bytes,error));
    const auto digest = ws::packageId(bytes);
    wire.reply.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    CHECK(c.download(id) && !finish(c).ok());
    CHECK(c.download(digest));
    const auto got = finish(c);
    CHECK(got.ok() && got.id == digest && got.bytes == bytes && wire.url.ends_with("/items/" + digest));
    wire = {};
    const auto base = fs::temp_directory_path() / ("workshop_client_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(base/"maps");
    CHECK(!c.publish(story, base.string(), false) && !c.pending());
    const auto ref = base / "maps/2PLAY1.MAP";
    std::ofstream(ref, std::ios::binary).write(reinterpret_cast<const char*>(ch.map.data()), std::streamsize(ch.map.size()));
    CHECK(c.publish(story, base.string(), true));
    CHECK(!finish(c).ok() && wire.sent.empty() && wire.url.empty());
    fs::remove(ref);
    wire.reply = "{\"id\":\"" + id + "\"}";
    CHECK(c.publish(story, base.string(), true) && !finish(c).ok());
    wire.reply = "{\"id\":\"" + digest + "\"}";
    CHECK(c.publish(story, base.string(), true));
    const auto result = finish(c);
    CHECK(result.ok() && result.id == digest && wire.sent == bytes && wire.url.ends_with("/items?declare=1"));
    fs::remove_all(base);
    std::printf("Workshop client: %d failures\n",failures);
    return failures ? 1 : 0;
}
