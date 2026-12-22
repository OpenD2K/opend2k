#include "platform/subtitle_tracks.hpp"

#include "formats/ps1_disc.hpp"
#include "formats/sha256.hpp"
#include "platform/safe_fs.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>

namespace d2k::platform::captions {
namespace fs = std::filesystem;
namespace sub = formats::subtitles;

// Sample the beginning, middle and end. Movie names are reused across dubs.
// Never put a full local path or the player's disc image name in the key.
std::string key(const Source& source) {
    formats::Sha256 hash;
    if (source.where.starts_with("ps1:")) {
        const auto name = source.where.substr(4);
        formats::ps1::Disc disc;
        if (source.image.empty() || !disc.open(source.image)) return {};
        const auto* entry = disc.xaEntry(name);
        if (!entry || entry->size < 2336) return {};
        const auto sectors = entry->size / 2336, count = std::min<std::uint32_t>(sectors, 16);
        const auto total = std::to_string(entry->size);
        hash.update(total.data(), total.size());
        for (auto k : {0u, (sectors - count) / 2, sectors - count}) {
            for (std::uint32_t i = 0; i < count; ++i) {
                std::array<std::uint8_t, formats::ps1::kRawSector> raw{};
                const auto lba = std::uint64_t(disc.xaStart()) + entry->sector + k + i;
                if (lba > UINT32_MAX || !disc.readRaw(std::uint32_t(lba), raw.data())) return {};
                hash.update(raw.data(), raw.size());
            }
        }
        return sub::movieId(true, name, hash.finishHex());
    }
    const auto path = safefs::u8(source.where);
    std::uintmax_t size = 0;
    if (!safefs::isFile(path) || !safefs::fileSize(path, size) || !size ||
        size > std::uintmax_t(std::numeric_limits<std::streamoff>::max()))
        return {};
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    const auto total = std::to_string(size);
    hash.update(total.data(), total.size());
    std::array<char, 32768> buf;
    const auto count = std::min<std::uintmax_t>(size, buf.size()), last = size - count;
    for (auto k : {std::uintmax_t(0), last / 2, last}) {
        in.seekg(std::streamoff(k));
        if (!in.read(buf.data(), std::streamsize(count))) return {};
        hash.update(buf.data(), std::size_t(count));
    }
    return sub::movieId(false, source.where, hash.finishHex());
}

fs::path trackPath(const fs::path& folder, const std::string& id, const std::string& lang) {
    const auto name = sub::fileName(id, lang);
    return folder.empty() || name.empty() ? fs::path{} : folder / name;
}

static sub::Track readTrack(const fs::path& path) {
    std::uintmax_t size = 0;
    if (path.empty() || !safefs::isFile(path) || !safefs::fileSize(path, size) || !size || size > sub::kMaxFile) return {};
    std::string s(std::size_t(size), '\0');
    std::ifstream in(path, std::ios::binary);
    if (!in.read(s.data(), std::streamsize(s.size())) || in.peek() != std::char_traits<char>::eof()) return {};
    return sub::parse(s);
}

sub::Track load(const fs::path& folder, const std::string& id, const std::string& lang) {
    return readTrack(trackPath(folder, id, lang));
}
bool store(const fs::path& folder, const std::string& id, const std::string& lang, const sub::Track& track) {
    const auto path = trackPath(folder, id, lang);
    if (path.empty()) return false;
    const auto srt = sub::encode(track);
    if (srt.empty() || sub::parse(srt) != track || !safefs::ensureDir(folder)) return false;
    // Serialize the short publication step across two copies of the game.
    auto lock = path;
    lock += ".writing";
    std::error_code ec;
    if (!fs::create_directory(lock, ec)) return false;
    struct Release {
        fs::path path;
        ~Release() {
            std::error_code e;
            fs::remove(path, e);
        }
    } release{lock};
    if (fs::symlink_status(path, ec).type() != fs::file_type::not_found) return false;
    std::string error;
    return safefs::writeFileVerified(path, {srt.begin(), srt.end()}, error);
}
Import importTrack(const fs::path& folder, const std::string& name, const fs::path& staged) {
    if (name.size() > 96 || !name.ends_with(".srt")) return Import::Invalid;
    const auto dot = name.find('.');
    if (dot >= name.size() - 4) return Import::Invalid;
    const auto id = name.substr(0, dot);
    const auto lang = name.substr(dot + 1, name.size() - 4 - dot - 1);
    // Reconstruct the name from allow-listed parts. Never use a transfer's
    // path for the destination or take a path from inside the file.
    const auto sep = id.rfind('-');
    const std::size_t prefix = id.starts_with("pc-") ? 3 : id.starts_with("ps1-") ? 4 : 0;
    if (!prefix || sep == std::string::npos || sep <= prefix || id.size() - sep != 21 ||
        id.find_first_not_of("0123456789abcdef", sep + 1) != std::string::npos || sub::fileName(id, lang) != name)
        return Import::Invalid;
    const auto cues = readTrack(staged);
    if (cues.empty()) return Import::Invalid;
    const auto dest = trackPath(folder, id, lang);
    if (!dest.empty() && safefs::exists(dest)) return Import::Kept;
    return store(folder, id, lang, cues) ? Import::Added : Import::Failed;
}
} // namespace d2k::platform::captions
