#include "platform/workshop_client.hpp"

#include "formats/json.hpp"
#include "mapgen/mapgen.hpp"
#include "platform/http_client.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace d2k::platform::workshop {
namespace {

namespace ws = d2k::editor::workshop;
namespace json = d2k::formats::json;
using json::Value;

constexpr auto kBadReply = "Invalid workshop response.";
constexpr auto kOffline = "The workshop is unavailable. Try again later.";
constexpr auto kDeclined = "The workshop declined this package. Check for original maps.";

std::string api() {
    // Loopback only. No custom hosts, credentials, paths or query strings.
    if (const char* raw = std::getenv("D2K_WORKSHOP_TEST_PORT"); raw && *raw) {
        const std::string_view s(raw);
        int port = 0;
        const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), port);
        if (p != s.data() + s.size() || ec != std::errc{} || port <= 0 || port > 65535)
            throw std::runtime_error(kOffline);
        return "http://127.0.0.1:" + std::to_string(port) + "/api/workshop/v1";
    }
    return "https://opend2k.com/api/workshop/v1";
}

std::string escape(std::string_view text) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') out.push_back(char(c));
        else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

void check(bool valid) {
    if (!valid) throw std::runtime_error(kBadReply);
}

const Value& get(const Value& o, const char* key, Value::Kind kind) {
    const auto* v = json::field(o, key);
    check(v && v->kind == kind);
    return *v;
}

int number(const Value& o, const char* key, int lo = 0, int hi = std::numeric_limits<int>::max()) {
    const double n = get(o, key, Value::Number).num;
    check(n >= lo && n <= hi && std::floor(n) == n);
    return int(n);
}

ws::Listing listing(const Value& o) {
    ws::Listing l;
    l.id = json::str(o, "id");
    check(ws::validId(l.id) && ws::parseKind(json::str(o, "kind"), l.kind));
    l.title = get(o, "title", Value::String).str;
    l.author = get(o, "author", Value::String).str;
    l.description = get(o, "description", Value::String).str;
    check(!l.title.empty() && ws::validText(l.title, 160) && ws::validText(l.author, 120) &&
          ws::validText(l.description, 8192, true));
    l.terrain = json::str(o, "terrain");
    mapgen::Tileset t{};
    check(mapgen::tilesetByName(l.terrain, t) && mapgen::tilesetFile(t) == l.terrain);
    l.palette = number(o, "palette", 0, 3);
    l.count = number(o, "count", 1, l.kind == ws::Kind::Campaign ? ws::kMaxChapters : 1);
    l.width = number(o, "width", 16, 1024);
    l.height = number(o, "height", 16, 1024);
    l.players = l.kind == ws::Kind::Map ? number(o, "players", 2, 8) : number(o, "players", 1, 1);
    l.bytes = std::size_t(number(o, "bytes", 1, int(ws::kMaxPackage)));
    l.downloads = number(o, "downloads");
    l.votes = number(o, "votes");
    l.tenths = number(o, "tenths", 0, 50);
    const auto& p = get(o, "preview", Value::Object);
    auto& a = l.preview;
    a.width = number(p, "width", 1, 64);
    a.height = number(p, "height", 1, 64);
    const int step = (std::max(l.width, l.height) + 63) / 64;
    check(a.width == (l.width + step - 1) / step && a.height == (l.height + step - 1) / step);
    a.cells = json::str(p, "cells");
    check(a.cells.size() == std::size_t(a.width * a.height) && a.cells.find_first_not_of("sdrcpbx") == std::string::npos);
    return l;
}

// No server-supplied error text, filenames or URLs are passed on to the UI.
bool exchange(Reply& r, const std::string& path, const std::atomic<bool>& cancel, std::size_t limit,
              std::span<const std::uint8_t> upload = {}) {
    http::Request req;
    req.url = api() + path;
    req.connectTimeoutSec = 8;
    req.stallTimeoutSec = 18;
    http::Callbacks cb;
    cb.onStart = [limit](int code, bool partial, std::int64_t n) {
        return code == 200 && !partial && (n < 0 || std::uint64_t(n) <= limit);
    };
    cb.onData = [&](const void* data, std::size_t size) {
        if (size > limit - r.bytes.size()) return false;
        const auto* b = static_cast<const std::uint8_t*>(data);
        if (size) r.bytes.insert(r.bytes.end(), b, b + size);
        return true;
    };
    if (cancel.load()) return false;
    const auto result = upload.empty() ? http::get(req, cb, cancel) : http::postBinary(req, upload, cb, cancel);
    if (result.cancelled || cancel.load()) return false;
    if (result.ok && result.status == 200) return true;
    r.error = kOffline;
    if (result.status == 404 && r.operation == Operation::Download) r.error = "This item is no longer available.";
    if (result.status == 413) r.error = "The package is too large.";
    if (result.status == 409 || result.status == 422) r.error = kDeclined;
    if (result.status == 429) r.error = "Please wait a minute and try again.";
    if (result.status == 200) r.error = kBadReply;
    return false;
}

Value jsonReply(Reply& r) {
    Value o;
    std::string detail;
    check(json::parse(std::string(r.bytes.begin(), r.bytes.end()), o, detail));
    r.bytes = {};
    return o;
}

}  // namespace

Client::~Client() {
    cancel();
    if (worker_.joinable()) worker_.join();
}

void Client::cancel() { cancel_.store(true); }

bool Client::begin(Operation op, std::function<void(Reply&)> fn) {
    if (pending()) return false;
    cancel_.store(false);
    done_.store(false);
    reply_ = {};
    reply_.operation = op;
    try {
        worker_ = std::thread([this, job = std::move(fn)] {
            try {
                job(reply_);
            } catch (const std::runtime_error& ex) {
                reply_.error = std::string_view(ex.what()) == kBadReply ? kBadReply : kOffline;
            } catch (...) {
                reply_.error = kOffline;
            }
            done_.store(true);
        });
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool Client::poll(Reply& result) {
    if (!pending() || !done_.load()) return false;
    worker_.join();
    reply_.cancelled = cancel_.load();
    if (!reply_.ok()) {
        reply_.items.clear();
        reply_.bytes = {};
        reply_.more = false;
    }
    result = std::move(reply_);
    return true;
}

bool Client::browse(Query query) {
    return begin(Operation::Browse, [this, q = std::move(query)](Reply& r) {
        std::string path = "?page=" + std::to_string(std::clamp(q.page, 1, 999999)) + "&sort=" + (q.popular ? "popular" : "newest");
        if (!q.kind.empty()) path += "&kind=" + escape(q.kind);
        if (!q.search.empty()) path += "&q=" + escape(q.search);
        if (!q.terrain.empty()) path += "&terrain=" + escape(q.terrain);
        if (q.players) path += "&players=" + std::to_string(q.players);
        if (!exchange(r, path, cancel_, 512 * 1024)) return;
        const auto o = jsonReply(r);
        r.more = get(o, "more", Value::Bool).b;
        const auto& entries = get(o, "items", Value::Array).arr;
        check(entries.size() <= 12);
        std::set<std::string> ids;
        for (const auto& x : entries) check(ids.insert(r.items.emplace_back(listing(x)).id).second);
    });
}

bool Client::download(std::string id) {
    if (!ws::validId(id)) return false;
    return begin(Operation::Download, [this, key = std::move(id)](Reply& r) {
        r.id = key;
        if (exchange(r, "/items/" + key, cancel_, ws::kMaxPackage) && ws::packageId(r.bytes) != key)
            r.error = "The download did not match the listing.";
    });
}

bool Client::publish(ws::Package package, std::string dataDir, bool declared) {
    if (!declared) return false;
    return begin(Operation::Publish, [this, p = std::move(package), data = std::move(dataDir)](Reply& r) {
        ws::Bytes payload;
        if (!ws::encode(p, payload, r.error) || !ws::canShare(p, data, r.error)) return;
        if (!exchange(r, "/items?declare=1", cancel_, 8192, payload)) return;
        const auto o = jsonReply(r);
        r.id = json::str(o, "id");
        check(r.id == ws::packageId(payload));
    });
}

}  // namespace d2k::platform::workshop
