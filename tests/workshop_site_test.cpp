// The game against the real website code on this computer (docs/workshop.md "Tests against the website"). Not part of
// ctest: it needs a checkout of the website's branch and PHP. Usage:
//   workshop_site_test http://127.0.0.1:PORT "python3 tools/workshop_site/browser.py" FOLDER [USER_MAPS]
// FOLDER must be empty or new. USER_MAPS: a folder of saved user maps, only read: each playable one makes the round trip.
#include "editor/workshop_store.hpp"
#include "formats/deflate.hpp"
#include "platform/http_client.hpp"
#include "platform/workshop_client.hpp"
#include "workshop_fixture.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace d2k;
namespace ws = d2k::editor::workshop;
namespace wc = d2k::platform::workshop;
namespace fs = std::filesystem;
static int failures;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (false)

static wc::Reply finish(wc::Client& client) {
    wc::Reply out;
    while (!client.poll(out)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (!out.error.empty()) std::printf("    -> %s%s\n", *out.place.field ? (std::string(out.place.field) + ": ").c_str() : "", out.error.c_str());
    return out;
}

static std::string signIn(wc::Client& c, const std::string& browser, const std::string& user) {
    // The page in the game's language when the website has it, else in English.
    CHECK(c.signIn("OpenD2K on a test computer", "de") && finish(c).code.url == c.server() + "/de/workshop/link");
    CHECK(c.signIn("OpenD2K on a test computer", "zh-CN"));
    auto r = finish(c);
    CHECK(r.ok() && r.code.url == c.server() + "/workshop/link" && r.code.interval == 5 && r.code.expires == 900);
    CHECK(c.pollSignIn(r.code.device));
    CHECK(!finish(c).login);  // not yet
    CHECK(std::system((browser + " " + c.server() + " " + r.code.code + " " + user).c_str()) == 0);
    CHECK(c.pollSignIn(r.code.device));
    const auto done = finish(c);
    CHECK(done.login && wc::validKey(done.login->key));
    CHECK(c.pollSignIn(r.code.device) && finish(c).trouble == wc::Trouble::Expired);  // the key comes once
    return done.login ? done.login->key : std::string();
}

// Different in every cell, with two starts on rock: a map that is a copy of nothing.
static editor::ClassicFiles generated(bool mission, int side, std::uint32_t seed, const std::string& title) {
    auto f = editor::fixture::sample(mission, side);
    const auto next = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 16; };
    for (std::size_t i = 4; i < f.map.size(); i += 4) {
        const std::size_t cell = (i - 4) / 4, x = cell % std::size_t(side), y = cell / std::size_t(side);
        const auto near = [&](std::size_t cx, std::size_t cy) { return x + 1 >= cx && x <= cx + 1 && y + 1 >= cy && y <= cy + 1; };
        if (near(4, 5) || near(std::size_t(side) - 6, std::size_t(side) - 6)) continue;
        const auto tile = next() % 700;
        f.map[i] = std::uint8_t(tile);
        f.map[i + 1] = std::uint8_t(tile >> 8);
    }
    f.ini.replace(f.ini.find("Crosswind"), 9, title);
    f.mis[67400] = 77;  // junk the export must clear
    return f;
}

// The website takes ten uploads a minute from one address.
static void pause() {
    std::puts("  (a minute's pause)");
    std::this_thread::sleep_for(std::chrono::seconds(61));
}

struct Shop {
    wc::Client& c;
    ws::Store store;
    std::string data;

    std::string upload(const ws::Package& p, const std::string& key, wc::Reply* reply = nullptr) {
        std::printf("  upload \"%s\"\n", p.title.c_str());
        CHECK(c.publish(p, data, key, 1));
        auto r = finish(c);
        if (r.error.find("a lot at once") != std::string::npos) {
            pause();
            CHECK(c.publish(p, data, key, 1));
            r = finish(c);
        }
        if (reply) *reply = r;
        return r.id;
    }
    // Published, found, downloaded, installed, and the same as before in every byte the game plays.
    std::string roundTrip(const ws::Package& p, const std::string& key) {
        const auto id = upload(p, key);
        CHECK(wc::validItem(id));
        if (id.empty()) return {};
        CHECK(c.look(id, key));
        const auto seen = finish(c);
        CHECK(seen.ok() && seen.yours && seen.items.size() == 1);
        if (seen.items.empty()) return id;
        const auto& l = seen.items[0];
        ws::Bytes file;
        std::string error;
        CHECK(ws::encode(p, file, error));
        CHECK(l.id == ws::packageId(file) && l.bytes == file.size() && l.title == p.title && l.author == p.author && l.description == p.description);
        const auto mine = ws::describe(p, l.id, file.size());
        CHECK(l.kind == mine.kind && l.width == mine.width && l.height == mine.height && l.players == mine.players && l.count == mine.count);
        CHECK(l.terrain == mine.terrain && l.preview.cells == mine.preview.cells);  // the same picture from both programs
        CHECK(c.download(l, store));
        CHECK(finish(c).ok());
        ws::Package back;
        CHECK(store.open(l.id, back, error));
        CHECK(back.chapters.size() == p.chapters.size());
        for (int i = 0; i < int(back.chapters.size()); ++i) CHECK(store.ready(l.id, back, i, error));
        for (int i = 0; i < int(back.chapters.size()); ++i) {
            const auto a = ws::gameFiles(p, i), b = ws::gameFiles(back, i);
            CHECK(a.map == b.map && a.mis == b.mis && a.ini == b.ini && a.overlays == b.overlays);
        }
        return id;
    }
};

// The real transport of this platform against a server that only redirects (tools/workshop_site/redirect.py).
static int redirected(const std::string& server) {
    std::printf("Transport: %s\n", platform::http::backendName());
    std::atomic<bool> cancel{false};
    platform::http::Request req;
    req.url = server + "/api/workshop/v2/me";
    req.bearer = "d2k_" + std::string(64, 'e');
    req.wantErrorBody = true;
    auto r = platform::http::get(req, {}, cancel);
    CHECK(!r.ok && r.status == 302);
    const ws::Bytes body(100000, 7);
    r = platform::http::postBinary(req, body, {}, cancel);
    CHECK(!r.ok && (r.status == 302 || r.status == 0));
    req.bearer = "d2k_x\r\nX-More: 1";
    CHECK(!platform::http::get(req, {}, cancel).ok);
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "redirect") return redirected(argv[2]);
    if (argc < 4 || wc::serverAddress(argv[1]).empty() || !std::string(argv[1]).starts_with("http://127.0.0.1:")) {
        std::fprintf(stderr, "workshop_site_test http://127.0.0.1:PORT BROWSER FOLDER [USER_MAPS]\n");
        return 2;
    }
    const std::string browser = argv[2];
    const fs::path base = argv[3];
    fs::create_directories(base / "data/maps");
    wc::Client c(argv[1]);
    Shop shop{c, ws::Store((base / "maps").string()), (base / "data").string()};
    std::string err;

    std::puts("Without an account");
    CHECK(c.browse({}, "de"));
    auto r = finish(c);
    CHECK(r.ok() && r.terms.version == 1 && !r.terms.consent.empty() && r.terms.contact.find('@') != std::string::npos && r.terms.url == c.server() + "/de/workshop/terms");
    CHECK(c.account("", "nl"));
    r = finish(c);
    CHECK(r.ok() && !r.account && r.terms.url == c.server() + "/workshop/terms");
    CHECK(c.account("d2k_" + std::string(64, '0'), "en") && finish(c).trouble == wc::Trouble::SignIn);

    std::puts("Signing in");
    const auto run = std::to_string(std::chrono::system_clock::now().time_since_epoch().count() % 1000000);
    const auto paul = signIn(c, browser, "900" + run + "01"), lin = signIn(c, browser, "900" + run + "02");
    CHECK(!paul.empty() && !lin.empty() && paul != lin);
    if (paul.empty() || lin.empty()) return 1;
    CHECK(c.account(paul, "en"));
    r = finish(c);
    CHECK(r.account && r.account->name == "Tester 01" && r.account->level == "new" && !r.account->blocked && r.items.empty());

    std::puts("Round trips");
    const std::uint32_t seed = std::uint32_t(std::atoi(run.c_str()));
    ws::Package map, mission, campaign;
    CHECK(ws::fromEditor(generated(false, 40, seed, "Red \"basin\" / Южный ветер " + run), map, err));
    CHECK(ws::fromEditor(generated(true, 64, seed + 1, "Outpost " + run), mission, err));
    const auto mapId = shop.roundTrip(map, paul);
    shop.roundTrip(mission, paul);
    campaign = mission;
    campaign.kind = ws::Kind::Campaign;
    campaign.title = "Campaign 沙漠 " + run;
    for (int i = 0; i < 3; ++i) {
        ws::Package next;
        // The last one is as large as maps get. This noise shrinks badly: 1024 x 1024 cells are 4 MB.
        CHECK(ws::fromEditor(generated(true, i == 2 ? 1024 : 90 + i, seed + 5 + std::uint32_t(i), "Part"), next, err));
        CHECK(ws::append(campaign, next.chapters[0]));
    }
    campaign.chapters[0].next = {1, 2};
    campaign.cover = 3;
    const auto campaignId = shop.roundTrip(campaign, paul);
    CHECK(shop.upload(map, paul) == mapId);  // sent twice: the same item

    std::puts("Search, votes, reports");
    wc::Query q;
    q.search = "ЮЖНЫЙ ветер " + run;
    CHECK(c.browse(q));
    r = finish(c);
    CHECK(r.items.size() == 1 && r.items[0].item == mapId && r.items[0].uploader == "Tester 01");
    CHECK(c.vote(mapId, 5, paul) && !finish(c).ok());  // not the own work
    CHECK(c.vote(mapId, 4, lin) && finish(c).ok());
    CHECK(c.look(mapId, lin));
    r = finish(c);
    CHECK(r.stars == 4 && !r.yours && r.items[0].votes == 1 && r.items[0].tenths == 40);
    CHECK(c.vote(mapId, 0, lin) && finish(c).ok() && c.look(mapId, lin) && finish(c).stars == 0);
    CHECK(c.report(mapId, "broken", "") && finish(c).ok() && c.report(mapId, "spam", lin) && finish(c).ok());

    std::puts("Refusals");
    CHECK(shop.upload(map, lin, &r).empty() && r.trouble == wc::Trouble::Refused);  // somebody else has this file here
    CHECK(c.publish(map, shop.data, lin, 99) && finish(c).trouble == wc::Trouble::Terms);
    CHECK(c.remove(mapId, lin) && !finish(c).ok());
    // What this game would never send. Same transport, same answers.
    const auto raw = [&](ws::Bytes bytes, const char* code) {
        platform::http::Request req;
        req.url = c.server() + "/api/workshop/v2/items?terms=1";
        req.bearer = lin;
        req.wantErrorBody = true;
        std::atomic<bool> cancel{false};
        auto a = platform::http::postBinary(req, bytes, {}, cancel);
        if (a.status == 429) {
            pause();
            a = platform::http::postBinary(req, bytes, {}, cancel);
        }
        std::printf("  %s: %d %s\n", code, a.status, a.errorBody.c_str());
        CHECK(!a.ok && a.errorBody == std::string("{\"error\":\"") + code + "\"}");
        // The game refuses the same file.
        ws::Package p;
        const auto id = ws::packageId(bytes);
        CHECK(!shop.store.install(bytes, id, err));
    };
    ws::Bytes good;
    CHECK(ws::fromEditor(generated(false, 48, seed + 40, "Hostile " + run), map, err) && ws::encode(map, good, err));
    auto bad = good;
    bad.back() ^= 1;
    raw(bad, "invalid");
    bad = good;
    bad.push_back(0);
    raw(bad, "invalid");
    bad = good;
    bad[15] = 0x7f;  // two gigabytes, it says
    raw(bad, "size");
    // The same sizes, but a stream that unpacks to more.
    auto bomb = map;
    auto all = ws::unpack(map.chapters[0]);
    all.map.insert(all.map.end(), all.mis.begin(), all.mis.end());
    all.map.resize(5 * ws::kMiB);
    bomb.chapters[0].packed = formats::packZlib(all.map);
    CHECK(ws::encode(bomb, bad, err));
    raw(bad, "invalid");
    // Honest content behind far too many empty deflate blocks.
    auto slow = map;
    ws::Bytes stream{0x78, 0x9c};
    for (int i = 0; i < 20000; ++i) stream.insert(stream.end(), {0, 0, 0, 0xff, 0xff});
    stream.insert(stream.end(), map.chapters[0].packed.begin() + 2, map.chapters[0].packed.end());
    slow.chapters[0].packed = stream;
    CHECK(ws::encode(slow, bad, err));
    raw(bad, "invalid");
    // Bytes in an area nobody reads.
    auto junk = map;
    all = ws::unpack(map.chapters[0]);
    all.mis[67400] = 1;
    all.map.insert(all.map.end(), all.mis.begin(), all.mis.end());
    junk.chapters[0].packed = formats::packZlib(all.map);
    CHECK(ws::encode(junk, bad, err));
    raw(bad, "unused");

    if (argc > 4) {
        std::puts("Saved user maps");
        int n = 0;
        for (const auto& pkg : editor::listPackages(argv[4])) {
            ws::Package p;
            ws::Place place;
            if (!pkg.playable) continue;
            if (!ws::fromEditor(editor::readPackage(pkg.dir, pkg.stem), p, err, &place)) {
                std::printf("  %s: %s %s (%d, %d)\n", pkg.stem.c_str(), place.field, err.c_str(), place.x, place.y);
                continue;
            }
            shop.roundTrip(p, paul);
            ++n;
        }
        std::printf("  %d maps\n", n);
    }

    std::puts("Own creations");
    CHECK(c.account(paul, "en"));
    r = finish(c);
    CHECK(r.items.size() >= 3 && r.account && r.account->uploads == int(r.items.size()) && r.account->bytes > 0);
    CHECK(c.remove(campaignId, paul) && finish(c).ok() && c.look(campaignId, "") && !finish(c).ok());

    std::puts("Signing out");
    CHECK(c.signOut(lin) && finish(c).ok());
    CHECK(c.account(lin, "en") && finish(c).trouble == wc::Trouble::SignIn);
    CHECK(c.account(paul, "en") && finish(c).account);
    std::printf("Workshop against the website: %d failures\n", failures);
    return failures ? 1 : 0;
}
