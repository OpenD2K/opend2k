#include "platform/achievements.hpp"

#include "platform/safe_fs.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>
#include <utility>
#include <vector>

namespace d2k::platform::awards {
namespace fs = std::filesystem;

fs::path profileFile(const fs::path& prefs, std::string_view player) {
    if (prefs.empty() || player.size() > 512) return {};
    // Names may contain path separators, Unicode and case distinctions on
    // case-insensitive file systems. Encode each byte, even ASCII letters.
    auto dir = prefs / "achievements";
    if (player.empty()) return dir / "local.txt";
    std::string name = "p";
    for (unsigned char c : player) {
        if (name.size() >= 97) {
            dir /= name;
            name = "p";
        }
        constexpr char hex[] = "0123456789abcdef";
        name += hex[c >> 4];
        name += hex[c & 15];
    }
    return dir / (name + ".txt");
}

std::string localDate() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    if (localtime_s(&tm, &now)) return {};
#else
    if (!localtime_r(&now, &tm)) return {};
#endif
    char buf[16]{};
    return std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm) ? buf : "";
}

bool validDate(std::string_view s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    int y = 0, m = 0, d = 0;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
        int& n = i < 4 ? y : i < 7 ? m : d;
        n = n * 10 + (s[i] - '0');
    }
    if (y < 1 || m < 1 || m > 12 || d < 1) return false;
    const bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
    const int days[] = {0, 31, 28 + int(leap), 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return d <= days[m];
}

int Book::unlocked() const {
    return int(std::count_if(dates.begin(), dates.end(), [](const auto& d) { return !d.empty(); }));
}

std::string Book::serialize() const {
    std::ostringstream out;
    out << "D2K-AWARDS 1\n";
    for (int h = 0; h < 4; ++h) out << story[h] << ' ' << hard[h] << '\n';
    out << skirmish << ' ' << meals << '\n';
    for (int i = 0; i < kCount; ++i)
        if (!dates[i].empty()) out << kList[i].id << ' ' << dates[i] << '\n';
    out << "end\n";
    return out.str();
}

bool Book::parse(const std::string& data) {
    if (data.size() > 32768) return false;
    std::istringstream in(data);
    Book b;
    std::string line, id, d;
    if (!std::getline(in, line) || line != "D2K-AWARDS 1") return false;
    for (int h = 0; h < 4; ++h) {
        if (!(in >> b.story[h] >> b.hard[h]) || b.story[h] < 0 || b.story[h] > 511 || (b.hard[h] & ~b.story[h]) != 0) return false;
    }
    if (!(in >> b.skirmish >> b.meals) || b.skirmish < 0 || b.skirmish > 15 || b.meals < 0 || b.meals > 10) return false;
    while (in >> id && id != "end") {
        auto it = std::find_if(kList.begin(), kList.end(), [&](const Item& x) { return x.id == id; });
        if (it == kList.end() || !(in >> d) || !validDate(d)) return false;
        auto& dst = b.dates[std::size_t(it - kList.begin())];
        if (!dst.empty()) return false;
        dst = d;
    }
    if (id != "end" || in >> line) return false;
    *this = std::move(b);
    return true;
}

bool Book::read(const fs::path& path, std::string& error) {
    *this = Book{};
    error.clear();
    std::error_code ec;
    if (path.empty()) {
        error = "No local profile folder";
        return false;
    }
    if (!fs::exists(path, ec) && !ec) return true;
    const auto size = fs::file_size(path, ec);
    if (!ec && size <= 32768) {
        std::string bytes(std::size_t(size), '\0');
        std::ifstream in(path, std::ios::binary);
        if (in.read(bytes.data(), std::streamsize(size)) && parse(bytes)) return true;
    }
    error = "Cannot read achievement record";
    return false;
}

void Battle::watch(const Sample& now) {
    // Unlock conditions can occur long before the player uses a cheat.
    // What was earned before it is already in the profile (keep()); nothing more is added.
    if (now.cheats || cheated_) {
        cheated_ = true;
        pending_.reset();
        return;
    }
    latest_ = now;
    const auto elapsed = now.ticks - lastTick_;
    lastTick_ = now.ticks;
    auto mark = [&](Award a, bool earned) {
        if (earned && !original_.has(a)) pending_.set(std::size_t(a));
    };
    if (now.preset >= 0 && now.preset < 4) {
        auto& n = played_[now.preset];
        n += std::min<unsigned>(elapsed, 1500 - n);
        mark(Award(int(Award::Original) + now.preset), n == 1500);
    }
    const auto& e = now.events;
    mark(Award::Full, e.fullLoad);
    mark(Award::Convoy, now.harvesters >= 3);
    mark(Award::Spice, now.spice >= 10000);
    mark(Award::Fortune, now.spice >= 50000);
    mark(Award::Power, now.sparePower >= 500);
    mark(Award::Port, e.starport);
    mark(Award::Builder, e.buildings >= 10);
    mark(Award::Walls, e.walls >= 50);
    mark(Award::Army, e.produced >= 25);
    mark(Award::Elite, now.elite);
    mark(Award::Palace, e.palace);
    mark(Award::Engineer, e.capture);
    mark(Award::Sabotage, e.sabotage);
    mark(Award::Deviate, e.deviation);
    mark(Award::Worm, e.worm);
    mark(Award::Meals, e.meals >= unsigned(10 - original_.meals));
}

void Battle::apply(Book& book, bool win, const std::string& today) const {
    if (cheated_) return;
    auto earn = [&](Award a) {
        if (!book.has(a)) book.dates[std::size_t(a)] = today;
    };
    for (int i = 0; i < kCount; ++i)
        if (pending_[i]) earn(Award(i));
    const auto& s = latest_;
    book.meals = std::min(10, book.meals + int(std::min(s.events.meals, 10u)));
    if (book.meals == 10) earn(Award::Meals);
    if (!win) return;
    const auto& c = context_;
    if (c.skirmish) {
        if (c.opponents <= 0) return;
        earn(Award::Win);
        if (c.house >= 0 && c.house < 4) book.skirmish |= 1 << c.house;
        if (book.skirmish == 15) earn(Award::Houses);
        if (!c.multiplayer && !c.allies && c.hardEnemies >= 3) earn(Award::Outnumbered);
        if (s.ticks > 0 && s.ticks < 10 * 1500) earn(Award::Rush);
        if (s.events.buildings > 0 && s.buildingsLost == 0) earn(Award::Hold);
        if (s.events.produced > 0 && s.unitsLost == 0) earn(Award::Untouched);
        if (c.multiplayer && c.humanEnemy) earn(Award::Multiplayer);
        return;
    }
    if (c.coop && c.multiplayer) earn(Award::Coop);
    if (c.community) earn(Award::Community);
    if (c.alternate) {
        earn(Award::PlayAs);
        return;
    }
    const int h = c.campaign;
    if (h < 0 || h >= 4 || c.mission < 1 || c.mission > 9) return;
    if (c.exchanged) earn(Award::YourHouse);
    const int bit = 1 << (c.mission - 1);
    book.story[h] |= bit;
    if (c.hard) book.hard[h] |= bit;
    if (book.story[h] == 511) earn(Award(h));
    if (book.hard[h] == 511) earn(Award::Hard);
}

Book Battle::complete(bool win, const std::string& today) const {
    Book book = original_;
    apply(book, win, today);
    return book;
}

bool Battle::keep(const fs::path& path, const std::string& today, std::string& error) const {
    if (cheated_ || pending_.none()) return true;
    if (!validDate(today)) {
        error = "No local date";
        return false;
    }
    Book disk;
    if (!disk.read(path, error)) return false;
    Book next = disk;
    for (int i = 0; i < kCount; ++i)
        if (pending_[i] && !next.has(Award(i))) next.dates[std::size_t(i)] = today;
    if (next == disk) return true;
    const auto text = next.serialize();
    return safefs::writeFileVerified(path, {text.begin(), text.end()}, error);
}

bool Battle::save(const fs::path& path, bool win, const std::string& today, std::string& error) const {
    if (cheated_) return true;
    if (!validDate(today)) {
        error = "No local date";
        return false;
    }
    // Merge with the current profile in case another match finished meanwhile.
    Book disk;
    if (!disk.read(path, error)) return false;
    Book next = disk;
    apply(next, win, today);
    if (next == disk) return true;
    const auto text = next.serialize();
    return safefs::writeFileVerified(path, {text.begin(), text.end()}, error);
}

} // namespace d2k::platform::awards
