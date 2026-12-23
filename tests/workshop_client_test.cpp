// Test the asynchronous browser on every platform without opening a socket. The real HTTP backends
// have a separate end-to-end loopback check (docs/workshop.md).
#include "platform/workshop_client.hpp"
#include "platform/http_client.hpp"
#include "workshop_fixture.hpp"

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
// A transport that does not notice a cancel while it waits, as on Windows and Android.
std::atomic<int> deaf{0};
std::atomic<bool> release{false};
struct Wire {
    std::string url, reply, bearer, error;
    std::string fresh;  // answers GET /items/{id} although the file is missing
    ws::Bytes sent;
    int status = 200, calls = 0;
    bool wait = false, sendAll = false;
    std::string terms = R"({"version":3,"notice":"Made by players.","consent":"I made this.","url":"https://workshop.test/workshop/terms","contact":"contact@example.org"})";
};
Wire wire;
}

namespace d2k::platform::http {
static Response answer(const Request& req, const Callbacks& cb, const std::atomic<bool>& cancel, std::size_t body) {
    if (req.url.find("deaf") != std::string::npos) {
        ++deaf;
        if (body && cb.onSent) cb.onSent(body);
        while (!release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        Response r;
        r.cancelled = true;
        --deaf;
        return r;
    }
    ++wire.calls;
    wire.url = req.url;
    wire.bearer = req.bearer;
    if (body && wire.sendAll && cb.onSent) cb.onSent(body);
    while (wire.wait && !cancel.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Response r;
    r.status = wire.status;
    r.cancelled = cancel.load();
    if (r.cancelled) return r;
    const bool fresh = !wire.fresh.empty() && req.url.find("/file/") == std::string::npos;
    if (fresh) r.status = 200;
    if (r.status != 200) {
        if (req.wantErrorBody) r.errorBody = wire.error;
        return r;
    }
    const auto& text = req.url.find("/terms?") != std::string::npos ? wire.terms : fresh ? wire.fresh : wire.reply;
    if (cb.onStart && !cb.onStart(r.status, false, std::int64_t(text.size()))) return r;
    for (std::size_t p = 0; p < text.size(); p += 1009)
        if (!cb.onData(text.data() + p, std::min<std::size_t>(1009, text.size() - p))) return r;
    r.ok = true;
    return r;
}
Response get(const Request& req, const Callbacks& cb, const std::atomic<bool>& cancel) { return answer(req, cb, cancel, 0); }
Response postBinary(const Request& req, std::span<const std::uint8_t> body, const Callbacks& cb, const std::atomic<bool>& cancel) {
    wire.sent.assign(body.begin(), body.end());
    return answer(req, cb, cancel, body.size());
}
bool urlAllowed(const std::string& u) { return u.starts_with("https://") || u.starts_with("http://127.0.0.1") || u.starts_with("http://localhost") || u.starts_with("http://[::1]"); }
}  // namespace d2k::platform::http

static wc::Reply finish(wc::Client& client) {
    wc::Reply out;
    for (int i = 0; i < 20000; ++i) {
        if (client.poll(out)) {
            CHECK(!client.pending());
            return out;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(false);
    std::abort();
}
static std::string sent() { return {wire.sent.begin(), wire.sent.end()}; }

static const std::string kItem = "00112233445566ff", kFile(64, 'b'), kKey = "d2k_" + std::string(64, 'a');
static const std::string kBase = "https://workshop.test/api/workshop/v2";

static std::string entry(const std::string& item, const std::string& file, const std::string& cells, const std::string& more = {}) {
    return "{\"id\":\"" + item + "\",\"file\":\"" + file + "\",\"title\":\"Windward\",\"author\":\"\",\"uploader\":\"Paul\","
           "\"description\":\"A\\nB\",\"kind\":\"map\",\"terrain\":\"BLOXBGBS\",\"count\":1,\"players\":2,"
           "\"width\":96,\"height\":96,\"bytes\":119000,\"unpacked\":200000,\"downloads\":11,\"palette\":1,\"votes\":7,\"tenths\":39,"
           "\"submitted\":1,\"updated\":2," + more + "\"preview\":{\"width\":48,\"height\":48,\"cells\":\"" + cells + "\"}}";
}

static void testBrowse(wc::Client& c) {
    CHECK(wire.calls == 0 && !c.pending());
    wc::Query q;
    q.search = "one & two?#\xC3\xA9";
    q.kind = "map";
    q.popular = true;
    q.page = 3;
    q.players = 2;
    q.terrain = "BLOXBGBS";
    const std::string cells(48 * 48, 's');
    const auto page = [&](const std::string& item, const std::string& grid) { return "{\"more\":true,\"items\":[" + entry(item, kFile, grid) + "]}"; };
    wire.reply = page(kItem, cells);
    CHECK(c.browse(q, "de") && c.pending() && !c.browse(q));
    auto a = finish(c);
    CHECK(a.ok() && a.items.size() == 1 && a.more && a.operation == wc::Operation::Browse && wire.calls == 2);
    CHECK(a.terms.version == 3 && a.terms.consent == "I made this." && a.terms.contact == "contact@example.org");
    if (!a.items.empty()) {
        const auto& l = a.items[0];
        CHECK(l.id == kFile && l.item == kItem && l.uploader == "Paul" && l.description == "A\nB" && l.preview.cells == cells);
        CHECK(l.tenths == 39 && l.downloads == 11 && !l.hidden);
    }
    CHECK(wire.url.starts_with(kBase + "/?") && wire.bearer.empty());
    for (const char* s : {"q=one%20%26%20two%3F%23%C3%A9", "kind=map", "terrain=BLOXBGBS", "page=3", "sort=popular", "players=2"})
        CHECK(wire.url.find(s) != std::string::npos);
    q.search.clear();
    for (int i = 0; i < 100; ++i) q.search += "я";
    CHECK(c.browse(q) && finish(c).ok() && wire.url.size() > 480 && wire.url.size() < 600);  // 80 of them
    for (const auto& bad : {page(kItem, "x"), page("../file", cells), page(kItem, std::string(cells.size(), '?')), page(kFile, cells),
                            std::string("{\"items\":[]}"), std::string("<html>"), std::string(2400000, 'x')}) {
        wire.reply = bad;
        CHECK(c.browse({}));
        const auto b = finish(c);
        CHECK(!b.ok() && b.items.empty() && b.trouble == wc::Trouble::Unreachable);
    }
    // Links in the terms lead to this website only, whatever the answer says.
    wire.terms = R"({"version":3,"notice":"n","consent":"c","url":"https://workshop.test.evil.example/x","contact":"a@b@c"})";
    wire.reply = "{\"items\":[],\"more\":false}";
    CHECK(c.browse({}, "en"));
    a = finish(c);
    CHECK(a.ok() && a.terms.url == "https://workshop.test/workshop/terms" && a.terms.contact.empty());
}

static void testErrors(wc::Client& c) {
    using wc::Trouble;
    const auto with = [&](int status, const std::string& body) {
        wire = {};
        wire.status = status;
        wire.error = body;
        CHECK(c.browse({}));
        return finish(c);
    };
    CHECK(with(503, R"({"error":"offline"})").trouble == Trouble::Closed);
    CHECK(with(404, "<html>Not found</html>").trouble == Trouble::Closed);  // a website without the workshop
    CHECK(with(404, R"({"error":"missing"})").trouble == Trouble::Refused);
    CHECK(with(401, R"({"error":"signin"})").trouble == Trouble::SignIn);
    CHECK(with(409, R"({"error":"terms"})").trouble == Trouble::Terms);
    CHECK(with(0, "").trouble == Trouble::Unreachable && with(502, "Bad gateway").trouble == Trouble::Unreachable);
    // An unknown code or text of the server is never shown.
    const auto other = with(422, R"({"error":"rm -rf"})");
    CHECK(other.trouble == Trouble::Refused && other.error.find("rm") == std::string::npos && !other.error.empty());
    for (const char* code : {"signin", "blocked", "own", "browser", "origin", "form", "missing", "expired", "removed", "exists", "quota", "hidden", "terms", "length",
                             "size", "type", "invalid", "long", "version", "unused", "start", "text", "link", "copy", "copy-script", "kind", "code", "sign-in",
                             "wait", "day", "offline", "full", "busy", "storage", "setup", "index", "discord"}) {
        const auto r = with(422, std::string("{\"error\":\"") + code + "\"}");
        CHECK(!r.ok() && r.error.size() > 15 && r.trouble != Trouble::Unreachable && r.trouble != Trouble::None);
    }
    wire = {};
    wire.wait = true;
    CHECK(c.browse({}));
    c.cancel();
    CHECK(finish(c).cancelled);
}

static void testFiles(wc::Client& c, const fs::path& base) {
    wire = {};
    const ws::Store store((base / "maps").string());
    ws::Listing l;
    l.id = "../x";
    l.item = kItem;
    l.bytes = ws::kMaxPackage;
    CHECK(!c.download(l, store) && wire.calls == 0);
    const auto story = editor::fixture::make(true);
    ws::Bytes bytes;
    std::string error;
    CHECK(ws::encode(story, bytes, error));
    const auto digest = ws::packageId(bytes);
    wire.reply.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    l.id = kFile;
    CHECK(c.download(l, store) && !finish(c).ok() && store.entries().empty());  // another file than listed
    l.id = digest;
    l.bytes = bytes.size() - 1;
    CHECK(c.download(l, store) && !finish(c).ok() && store.entries().empty());  // more than listed
    l.bytes = bytes.size();
    CHECK(c.download(l, store));
    auto got = finish(c);
    CHECK(got.ok() && got.id == digest && store.entries().size() == 1);
    CHECK(wire.url == kBase + "/items/" + kItem + "/file/" + digest && wire.bearer.empty());  // the storage never sees a key
    // The author replaced the file while the list was open: not "gone", the new listing comes back.
    wire.status = 404;
    wire.error = R"({"error":"missing"})";
    l.id = kFile;
    CHECK(c.download(l, store));
    got = finish(c);
    CHECK(got.trouble == wc::Trouble::Refused && got.items.empty());  // really gone
    wire.fresh = entry(kItem, digest, std::string(48 * 48, 's'));
    CHECK(c.download(l, store));
    got = finish(c);
    CHECK(got.trouble == wc::Trouble::Changed && got.items.size() == 1 && got.items[0].id == digest && wire.bearer.empty());
    wire = {};
    CHECK(c.import(bytes, store) && finish(c).ok());
    bytes.push_back(0);
    CHECK(c.import(bytes, store) && !finish(c).ok() && store.entries().size() == 1);
    bytes.pop_back();

    // Uploading.
    wire = {};
    fs::create_directories(base / "data/maps");
    const auto data = (base / "data").string();
    CHECK(!c.publish(story, data, "", 1) && !c.publish(story, data, kKey, 0));
    const auto map = ws::unpack(story.chapters[0]).map;
    const auto ref = base / "data/maps/2PLAY1.MAP";
    std::ofstream(ref, std::ios::binary).write(reinterpret_cast<const char*>(map.data()), std::streamsize(map.size()));
    CHECK(c.publish(story, data, kKey, 3));
    got = finish(c);
    CHECK(!got.ok() && got.place.chapter == 0 && wire.calls == 0);  // a copy never leaves the computer
    fs::remove(ref);
    wire.reply = "{\"id\":\"" + digest + "\"}";
    wire.sendAll = true;
    CHECK(c.publish(story, data, kKey, 3) && finish(c).trouble == wc::Trouble::Unsure);  // it arrived, the answer makes no sense
    wire.reply = "{\"id\":\"" + kItem + "\"}";
    CHECK(c.publish(story, data, kKey, 3));
    got = finish(c);
    CHECK(got.ok() && got.id == kItem && wire.sent == bytes && wire.url == kBase + "/items?terms=3" && wire.bearer == kKey);
    // The player ends it after the last byte: nobody knows, and the message says so.
    wire.wait = true;
    CHECK(c.publish(story, data, kKey, 3));
    while (c.sentPercent() < 100) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    c.cancel();
    got = finish(c);
    CHECK(!got.cancelled && got.trouble == wc::Trouble::Unsure);
    wire.sendAll = false;
    CHECK(c.publish(story, data, kKey, 3));
    c.cancel();
    CHECK(finish(c).cancelled);
    auto bad = story;
    bad.description = "See www.example.org";
    wire = {};
    CHECK(c.publish(bad, data, kKey, 3));
    got = finish(c);
    CHECK(got.trouble == wc::Trouble::Refused && std::string(got.place.field) == "Description" && wire.calls == 0);
}

static void testAccount(wc::Client& c, const fs::path& base) {
    wire = {};
    const std::string device(64, 'c');
    wire.reply = "{\"device\":\"" + device + "\",\"code\":\"BCDF-GHJK\",\"url\":\"https://workshop.test/workshop/link\",\"interval\":5,\"expires\":900}";
    CHECK(c.signIn("OpenD2K on a \"Mac\"", "zh-CN"));
    auto r = finish(c);
    CHECK(r.ok() && r.code.code == "BCDF-GHJK" && r.code.device == device && r.code.url == "https://workshop.test/workshop/link");
    // Outside CHECK: MSVC can't make text of a raw string with backslashes (#x).
    const std::string named = R"({"name":"OpenD2K on a \"Mac\"","lang":"zh-CN"})";
    CHECK(wire.url == kBase + "/devices" && sent() == named);
    // A sign-in page somewhere else is never opened or shown.
    wire.reply = "{\"device\":\"" + device + "\",\"code\":\"BCDF-GHJK\",\"url\":\"https://evil.example/link\",\"interval\":5,\"expires\":900}";
    CHECK(c.signIn("x", "en") && finish(c).code.url == "https://workshop.test/workshop/link");
    wire.reply = R"({"ready":false})";
    CHECK(c.pollSignIn(device));
    r = finish(c);
    CHECK(r.ok() && !r.login && sent().find(device) != std::string::npos);
    wire.reply = R"({"ready":true,"key":"d2k_short","name":"Paul"})";
    CHECK(c.pollSignIn(device) && !finish(c).login);
    wire.reply = "{\"ready\":true,\"key\":\"" + kKey + "\",\"name\":\"Paul\"}";
    CHECK(c.pollSignIn(device));
    r = finish(c);
    CHECK(r.login && r.login->key == kKey && r.login->name == "Paul");

    const std::string folder = base.string() + "/";
    const wc::KeyFile file(folder, "https://workshop.test");
    CHECK(!file.load() && file.save({kKey, "Paul"}) && file.load() && file.load()->key == kKey && file.load()->name == "Paul");
#ifndef _WIN32
    CHECK((fs::status(base / "workshop.key").permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none || !fs::exists(base / "workshop.key"));
#endif
    CHECK(!wc::KeyFile(folder, "https://other.test").load());  // it belongs to one address
    CHECK(!file.save({"d2k_x\nserver=y", ""}) && file.load());
    file.forget("d2k_" + std::string(64, 'b'));  // an old key was refused: the newer one stays
    CHECK(file.load());
    file.forget(kKey);
    CHECK(!file.load() && !fs::exists(base / "workshop.key"));

    // Older creations, a page at a time.
    wire.reply = "{\"more\":true,\"keys\":[],\"items\":[" + entry(kItem, kFile, std::string(48 * 48, 's'), R"("state":"public",)") + "]}";
    CHECK(!c.mine(0, kKey) && !c.mine(9, ""));
    CHECK(c.mine(9, kKey));
    r = finish(c);
    CHECK(r.ok() && r.more && r.items.size() == 1 && wire.url == kBase + "/me/items?page=9" && wire.bearer == kKey);

    wire.reply = "{\"ok\":true}";
    CHECK(!c.vote(kItem, 6, kKey) && !c.vote(kItem, 4, "") && !c.vote("../me", 4, kKey));
    CHECK(c.vote(kItem, 4, kKey) && finish(c).ok() && wire.url == kBase + "/items/" + kItem + "/vote" && sent() == R"({"stars":4})" && wire.bearer == kKey);
    CHECK(c.report(kItem, "spam", "") && finish(c).ok() && sent() == R"({"reason":"spam"})" && wire.bearer.empty());
    CHECK(c.remove(kItem, kKey) && finish(c).ok() && wire.url.ends_with("/delete"));
    CHECK(c.signOut(kKey) && finish(c).ok() && wire.url.ends_with("/me/sign-out") && wire.bearer == kKey);
    wire.reply = entry(kItem, kFile, std::string(48 * 48, 's'), R"("yours":true,"stars":0,"state":"hidden",)");
    CHECK(c.look(kItem, kKey));
    r = finish(c);
    CHECK(r.ok() && r.yours && r.items.size() == 1 && r.items[0].hidden);
}

static void testDeaf(const fs::path& base) {
    const auto start = std::chrono::steady_clock::now();
    const auto story = editor::fixture::make(true);
    fs::create_directories(base / "deaf/maps");
    {
        wc::Client c("https://deaf.test");
        CHECK(c.browse({}));
        while (deaf.load() < 1) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        c.cancel();
        wc::Reply r;
        CHECK(c.poll(r) && r.cancelled && r.operation == wc::Operation::Browse && !c.pending());
        CHECK(c.signOut(kKey));  // the next job does not wait for the one given up
        c.cancel();
        CHECK(c.poll(r) && r.cancelled && r.operation == wc::Operation::SignOut && r.key == kKey);
        CHECK(c.publish(story, (base / "deaf").string(), kKey, 1));
        while (c.sentPercent() < 100) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        c.cancel();
        CHECK(c.poll(r) && !r.cancelled && r.trouble == wc::Trouble::Unsure);
        CHECK(c.look(kItem, kKey));  // and closing the page with a job on its way
    }
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(3));
    release.store(true);
    while (deaf.load() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

static void testAddress() {
    CHECK(wc::serverAddress("") == "https://opend2k.com");
    for (const char* s : {"https://test.example", "https://test.example:8443", "http://127.0.0.1:8000", "http://localhost", "http://[::1]:80"}) CHECK(wc::serverAddress(s) == s);
    CHECK(wc::serverAddress("HTTPS://Test.Example/") == "https://test.example");
    for (const char* s : {"http://opend2k.com", "opend2k.com", "ftp://x", "https://", "https://a/b", "https://a?b", "https://a#b", "https://u@a", "https://a:b", "https://a:0",
                          "https://a:70000", "https://a b", "https://a\r\nX: y", "file:///x", "https://a:"}) CHECK(wc::serverAddress(s).empty());
}

int main() {
    const auto base = fs::temp_directory_path() / ("workshop_client_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(base);
    wc::Client c("https://workshop.test");
    testBrowse(c);
    testErrors(c);
    testFiles(c, base);
    testAccount(c, base);
    testAddress();
    testDeaf(base);
    wire = {};
    wc::Client nowhere(wc::serverAddress("http://example.org"));
    CHECK(nowhere.browse({}) && finish(nowhere).trouble == wc::Trouble::Unreachable && wire.calls == 0);
    std::error_code ec;
    fs::remove_all(base, ec);
    std::printf("Workshop client: %d failures\n", failures);
    return failures ? 1 : 0;
}
