#pragma once
// Little-endian byte reading helpers shared by format loaders.

#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <string>
#include <vector>

namespace d2k::formats {

// Never-throwing directory iteration. A range-for over fs::directory_iterator(dir, ec) only
// protects the constructor: operator++ throws filesystem_error when iteration hits an error
// (permissions, macOS privacy folders, files vanishing). These helpers use increment(ec) and
// simply stop on any error. The callback gets a const fs::directory_entry&; if it returns bool,
// true means "stop now" (break/return); a void callback visits every entry.
namespace detail {
template <class It, class F>
void forEachEntryImpl(It& it, F& f) {
    std::error_code ec;
    const It end;
    while (!ec && it != end) {
        const auto& e = *it;
        if constexpr (std::is_same_v<std::invoke_result_t<F&, decltype(e)>, bool>) {
            if (f(e)) return;
        } else {
            f(e);
        }
        it.increment(ec);
    }
}
}  // namespace detail

template <class F>
void forEachDirEntry(const std::filesystem::path& dir, F&& f,
                     std::filesystem::directory_options opts = std::filesystem::directory_options::none) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, opts, ec);
    if (ec) return;
    detail::forEachEntryImpl(it, f);
}

template <class F>
void forEachDirEntryRecursive(const std::filesystem::path& dir, F&& f,
                              std::filesystem::directory_options opts = std::filesystem::directory_options::none) {
    std::error_code ec;
    std::filesystem::recursive_directory_iterator it(dir, opts, ec);
    if (ec) return;
    detail::forEachEntryImpl(it, f);
}

// Find `name` inside `dir` ignoring case (game data mixes "Bloxbgbs"/"BLOXBGBS"/"0PLAY4.map").
// Returns the full path, or an empty string if not found.
inline std::string findFileNoCase(const std::string& dir, const std::string& name) {
    namespace fs = std::filesystem;
    auto lower = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const fs::path exact = fs::path(dir) / name;
    std::error_code ec;
    if (fs::exists(exact, ec)) return exact.string();
    const std::string want = lower(name);
    // Directory discovery may probe paths that are missing, inaccessible, or change while
    // the app is starting (for example, during automatic game-data discovery). Use the
    // error_code iterator overload for both construction and increment so those paths do
    // not turn into a filesystem_error and terminate the app.
    std::string found;
    forEachDirEntry(dir, [&](const fs::directory_entry& e) {
        if (lower(e.path().filename().string()) != want) return false;
        found = e.path().string();
        return true;
    });
    return found;
}

// A data subfolder ("Missions", "maps", "UI_DATA", "bin", "Music", ...) as it is spelled on disk:
// installs differ ("MISSIONS", "Maps", "Data/MAPS" from the original CD, "Missions" from Gruntmods),
// which matters on case-sensitive file systems (Linux). Falls back to dir/name when there is none, so
// callers keep a usable path for their messages.
inline std::string dataSubdir(const std::string& dir, const std::string& name) {
    const std::string found = findFileNoCase(dir, name);
    std::error_code ec;
    if (!found.empty() && std::filesystem::is_directory(found, ec)) return found;
    return (std::filesystem::path(dir) / name).string();
}

inline std::vector<std::uint8_t> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> d) : data_(d) {}

    std::size_t pos() const { return pos_; }
    std::size_t remaining() const { return data_.size() - pos_; }
    bool atEnd() const { return pos_ >= data_.size(); }

    std::span<const std::uint8_t> bytes(std::size_t n) {
        need(n);
        auto s = data_.subspan(pos_, n);
        pos_ += n;
        return s;
    }
    std::uint8_t u8() { need(1); return data_[pos_++]; }
    std::uint16_t u16() { auto b = bytes(2); return static_cast<std::uint16_t>(b[0] | (b[1] << 8)); }
    std::uint32_t u32() {
        auto b = bytes(4);
        return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) |
               (std::uint32_t(b[3]) << 24);
    }
    std::int32_t i32() { return static_cast<std::int32_t>(u32()); }

private:
    void need(std::size_t n) const {
        if (n > remaining()) throw std::runtime_error("unexpected end of data");
    }
    std::span<const std::uint8_t> data_;
    std::size_t pos_ = 0;
};

}  // namespace d2k::formats
