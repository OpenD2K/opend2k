#include "editor/workshop_store.hpp"

#include "editor/workshop_text.hpp"
#include "formats/json.hpp"
#include "formats/mission_ini.hpp"
#include "formats/sha256.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace d2k::editor::workshop {
namespace fs = std::filesystem;
namespace {
constexpr auto kRoot = ".workshop/";
constexpr auto kFile = "/item.d2kwork";
constexpr auto kCard = "/card.json";
// Raise it when the rules for packages change: every file is looked at once more.
constexpr int kCardVersion = 1;
bool inside(const WriteGate& gate, const fs::path& path) {
    std::error_code ec;
    return gate.allowed(path.string()) && !fs::is_symlink(fs::symlink_status(path, ec));
}
}  // namespace

Listing describe(const Package& p, std::string id, std::size_t bytes) {
    Listing r;
    if (p.cover < 0 || p.cover >= int(p.chapters.size())) return r;
    r.id = std::move(id);
    r.title = p.title;
    r.author = p.author;
    r.description = p.description;
    r.kind = p.kind;
    r.count = int(p.chapters.size());
    const auto& c = p.chapters[p.cover];
    r.players = c.players;
    r.width = c.width;
    r.height = c.height;
    r.terrain = c.terrain;
    r.palette = p.palette;
    r.preview = overview(c);
    r.bytes = bytes;
    return r;
}

std::string packageId(std::span<const std::uint8_t> bytes) {
    return formats::Sha256::hex(bytes.data(), bytes.size());
}

bool validId(std::string_view id) {
    return id.size() == 64 && id.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

bool readArchive(const std::string& path, Bytes& bytes, std::string& error) {
    error.clear();
    bytes.clear();
    std::error_code ec;
    const auto n = fs::file_size(path, ec);
    if (!ec && n > 0 && n <= kMaxPackage && fs::is_regular_file(path, ec)) {
        std::ifstream in(fs::path(path), std::ios::binary);
        bytes.resize(std::size_t(n));
        if (in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(n)) && in.peek() == EOF) return true;
        bytes.clear();
    }
    error = "Could not read the workshop file.";
    return false;
}

std::string Store::stem(const std::string& id, int i) {
    if (!validId(id) || i < 0 || i >= kMaxChapters) return {};
    std::string name = "W" + id.substr(0, 20) + "_" + (i < 9 ? "0" : "") + std::to_string(i + 1);
    for (char& c : name) if (c >= 'a' && c <= 'f') c -= 'a' - 'A';
    return name;
}

std::string Store::directory(const std::string& id, int i) const {
    const auto name = stem(id, i);
    if (name.empty() || !gate_.enabled()) return {};
    const auto path = gate_.pathOf(kRoot + id + "/maps/" + name);
    return inside(gate_, path) ? path : std::string{};
}

std::string Store::archive(const std::string& id) const {
    if (!validId(id) || !gate_.enabled()) return {};
    const auto path = gate_.pathOf(kRoot + id + kFile);
    return inside(gate_, path) ? path : std::string{};
}

bool Store::install(const Bytes& bytes, const std::string& expected, std::string& error) const {
    error.clear();
    if (!gate_.enabled() || !validId(expected) || bytes.size() > kMaxPackage || expected != packageId(bytes)) {
        error = "The download did not match the listing.";
        return false;
    }
    Package p;
    if (!decode(bytes, p, error)) return false;
    std::error_code ec;
    const auto target = fs::path(gate_.pathOf(kRoot + expected));
    const auto sub = std::string(kRoot) + ".part-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto part = fs::path(gate_.pathOf(sub));
    error = "Could not install this workshop item.";
    if (!inside(gate_, target) || !inside(gate_, part)) return false;
    if (fs::exists(target, ec)) {
        Package old;
        return open(expected, old, error);
    }
    if (!fs::create_directories(part, ec)) return false;
    auto fail = [&]() {
        std::string ignored;
        gate_.removeTree(sub, ignored);
        return false;
    };
    if (!gate_.write(sub + kFile, bytes, error)) return fail();
    for (int i = 0; i < int(p.chapters.size()); ++i)
        if (!savePackage(gate_, sub + "/maps", stem(expected, i), gameFiles(p, i), error)) return fail();
    writeCard(sub, describe(p, expected, bytes.size()));
    // Only the final directory name is visible to the library. Nothing is playable half-written.
    fs::rename(part, target, ec);
    if (ec) {
        fail();
        // A job the player gave up may have finished the same item in the meantime.
        Package other;
        return fs::exists(target, ec) && open(expected, other, error);
    }
    error.clear();
    return true;
}

bool Store::open(const std::string& id, Package& p, std::string& error) const {
    Bytes bytes;
    if (!readArchive(archive(id), bytes, error)) return false;
    if (packageId(bytes) != id) {
        error = "The installed workshop file has changed.";
        return false;
    }
    return decode(bytes, p, error, true);
}

bool Store::ready(const std::string& id, Package& p, int i, std::string& error) const {
    error.clear();
    if (i < 0 || i >= int(p.chapters.size())) {
        error = "Choose a mission first.";
        return false;
    }
    if (!inspect(p.chapters[std::size_t(i)], p.kind, error)) return false;
    // A loader must not silently run a different mission from the one named by the receipt.
    const auto dir = directory(id, i);
    const auto wanted = gameFiles(p, i);
    try {
        if (dir.empty()) throw std::runtime_error("directory");
        auto back = readPackage(dir, stem(id, i));
        clearUnused(back.mis);  // the test versions installed them as they were
        if (back.map != wanted.map || back.mis != wanted.mis || back.ini != wanted.ini || back.overlays != wanted.overlays)
            throw std::runtime_error("content");
    } catch (const std::exception&) {
        error = "The installed workshop files have changed.";
        return false;
    }
    return true;
}

bool Store::remove(const std::string& id, std::string& error) const {
    error = "Could not remove this creation.";
    if (!validId(id) || !gate_.enabled() || !inside(gate_, gate_.pathOf(".workshop")) || !inside(gate_, gate_.pathOf(kRoot + id))) return false;
    std::string detail;
    if (!gate_.removeTree(kRoot + id, detail)) return false;
    error.clear();
    return true;
}

void Store::writeCard(const std::string& folder, const Listing& l) const {
    using formats::json::quote;
    const auto number = [](const char* name, std::size_t n) { return std::string(",\"") + name + "\":" + std::to_string(n); };
    const std::string text = "{\"version\":" + std::to_string(kCardVersion) + number("bytes", l.bytes) + number("damaged", l.damaged) +
        ",\"kind\":" + quote(kindId(l.kind)) + ",\"title\":" + quote(l.title) + ",\"author\":" + quote(l.author) +
        ",\"description\":" + quote(l.description) + ",\"terrain\":" + quote(l.terrain) + number("count", std::size_t(l.count)) +
        number("players", std::size_t(l.players)) + number("width", std::size_t(l.width)) + number("height", std::size_t(l.height)) +
        number("palette", std::size_t(l.palette)) + number("cols", std::size_t(l.preview.width)) + number("rows", std::size_t(l.preview.height)) +
        ",\"cells\":" + quote(l.preview.cells) + "}";
    std::string ignored;  // without a card the file is read again, that's all
    gate_.write(folder + kCard, Bytes(text.begin(), text.end()), ignored);
}

bool Store::readCard(const std::string& id, Listing& l) const {
    const auto path = gate_.pathOf(kRoot + id + kCard);
    std::error_code ec;
    if (!inside(gate_, path) || !fs::is_regular_file(path, ec) || fs::file_size(path, ec) > 256 * 1024 || ec) return false;
    std::ifstream in(fs::path(path), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    formats::json::Value o;
    std::string detail;
    if (!formats::json::parse(text, o, detail)) return false;
    const auto number = [&](const char* name, int most) {
        const auto* v = formats::json::field(o, name);
        return v && v->kind == formats::json::Value::Number && v->num >= 0 && v->num <= most && std::floor(v->num) == v->num ? int(v->num) : -1;
    };
    const int damaged = number("damaged", 1);
    l = {};
    l.id = id;
    l.bytes = fs::file_size(archive(id), ec);
    if (ec || number("version", 9999) != kCardVersion || damaged < 0 || number("bytes", 1 << 30) != std::int64_t(l.bytes)) return false;
    l.damaged = damaged != 0;
    if (l.damaged) return true;
    l.title = formats::json::str(o, "title");
    l.author = formats::json::str(o, "author");
    l.description = formats::json::str(o, "description");
    l.terrain = formats::json::str(o, "terrain");
    l.count = number("count", kMaxChapters);
    l.players = number("players", kMaxStarts);
    l.width = number("width", 1024);
    l.height = number("height", 1024);
    l.palette = number("palette", 3);
    l.preview.width = number("cols", 64);
    l.preview.height = number("rows", 64);
    l.preview.cells = formats::json::str(o, "cells");
    return parseKind(formats::json::str(o, "kind"), l.kind) && plainText(l.title, kTitleBytes) && plainText(l.author, kAuthorBytes) &&
           plainText(l.description, kProseBytes, true) && plainText(l.terrain, 40) && l.count > 0 && l.players > 0 && l.width > 0 && l.height > 0 &&
           l.palette >= 0 && l.preview.width > 0 && l.preview.height > 0 &&
           l.preview.cells.size() == std::size_t(l.preview.width) * std::size_t(l.preview.height);
}

std::vector<std::string> Store::ids() const {
    std::vector<std::string> out;
    if (!gate_.enabled()) return out;
    const fs::path root(gate_.pathOf(".workshop"));
    if (!inside(gate_, root)) return out;
    std::error_code ec;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& path = it->path();
        const auto name = path.filename().string();
        if (validId(name) && inside(gate_, path) && it->is_directory(ec)) out.push_back(name);
    }
    return out;
}

Listing Store::listing(const std::string& id) const {
    Listing l;
    if (readCard(id, l)) return l;
    Bytes bytes;
    std::string error;
    Package p;
    if (readArchive(archive(id), bytes, error) && packageId(bytes) == id && decode(bytes, p, error, true)) {
        l = describe(p, id, bytes.size());
    } else {
        std::error_code ec;
        const auto size = fs::file_size(archive(id), ec);
        l = {};
        l.id = id;
        l.damaged = true;
        l.bytes = ec ? 0 : std::size_t(size);
    }
    writeCard(kRoot + id, l);
    return l;
}

std::vector<Listing> Store::entries() const {
    std::vector<Listing> out;
    for (const auto& id : ids()) out.push_back(listing(id));
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.title < b.title || (a.title == b.title && a.id < b.id);
    });
    return out;
}

Location Store::identify(const std::string& map) const {
    if (map.size() != 28 || map[0] != 'W' || map[21] != '_' || !map.ends_with(".MAP")) return {};
    const int i = (map[22] - '0') * 10 + (map[23] - '0') - 1;
    if (i < 0 || i >= kMaxChapters) return {};
    for (const auto& id : ids()) {
        if (map != stem(id, i) + ".MAP") continue;
        const auto l = listing(id);
        if (!l.damaged && i < l.count) return {id, i};
    }
    return {};
}

bool Store::editCopy(Package& p, int i, const std::string& data, std::string& name, std::string& error) const {
    if (i < 0 || i >= int(p.chapters.size()) || !gate_.enabled()) {
        error = "Choose a mission first.";
        return false;
    }
    if (!inspect(p.chapters[std::size_t(i)], p.kind, error)) return false;
    const auto taken = [&](const std::string& s) {
        std::error_code ec;
        return fs::exists(gate_.pathOf(s), ec) || ec || fs::exists(gate_.pathOf(s + ".part"), ec) || ec ||
               (!data.empty() && !formats::findDataMap(data, s + ".MAP").empty());
    };
    name = uniqueStem(title(p.chapters[i], 0), taken);
    return !taken(name) && savePackage(gate_, "", name, gameFiles(p, i), error);
}

}  // namespace d2k::editor::workshop
