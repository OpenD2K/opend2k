#include "formats/iso9660.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

namespace d2k::formats::iso9660 {

namespace fs = std::filesystem;

namespace {

constexpr std::uint32_t kSector = 2048;
constexpr int kMaxDepth = 32;
constexpr std::size_t kMaxEntries = 200000;

std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A raw track (2352-byte sectors) seen as 2048-byte logical sectors: user data at `dataOffset`
// (16 for MODE1, 24 for MODE2 form 1).
class RawSectorSource final : public ByteSource {
public:
    RawSectorSource(ByteSource& raw, std::uint32_t dataOffset) : raw_(raw), off_(dataOffset) {}
    std::uint64_t size() const override { return raw_.size() / 2352 * kSector; }
    bool read(std::uint64_t offset, void* dst, std::size_t n) override {
        if (offset > size() || n > size() - offset) return false;
        auto* out = static_cast<std::uint8_t*>(dst);
        while (n) {
            const std::uint64_t sector = offset / kSector;
            const std::uint32_t in = std::uint32_t(offset % kSector);
            const std::size_t take = std::min<std::size_t>(n, kSector - in);
            if (!raw_.read(sector * 2352 + off_ + in, out, take)) return false;
            out += take;
            offset += take;
            n -= take;
        }
        return true;
    }

private:
    ByteSource& raw_;
    std::uint32_t off_;
};

// The first FILE line of a .cue ("FILE "name.bin" BINARY"), relative to the .cue's folder.
std::string cueTarget(const std::string& cue) {
    std::ifstream in(cue);
    std::string line;
    while (std::getline(in, line)) {
        std::size_t p = line.find_first_not_of(" \t");
        if (p == std::string::npos || lower(line.substr(p, 5)) != "file ") continue;
        p = line.find_first_not_of(" \t", p + 5);
        if (p == std::string::npos) continue;
        std::string name;
        if (line[p] == '"') {
            const std::size_t q = line.find('"', p + 1);
            if (q == std::string::npos) continue;
            name = line.substr(p + 1, q - p - 1);
        } else {
            name = line.substr(p, line.find_first_of(" \t", p) - p);
        }
        fs::path f(name);
        if (f.is_relative()) f = fs::path(cue).parent_path() / f;
        return f.string();
    }
    return {};
}

// UCS-2 big endian -> UTF-8 (Joliet names).
std::string ucs2beToUtf8(const std::uint8_t* p, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i + 1 < n; i += 2) {
        const unsigned c = (unsigned(p[i]) << 8) | p[i + 1];
        if (c < 0x80) out += char(c);
        else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// "NAME.EXT;1" -> "NAME.EXT", "README.;1" -> "README".
std::string cleanName(std::string n) {
    if (const std::size_t semi = n.find(';'); semi != std::string::npos) n.resize(semi);
    while (!n.empty() && n.back() == '.') n.pop_back();
    return n;
}

}  // namespace

bool Image::open(const std::string& path) {
    std::string target = path;
    if (lower(fs::path(path).extension().string()) == ".cue") {
        target = cueTarget(path);
        if (target.empty()) {
            error_ = "the .cue names no image file";
            return false;
        }
    }
    auto f = std::make_unique<FileSource>(target);
    if (!f->isOpen()) {
        error_ = "cannot open " + target;
        return false;
    }
    return open(std::unique_ptr<ByteSource>(std::move(f)));
}

bool Image::open(std::unique_ptr<ByteSource> source) {
    file_ = std::move(source);
    logical_.reset();
    entries_.clear();
    volumeId_.clear();
    joliet_ = false;
    error_.clear();
    // Cooked 2048-byte sectors, or a raw 2352-byte track (sync bytes 00 FF*10 00, then the mode byte).
    std::uint8_t probe[8];
    static const std::uint8_t kSync[12] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
    std::uint8_t raw[24];
    if (file_->read(16ull * kSector, probe, 6) && probe[0] == 1 && std::memcmp(probe + 1, "CD001", 5) == 0) {
        logical_ = std::make_unique<SubSource>(*file_, 0, file_->size() / kSector * kSector);
    } else if (file_->read(16ull * 2352, raw, 24) && std::memcmp(raw, kSync, 12) == 0) {
        const std::uint32_t off = raw[15] == 2 ? 24 : 16;
        logical_ = std::make_unique<RawSectorSource>(*file_, off);
    } else {
        error_ = "not an ISO 9660 CD image";
        return false;
    }

    std::uint8_t vd[kSector];
    std::uint8_t primaryRoot[34] = {}, jolietRoot[34] = {};
    bool havePrimary = false, haveJoliet = false;
    for (std::uint32_t lba = 16; lba < 16 + 64; ++lba) {
        if (!readSector(lba, vd) || std::memcmp(vd + 1, "CD001", 5) != 0) break;
        if (vd[0] == 255) break;
        if (vd[0] == 1 && !havePrimary) {
            havePrimary = true;
            std::memcpy(primaryRoot, vd + 156, 34);
            std::string id(reinterpret_cast<const char*>(vd + 40), 32);
            while (!id.empty() && (id.back() == ' ' || id.back() == '\0')) id.pop_back();
            volumeId_ = id;
        } else if (vd[0] == 2 && !haveJoliet && vd[88] == '%' && vd[89] == '/' &&
                   (vd[90] == '@' || vd[90] == 'C' || vd[90] == 'E')) {
            haveJoliet = true;
            std::memcpy(jolietRoot, vd + 156, 34);
        }
    }
    if (!havePrimary) {
        error_ = "no ISO 9660 primary volume descriptor";
        return false;
    }
    const std::uint8_t* root = haveJoliet ? jolietRoot : primaryRoot;
    joliet_ = haveJoliet;
    if (!walk(le32(root + 2), le32(root + 10), "", haveJoliet, 0)) {
        if (haveJoliet) {  // a broken Joliet tree: the primary one
            entries_.clear();
            error_.clear();
            joliet_ = false;
            if (walk(le32(primaryRoot + 2), le32(primaryRoot + 10), "", false, 0)) return true;
        }
        if (error_.empty()) error_ = "unreadable directory tree";
        return false;
    }
    return true;
}

bool Image::readSector(std::uint32_t lba, std::uint8_t* out) { return logical_ && logical_->read(std::uint64_t(lba) * kSector, out, kSector); }

bool Image::walk(std::uint32_t lba, std::uint64_t size, const std::string& prefix, bool joliet, int depth) {
    if (depth > kMaxDepth) {
        error_ = "directory tree too deep";
        return false;
    }
    std::vector<std::uint8_t> dir(std::size_t(std::min<std::uint64_t>(size, 64ull << 20)));
    if (dir.empty() || !logical_->read(std::uint64_t(lba) * kSector, dir.data(), dir.size())) {
        error_ = "cannot read a directory";
        return false;
    }
    std::vector<std::pair<std::uint32_t, std::uint64_t>> subdirs;
    std::vector<std::string> subnames;
    std::set<std::string> seen;
    for (std::size_t p = 0; p < dir.size();) {
        const std::uint8_t len = dir[p];
        if (len == 0) {  // the rest of this sector is padding
            p = (p / kSector + 1) * kSector;
            continue;
        }
        if (len < 34 || p + len > dir.size()) {
            error_ = "malformed directory record";
            return false;
        }
        const std::uint8_t* r = dir.data() + p;
        p += len;
        const std::uint8_t nameLen = r[32];
        if (33u + nameLen > len) {
            error_ = "malformed directory record";
            return false;
        }
        if (nameLen == 1 && (r[33] == 0 || r[33] == 1)) continue;  // "." and ".."
        std::string name = joliet ? ucs2beToUtf8(r + 33, nameLen) : std::string(reinterpret_cast<const char*>(r + 33), nameLen);
        name = cleanName(name);
        if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\:") != std::string::npos ||
            name.find('\0') != std::string::npos)
            continue;  // unusable / unsafe name: skipped
        const bool isDir = (r[25] & 0x02) != 0;
        Entry e;
        e.path = prefix.empty() ? name : prefix + "/" + name;
        e.directory = isDir;
        e.lba = le32(r + 2);
        e.size = le32(r + 10);
        if (r[25] & 0x80) {  // multi-extent file (> 4 GB pieces): not on a CD; its pieces add up
            if (!seen.insert(lower(e.path)).second) {
                for (auto it = entries_.rbegin(); it != entries_.rend(); ++it)
                    if (lower(it->path) == lower(e.path)) {
                        it->size += e.size;
                        break;
                    }
            }
            continue;
        }
        if (!seen.insert(lower(e.path)).second) continue;  // a later multi-extent piece / duplicate
        if (entries_.size() >= kMaxEntries) {
            error_ = "too many files";
            return false;
        }
        entries_.push_back(e);
        if (isDir && e.lba != lba) {
            subdirs.push_back({e.lba, e.size});
            subnames.push_back(e.path);
        }
    }
    for (std::size_t i = 0; i < subdirs.size(); ++i)
        if (!walk(subdirs[i].first, subdirs[i].second, subnames[i], joliet, depth + 1)) return false;
    return true;
}

const Entry* Image::find(const std::string& path) const {
    std::string want = lower(path);
    std::replace(want.begin(), want.end(), '\\', '/');
    while (!want.empty() && want.front() == '/') want.erase(want.begin());
    for (const Entry& e : entries_)
        if (lower(e.path) == want) return &e;
    return nullptr;
}

std::unique_ptr<ByteSource> Image::openFile(const Entry& e) {
    return std::make_unique<SubSource>(*logical_, std::uint64_t(e.lba) * kSector, e.size);
}

}  // namespace d2k::formats::iso9660
