// Achievements are local records, independent of simulation, savegame and wire formats.
#include "platform/achievements.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

namespace {
using namespace d2k::platform::awards;

namespace fs = std::filesystem;
int failures = 0;
#define CHECK(test)                                                                                                                \
    do {                                                                                                                           \
        if (!(test)) {                                                                                                             \
            std::fprintf(stderr, "%d: %s\n", __LINE__, #test);                                                                     \
            ++failures;                                                                                                            \
        }                                                                                                                          \
    } while (false)

bool roundTrip(const Book& a) {
    Book b;
    return b.parse(a.serialize()) && a == b;
}
std::string temporaryId() {
    return std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
}

void catalogue() {
    std::set<std::string> keys, names;
    CHECK(kCount == 36);
    for (auto item : kList) {
        CHECK(*item.id && *item.title && *item.hint);
        CHECK(keys.insert(item.id).second && names.insert(item.title).second);
    }
    CHECK(profileFile({}, "John").empty());
    const fs::path home = "root";
    CHECK(profileFile(home, "../队长/\\~").parent_path() == home / "achievements");
    CHECK(profileFile(home, "Cmdr") != profileFile(home, "CMDR"));
    CHECK(profileFile(home, "") != profileFile(home, "default"));
    CHECK(profileFile(home, std::string(512, 'x')).filename().string().size() <= 101);
    CHECK(profileFile(home, std::string(513, 'x')).empty());
    CHECK(validDate("2024-02-29"));
    for (const char* bad : {"", "x", "2026-01-", "2026-13-02", "2025-02-29", "2020-06-00", "2026-04-31"}) CHECK(!validDate(bad));
}

constexpr const char* today = "2026-12-22";
void campaigns() {
    Book book;
    Context c;
    Sample s;
    s.ticks = 13000;
    for (int h = 0; h < 4; ++h) {
        c.campaign = h;
        c.house = h;
        c.hard = h == 3;
        const auto id = Award(h);
        for (int m = 1; m <= 9; ++m) {
            c.mission = m;
            Battle b(book, c);
            b.watch(s);
            book = b.complete(true, today);
            CHECK(book.has(id) == (m == 9));
            if (m == 1) {
                Battle again(book, c);
                again.watch(s);
                book = again.complete(true, today);
                CHECK(book.story[h] == 1);
            }
        }
        CHECK(book.has(Award::Hard) == (h == 3));
    }
    CHECK(book.unlocked() == 5);
    c.campaign = 0;
    c.mission = 1;
    c.exchanged = true;
    Battle exchange(book, c);
    book = exchange.complete(true, today);
    CHECK(book.has(Award::YourHouse));
    c.alternate = true;
    Battle alt({}, c);
    book = alt.complete(true, today);
    CHECK(book.has(Award::PlayAs) && !book.has(Award::YourHouse) && !book.story[0]);
    c.campaign = 177;
    c.mission = -48;
    c.alternate = false;
    c.exchanged = false;
    c.community = true;
    Battle other({}, c);
    book = other.complete(true, today);
    CHECK(book.has(Award::Community) && book.unlocked() == 1);
    CHECK(roundTrip(book));
}

void field() {
    Context c;
    Sample s;
    s.events.fullLoad = s.events.starport = s.events.palace = true;
    s.events.capture = s.events.sabotage = s.events.deviation = s.events.worm = true;
    s.events.walls = 50;
    s.events.buildings = 10;
    s.events.produced = 25;
    s.events.meals = 7;
    s.sparePower = 500;
    s.harvesters = 3;
    s.elite = true;
    s.spice = 50000;
    Battle b({}, c);
    b.watch(s);
    CHECK(b.pending().count() == 15);
    b.watch(s);
    Book loss = b.complete(false, today);
    CHECK(loss.unlocked() == 15 && loss.meals == 7 && !loss.has(Award::Meals));
    CHECK(roundTrip(loss));
    Battle later(loss, c);
    s.events.meals = 3;
    later.watch(s);
    CHECK(later.pending().count() == 1);
    const auto more = later.complete(true, "2026-12-24");
    CHECK(more.meals == 10 && more.has(Award::Meals));
    CHECK(more.date(Award::Engineer) == today && more.date(Award::Meals) == "2026-12-24");
    CHECK(roundTrip(more));
    Battle disqualified(loss, c);
    disqualified.watch(s);
    CHECK(disqualified.pending().any());
    s.cheats = true;
    disqualified.watch(s);
    CHECK(disqualified.pending().none() && disqualified.disqualified());
    s.cheats = false;
    disqualified.watch(s);
    CHECK(disqualified.complete(true, today) == loss);
    CHECK(Battle(loss, c).complete(false, today) == loss);
}

void matches() {
    Context c;
    c.skirmish = true;
    c.house = 0;
    Sample s;
    s.ticks = 14999;
    s.events.buildings = s.events.produced = 1;
    Battle empty({}, c);
    empty.watch(s);
    CHECK(empty.complete(true, today).unlocked() == 0);
    c.opponents = c.hardEnemies = 3;
    Battle solo({}, c);
    solo.watch(s);
    Book won = solo.complete(true, today);
    CHECK(won.has(Award::Win) && won.has(Award::Outnumbered));
    CHECK(won.has(Award::Rush) && won.has(Award::Hold) && won.has(Award::Untouched));
    CHECK(!won.has(Award::Houses) && won.skirmish == 1);
    c.hardEnemies = 2;
    s.unitsLost = 1;
    s.buildingsLost = 1;
    s.ticks = 15000;
    Battle slow({}, c);
    slow.watch(s);
    CHECK(slow.complete(true, today).unlocked() == 1);
    CHECK(slow.complete(false, today).unlocked() == 0);
    c.hardEnemies = 3;
    c.allies = 1;
    Battle team({}, c);
    team.watch(s);
    CHECK(!team.complete(true, today).has(Award::Outnumbered));
    c.multiplayer = true;
    Battle bots({}, c);
    bots.watch(s);
    CHECK(!bots.complete(true, today).has(Award::Multiplayer));
    c.humanEnemy = true;
    for (int house = 1; house <= 3; ++house) {
        c.house = house;
        Battle vs(won, c);
        vs.watch(s);
        won = vs.complete(true, today);
        CHECK(won.has(Award::Houses) == (house == 3));
        CHECK(won.has(Award::Multiplayer));
    }
    CHECK(roundTrip(won));
    c.skirmish = false;
    c.coop = true;
    Battle coop({}, c);
    CHECK(coop.complete(true, today).has(Award::Coop));
    CHECK(coop.complete(false, today).unlocked() == 0);
}

void presets() {
    Sample s;
    s.ticks = 130000; // loaded save
    Battle b({}, {}, s.ticks);
    for (int i = 0; i < 4; ++i) {
        s.preset = i;
        s.ticks += 1499;
        b.watch(s);
        b.watch(s);
        CHECK(b.pending().count() == std::size_t(i));
        ++s.ticks;
        b.watch(s);
        CHECK(b.pending().count() == std::size_t(i + 1));
    }
    s.preset = 99;
    s.ticks += 1800;
    b.watch(s);
    CHECK(b.complete(true, today).unlocked() == 4);
}

void invalidProfiles() {
    Book b;
    const auto empty = b.serialize();
    const auto prefix = empty.substr(0, empty.size() - 4);
    CHECK(b.parse(empty));
    for (const char* bad :
         {"", "end\nextra", "future 2026-07-14\nend\n", "walls 2025-02-29\nend\n", "walls 2026-02-28\nwalls 2026-02-28\nend\n"}) {
        CHECK(!b.parse(prefix + bad));
        CHECK(b.serialize() == empty);
    }
    for (const char* bad : {"512 0", "7 8", "-1 0", "7 -1"}) {
        auto body = empty;
        body.replace(body.find("0 0"), 3, bad);
        CHECK(!b.parse(body));
    }
    CHECK(!b.parse(empty + std::string(32768, ' ')));
}

void storage() {
    auto root = fs::temp_directory_path() / ("d2k-achievements-" + temporaryId());
    CHECK(fs::create_directories(root));
    auto path = profileFile(root, "队长");
    Sample s;
    s.events.meals = 3;
    s.events.walls = 50;
    Battle first({}, {});
    first.watch(s);
    Book load;
    std::string error;
    CHECK(load.read(path, error) && load.unlocked() == 0);
    CHECK(first.save(path, false, today, error));
    CHECK(load.read(path, error) && load.has(Award::Walls) && load.meals == 3);
    Battle second({}, {});
    s.events.walls = 0;
    s.events.fullLoad = true;
    second.watch(s);
    CHECK(second.save(path, false, "2026-12-24", error));
    CHECK(load.read(path, error) && load.has(Award::Walls) && load.has(Award::Full) && load.meals == 6);
    CHECK(load.date(Award::Walls) == today);
    CHECK(load.read(profileFile(root, "Another"), error) && load.unlocked() == 0);
    // Leaving the battle keeps what was earned, once, and leaves the counters across battles alone.
    const auto quit = profileFile(root, "Quit");
    Battle left({}, {});
    CHECK(left.keep(quit, today, error) && !fs::exists(quit));
    left.watch(s);
    CHECK(left.keep(quit, today, error) && load.read(quit, error));
    CHECK(load.has(Award::Full) && load.unlocked() == 1 && load.meals == 0);
    CHECK(left.keep(quit, "2026-12-24", error) && load.read(quit, error) && load.date(Award::Full) == today);
    Battle again(load, {});
    again.watch(s);
    CHECK(!again.pending()[std::size_t(Award::Full)]);
    CHECK(left.save(quit, false, "2026-12-24", error) && load.read(quit, error) && load.meals == 3 && load.date(Award::Full) == today);
    s.cheats = true;
    left.watch(s);
    s.events.walls = 50;
    left.watch(s);
    CHECK(left.keep(quit, today, error) && load.read(quit, error) && load.has(Award::Full) && !load.has(Award::Walls));
    Battle cheats({}, {});
    cheats.watch(s);
    CHECK(cheats.save(profileFile(root, "Cheater"), true, today, error));
    CHECK(!fs::exists(profileFile(root, "Cheater")));
    std::ofstream(path, std::ios::binary) << "D2K-AWARDS 2\nfuture 2030-01-02\n";
    CHECK(!load.read(path, error));
    CHECK(!first.save(path, true, today, error));
    CHECK(fs::file_size(path) == std::string("D2K-AWARDS 2\nfuture 2030-01-02\n").size());
    fs::remove_all(root);
}
} // namespace

int main() {
    catalogue();
    campaigns();
    field();
    matches();
    presets();
    invalidProfiles();
    storage();
    if (!failures) std::puts("Achievement tests passed");
    return failures == 0 ? 0 : 1;
}
