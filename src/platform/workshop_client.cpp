#include "platform/workshop_client.hpp"

#include "editor/workshop_text.hpp"
#include "formats/json.hpp"
#include "mapgen/mapgen.hpp"
#include "platform/http_client.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>

namespace d2k::platform::workshop {
namespace {

namespace ws = d2k::editor::workshop;
namespace json = d2k::formats::json;
using json::Value;

constexpr auto kPath = "/api/workshop/v2";
constexpr auto kUnreachable = "The workshop can’t be reached right now. Local games and editor projects still work.";
constexpr auto kUnsure = "Your file was already sent and may be published in a moment. Look under My workshop; you can delete it there.";

// Every code of the API. The texts are the website's (lang/*/workshop.php "errors") where they fit the game.
struct Known {
    const char *code, *text;
    Trouble trouble = Trouble::Refused;
};
constexpr const char* kMissing = "This creation is no longer there.";
constexpr const char* kOther = "That did not work. Please try again.";
constexpr const char* kLater = "The workshop has a problem at the moment. Please try again later.";
constexpr Known kErrors[] = {
    {"offline", "The online workshop is closed at the moment. Your library, the campaign editor, import and export work as always.", Trouble::Closed},
    {"signin", "Please sign in again.", Trouble::SignIn},
    {"terms", "The terms for uploads have changed. Please read them again.", Trouble::Terms},
    {"expired", "This code is too old. Please get a new one.", Trouble::Expired},
    {"blocked", "This account can’t upload or rate."},
    {"own", "You can’t rate your own creation."},
    {"missing", kMissing},
    {"removed", "A moderator removed this creation, or one that is nearly the same."},
    {"exists", "This very file is already in the workshop."},
    {"quota", "There is not enough space left in your account. Delete something first."},
    {"hidden", "This creation is hidden until a moderator has looked at it."},
    {"size", "This file is too large."},
    {"invalid", "This file is damaged or was not made by the OpenD2K editor. Export it again."},
    {"long", "A text is too long. Please shorten it."},
    {"version", "This file is from an older OpenD2K. Export it again with the current version."},
    {"unused", "A mission in this file has data in unused areas. Export it again with the current editor."},
    {"start", "A start position has no room for a base, or the map has too few or more than eight of them."},
    {"text", "A text has characters that can’t be seen, or the title is empty."},
    {"link", "Please leave web addresses out of the title, author and description."},
    {"copy", "A map in this file is more than 95% the same as an original map. Change it more before you share it."},
    {"copy-script", "A mission in this file has the script of an original mission. Please share only your own missions."},
    {"kind", "A new version must be of the same kind: map, mission or campaign."},
    {"wait", "That was a lot at once. Please wait a little and try again."},
    {"day", "You have reached today’s limit for uploads. Please come back tomorrow."},
    {"full", "The workshop takes no uploads at the moment. The moderators know about it."},
    {"busy", "Many uploads are being checked right now. Please try again in a minute."},
    {"discord", "Discord does not answer at the moment. Please try again later."},
    {"storage", kLater}, {"setup", kLater}, {"index", kLater},
    // Only the website's own page can cause these.
    {"browser", kOther}, {"origin", kOther}, {"form", kOther}, {"length", kOther}, {"type", kOther}, {"code", kOther}, {"sign-in", kOther},
};

// An answer that does not make sense.
struct BadReply : std::runtime_error {
    BadReply() : std::runtime_error("reply") {}
};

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
    if (!valid) throw BadReply();
}

const Value& get(const Value& o, const char* key, Value::Kind kind) {
    const auto* v = json::field(o, key);
    check(v && v->kind == kind);
    return *v;
}

std::int64_t big(const Value& o, const char* key) {
    const double n = get(o, key, Value::Number).num;
    check(n >= 0 && n <= 9e15 && std::floor(n) == n);
    return std::int64_t(n);
}

int number(const Value& o, const char* key, int lo = 0, int hi = std::numeric_limits<int>::max()) {
    const auto n = big(o, key);
    check(n >= lo && n <= hi);
    return int(n);
}

// Shown as plain text only. The website has checked it already.
std::string words(const Value& o, const char* key, std::size_t limit, bool lines = false) {
    const auto& s = get(o, key, Value::String).str;
    check(ws::plainText(s, limit, lines));
    return s;
}

ws::Listing listing(const Value& o) {
    ws::Listing l;
    l.item = json::str(o, "id");
    l.id = json::str(o, "file");
    check(validItem(l.item) && ws::validId(l.id) && ws::parseKind(json::str(o, "kind"), l.kind));
    l.title = words(o, "title", ws::kTitleBytes);
    l.author = words(o, "author", ws::kAuthorBytes);
    l.uploader = words(o, "uploader", 400);
    l.description = words(o, "description", ws::kProseBytes, true);
    check(!l.title.empty());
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
    l.hidden = json::str(o, "state") == "hidden";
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

std::vector<ws::Listing> listings(const Value& o, std::size_t most) {
    std::vector<ws::Listing> out;
    const auto& entries = get(o, "items", Value::Array).arr;
    check(entries.size() <= most);
    std::set<std::string> ids;
    for (const auto& x : entries) check(ids.insert(out.emplace_back(listing(x)).item).second);
    return out;
}

void fail(Reply& r, const char* text, Trouble trouble) {
    r.error = text;
    r.trouble = trouble;
}

// The code of an error answer becomes our own text. Nothing the server wrote reaches the player.
void explain(Reply& r, const http::Response& a) {
    Value o;
    std::string detail, code;
    if (json::parse(a.errorBody, o, detail)) code = json::str(o, "error");
    for (const auto& k : kErrors)
        if (code == k.code) return fail(r, k.text, k.trouble);
    if (!code.empty()) return fail(r, kOther, Trouble::Refused);  // from a later version
    // A website without this API at all: as good as switched off.
    if (a.status == 404) return fail(r, kErrors[0].text, Trouble::Closed);
    fail(r, a.status == 429 ? "That was a lot at once. Please wait a little and try again." : kUnreachable, a.status == 429 ? Trouble::Refused : Trouble::Unreachable);
}

struct Call {
    std::string path;
    std::string key;
    std::span<const std::uint8_t> body;
    std::size_t limit = 64 * 1024;
    int stall = 18;
    std::function<void(std::size_t)> onSent;
};

bool exchange(Reply& r, const std::string& server, const Call& call, const std::atomic<bool>& cancel) {
    r.bytes.clear();
    if (server.empty()) {
        fail(r, kUnreachable, Trouble::Unreachable);
        return false;
    }
    http::Request req;
    req.url = server + kPath + call.path;
    req.bearer = call.key;
    req.wantErrorBody = true;
    req.connectTimeoutSec = 8;
    req.stallTimeoutSec = call.stall;
    http::Callbacks cb;
    cb.onSent = call.onSent;
    cb.onStart = [&](int code, bool partial, std::int64_t n) {
        return code == 200 && !partial && (n < 0 || std::uint64_t(n) <= call.limit);
    };
    cb.onData = [&](const void* data, std::size_t size) {
        if (size > call.limit - r.bytes.size()) return false;
        const auto* b = static_cast<const std::uint8_t*>(data);
        if (size) r.bytes.insert(r.bytes.end(), b, b + size);
        return true;
    };
    r.cancelled = cancel.load();
    if (r.cancelled) return false;
    const auto result = call.body.empty() ? http::get(req, cb, cancel) : http::postBinary(req, call.body, cb, cancel);
    if (result.ok && result.status == 200) return true;
    r.cancelled = result.cancelled || cancel.load();
    if (r.cancelled) return false;
    explain(r, result);
    return false;
}

Value answer(Reply& r) {
    Value o;
    std::string detail;
    check(json::parse(std::string(r.bytes.begin(), r.bytes.end()), o, detail) && o.kind == Value::Object);
    r.bytes = {};
    return o;
}

ws::Bytes bodyOf(const std::string& text) { return {text.begin(), text.end()}; }

bool readTerms(Reply& r, const std::string& server, const std::string& language, const std::atomic<bool>& cancel) {
    if (!exchange(r, server, {.path = "/terms?lang=" + escape(language)}, cancel)) return false;
    const auto o = answer(r);
    Terms t;
    t.version = number(o, "version", 1);
    t.notice = words(o, "notice", 4096);
    t.consent = words(o, "consent", 4096);
    check(!t.consent.empty() && !t.notice.empty());
    // Only this website's own page, and an address that can't be anything but an address.
    if (const auto url = json::str(o, "url"); url.starts_with(server + "/") && url.size() < 300 &&
        url.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~/:[]") == std::string::npos) t.url = url;
    else t.url = server + "/workshop/terms";
    if (const auto mail = json::str(o, "contact"); mail.size() < 100 && std::count(mail.begin(), mail.end(), '@') == 1 &&
        mail.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._+@") == std::string::npos) t.contact = mail;
    r.terms = std::move(t);
    return true;
}

}  // namespace

bool validItem(std::string_view id) {
    return id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

Client::~Client() {
    cancel();
    // Most jobs end at once. The others are left to themselves, a window must not wait for them.
    for (int i = 0; i < 20 && job_ && !job_->done.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void Client::cancel() {
    if (job_) job_->cancel.store(true);
}

int Client::sentPercent() const {
    const auto total = job_ ? job_->total.load() : 0;
    return total ? int(std::min(job_->sent.load(), total) * 100 / total) : 0;
}

bool Client::begin(Operation op, std::string key, std::function<void(Job&, Reply&)> fn) {
    if (pending()) return false;
    auto job = std::make_shared<Job>();
    job->server = server_;
    job->reply.operation = op;
    job->reply.key = std::move(key);
    try {
        std::thread([job, fn = std::move(fn)] {
            try {
                fn(*job, job->reply);
            } catch (...) {
                fail(job->reply, kUnreachable, Trouble::Unreachable);
            }
            job->done.store(true);
        }).detach();
    } catch (const std::exception&) {
        return false;
    }
    job_ = std::move(job);
    return true;
}

bool Client::poll(Reply& result) {
    if (!job_) return false;
    const bool done = job_->done.load(), cancelled = job_->cancel.load();
    if (!done && !cancelled) return false;
    const auto job = std::exchange(job_, nullptr);
    Reply r;
    if (done) {
        r = std::move(job->reply);
    } else {
        // Given up: its reply still belongs to the worker. These two never change.
        r.operation = job->reply.operation;
        r.key = job->reply.key;
        r.cancelled = true;
    }
    // A job that was done before it saw the cancel counts: the website can't take it back either.
    if (cancelled && !r.error.empty()) r.cancelled = true;
    if (r.cancelled) r.error.clear();
    const auto total = job->total.load();
    if (r.operation == Operation::Publish && r.id.empty() && total && job->sent.load() >= total &&
        (r.cancelled || r.trouble == Trouble::Unreachable)) {
        r.cancelled = false;
        fail(r, kUnsure, Trouble::Unsure);
    }
    if (!r.ok()) {
        if (r.trouble != Trouble::Changed) r.items.clear();
        r.more = false;
    }
    r.bytes = {};
    result = std::move(r);
    return true;
}

bool Client::browse(Query query, std::string language) {
    return begin(Operation::Browse, {}, [q = std::move(query), lang = std::move(language)](Job& job, Reply& r) {
        if (!lang.empty() && !readTerms(r, job.server, lang, job.cancel)) return;
        std::string path = "/?page=" + std::to_string(std::clamp(q.page, 1, 99999)) + "&sort=" + (q.popular ? "popular" : "newest");
        if (!q.kind.empty()) path += "&kind=" + escape(q.kind);
        // At most 80 characters, the website asks.
        std::size_t end = 0;
        for (int n = 0; end < q.search.size() && n < 80; ++n)
            do ++end; while (end < q.search.size() && (q.search[end] & 0xc0) == 0x80);
        if (end) path += "&q=" + escape(q.search.substr(0, end));
        if (!q.terrain.empty()) path += "&terrain=" + escape(q.terrain);
        if (q.players) path += "&players=" + std::to_string(q.players);
        if (!exchange(r, job.server, {.path = path, .limit = 1024 * 1024}, job.cancel)) return;
        const auto o = answer(r);
        r.more = get(o, "more", Value::Bool).b;
        r.items = listings(o, 12);
    });
}

bool Client::account(std::string key, std::string language) {
    return begin(Operation::Account, std::move(key), [lang = std::move(language)](Job& job, Reply& r) {
        if (!readTerms(r, job.server, lang, job.cancel) || r.key.empty()) return;
        if (!exchange(r, job.server, {.path = "/me", .key = r.key}, job.cancel)) return;
        const auto o = answer(r);
        const auto& a = get(o, "account", Value::Object);
        const auto& use = get(a, "use", Value::Object);
        Account me;
        me.name = words(a, "name", 400);
        me.blocked = get(a, "blocked", Value::Bool).b;
        me.level = json::str(use, "level");
        me.uploads = number(use, "uploads");
        me.uploadsMax = number(use, "uploadsMax");
        me.bytes = big(use, "bytes");
        me.bytesMax = big(use, "bytesMax");
        // The newest 400 at once. The page reads older ones by and by, see mine().
        if (!exchange(r, job.server, {.path = "/me/items", .key = r.key, .limit = 16 * 1024 * 1024}, job.cancel)) return;
        const auto own = answer(r);
        r.more = get(own, "more", Value::Bool).b;
        r.items = listings(own, 5000);
        r.account = std::move(me);
    });
}

bool Client::mine(int page, std::string key) {
    if (page < 1 || page > 99999 || key.empty()) return false;
    return begin(Operation::Mine, std::move(key), [page](Job& job, Reply& r) {
        if (!exchange(r, job.server, {.path = "/me/items?page=" + std::to_string(page), .key = r.key, .limit = 4 * 1024 * 1024}, job.cancel)) return;
        const auto o = answer(r);
        r.more = get(o, "more", Value::Bool).b;
        r.items = listings(o, kMinePage);
    });
}

bool Client::download(ws::Listing item, ws::Store store) {
    if (!ws::validId(item.id) || !validItem(item.item)) return false;
    return begin(Operation::Download, {}, [l = std::move(item), store = std::move(store)](Job& job, Reply& r) {
        r.id = l.id;
        // Without the key: public items need none, and the answer may lead to the storage service.
        if (exchange(r, job.server, {.path = "/items/" + l.item + "/file/" + l.id, .limit = l.bytes}, job.cancel)) {
            store.install(r.bytes, l.id, r.error);
            return;
        }
        if (r.error != kMissing) return;
        // The file has gone. Has the creation, or is there a new version of it?
        Reply now;
        if (!exchange(now, job.server, {.path = "/items/" + l.item}, job.cancel)) return;
        auto fresh = listing(answer(now));
        if (fresh.id == l.id || fresh.item != l.item) return;
        r.items.push_back(std::move(fresh));
        fail(r, "This creation has a new version. The list shows it now: please choose again.", Trouble::Changed);
    });
}

bool Client::import(ws::Bytes file, ws::Store store) {
    return begin(Operation::Import, {}, [bytes = std::move(file), store = std::move(store)](Job&, Reply& r) {
        r.id = ws::packageId(bytes);
        store.install(bytes, r.id, r.error);
    });
}

bool Client::publish(ws::Package package, std::string dataDir, std::string key, int terms) {
    if (key.empty() || terms < 1) return false;
    return begin(Operation::Publish, std::move(key), [p = std::move(package), data = std::move(dataDir), terms](Job& job, Reply& r) {
        ws::Bytes payload;
        ws::Package again;
        r.trouble = Trouble::Refused;
        // The same checks as for a file from somebody else: also for one that a test version made.
        if (!ws::encode(p, payload, r.error, &r.place) || !ws::decode(payload, again, r.error) || !ws::canShare(p, data, r.error, &r.place)) return;
        r.trouble = Trouble::None;
        job.total.store(payload.size());
        if (!exchange(r, job.server, {.path = "/items?terms=" + std::to_string(terms), .key = r.key, .body = payload, .stall = 180,
                                   .onSent = [&job](std::size_t n) { job.sent.store(n); }}, job.cancel)) return;
        auto id = json::str(answer(r), "id");
        check(validItem(id));
        r.id = std::move(id);
    });
}

bool Client::look(std::string item, std::string key) {
    if (!validItem(item)) return false;
    return begin(Operation::Look, std::move(key), [item = std::move(item)](Job& job, Reply& r) {
        r.id = item;
        if (!exchange(r, job.server, {.path = "/items/" + item, .key = r.key}, job.cancel)) return;
        const auto o = answer(r);
        r.items.push_back(listing(o));
        if (r.key.empty()) return;
        r.yours = get(o, "yours", Value::Bool).b;
        r.stars = number(o, "stars", 0, 5);
    });
}

bool Client::vote(std::string item, int stars, std::string key) {
    if (!validItem(item) || stars < 0 || stars > 5 || key.empty()) return false;
    return begin(Operation::Vote, std::move(key), [item = std::move(item), stars](Job& job, Reply& r) {
        r.id = item;
        r.stars = stars;
        const auto body = bodyOf("{\"stars\":" + std::to_string(stars) + "}");
        exchange(r, job.server, {.path = "/items/" + item + "/vote", .key = r.key, .body = body}, job.cancel);
    });
}

bool Client::report(std::string item, std::string reason, std::string key) {
    if (!validItem(item)) return false;
    return begin(Operation::Report, std::move(key), [item = std::move(item), reason = std::move(reason)](Job& job, Reply& r) {
        r.id = item;
        const auto body = bodyOf("{\"reason\":" + json::quote(reason) + "}");
        exchange(r, job.server, {.path = "/items/" + item + "/report", .key = r.key, .body = body}, job.cancel);
    });
}

bool Client::remove(std::string item, std::string key) {
    if (!validItem(item) || key.empty()) return false;
    return begin(Operation::Delete, std::move(key), [item = std::move(item)](Job& job, Reply& r) {
        r.id = item;
        const auto body = bodyOf("{}");
        exchange(r, job.server, {.path = "/items/" + item + "/delete", .key = r.key, .body = body}, job.cancel);
    });
}

bool Client::signIn(std::string device, std::string language) {
    return begin(Operation::SignIn, {}, [device = std::move(device), lang = std::move(language)](Job& job, Reply& r) {
        const auto body = bodyOf("{\"name\":" + json::quote(device) + ",\"lang\":" + json::quote(lang) + "}");
        if (!exchange(r, job.server, {.path = "/devices", .body = body}, job.cancel)) return;
        const auto o = answer(r);
        auto& c = r.code;
        c.device = json::str(o, "device");
        c.code = json::str(o, "code");
        check(ws::validId(c.device) && c.code.size() == 9 && c.code[4] == '-' &&
              c.code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == std::string::npos);
        // The page of the website this key will belong to, and no other.
        const auto url = json::str(o, "url");
        c.url = job.server + "/workshop/link";
        if (url.starts_with(job.server + "/") && url.size() < 100 &&
            url.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~/:[]") == std::string::npos) c.url = url;
        c.interval = number(o, "interval", 1, 60);
        c.expires = number(o, "expires", 30, 3600);
    });
}

bool Client::pollSignIn(std::string device) {
    return begin(Operation::Poll, {}, [device = std::move(device)](Job& job, Reply& r) {
        const auto body = bodyOf("{\"device\":" + json::quote(device) + "}");
        if (!exchange(r, job.server, {.path = "/devices/poll", .body = body}, job.cancel)) return;
        const auto o = answer(r);
        if (!get(o, "ready", Value::Bool).b) return;
        Login l{json::str(o, "key"), words(o, "name", 400)};
        check(validKey(l.key));
        r.login = std::move(l);
    });
}

bool Client::signOut(std::string key) {
    if (key.empty()) return false;
    return begin(Operation::SignOut, std::move(key), [](Job& job, Reply& r) {
        const auto body = bodyOf("{}");
        exchange(r, job.server, {.path = "/me/sign-out", .key = r.key, .body = body}, job.cancel);
    });
}

}  // namespace d2k::platform::workshop
