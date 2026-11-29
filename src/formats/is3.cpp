#include "formats/is3.hpp"

extern "C" {
#include "blast.h"
}

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace d2k::formats::is3 {

namespace {

constexpr std::size_t kHeaderSize = 0x3B;
constexpr std::uint32_t kMaxTable = 16u << 20;  // a sane bound for the directory / file tables

[[noreturn]] void fail(const std::string& why) { throw std::runtime_error("InstallShield archive: " + why); }

std::uint16_t le16(const std::uint8_t* p) { return std::uint16_t(p[0] | (p[1] << 8)); }
std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

std::vector<std::uint8_t> readRange(ByteSource& src, std::uint64_t off, std::uint32_t n, const char* what) {
    std::vector<std::uint8_t> v(n);
    if (n && !src.read(off, v.data(), n)) fail(std::string("cannot read the ") + what);
    return v;
}

struct InBuf {
    const std::uint8_t* data;
    std::size_t size;
    bool given = false;
};
unsigned blastIn(void* how, unsigned char** buf) {
    auto* in = static_cast<InBuf*>(how);
    if (in->given) return 0;
    in->given = true;
    *buf = const_cast<unsigned char*>(in->data);
    return unsigned(in->size);
}
struct OutBuf {
    std::vector<std::uint8_t>* out;
    std::size_t limit;
};
int blastOut(void* how, unsigned char* buf, unsigned len) {
    auto* o = static_cast<OutBuf*>(how);
    if (o->out->size() + len > o->limit) return 1;  // more than announced: corrupt
    o->out->insert(o->out->end(), buf, buf + len);
    return 0;
}

}  // namespace

std::uint64_t Archive::compressedTotal() const {
    std::uint64_t t = 0;
    for (const File& f : files) t += f.compressedSize;
    return t;
}

bool isArchive(ByteSource& src) {
    std::uint8_t b[4];
    return src.size() >= kHeaderSize && src.read(0, b, 4) && le32(b) == kSignature;
}

Archive open(ByteSource& src) {
    if (src.size() < kHeaderSize) fail("too small");
    std::uint8_t h[kHeaderSize];
    if (!src.read(0, h, kHeaderSize)) fail("cannot read the header");
    if (le32(h) != kSignature) fail("not an InstallShield 3 archive (bad signature)");
    Archive a;
    const std::uint16_t fileCount = le16(h + 0x0C);
    a.size = le32(h + 0x12);
    const std::uint32_t dirOff = le32(h + 0x29), dirSize = le32(h + 0x2D);
    const std::uint16_t dirCount = le16(h + 0x31);
    const std::uint32_t fileOff = le32(h + 0x33), fileSize = le32(h + 0x37);
    if (a.size > src.size()) fail("truncated (or a multi-disk archive, which is not supported)");
    if (dirSize > kMaxTable || fileSize > kMaxTable || std::uint64_t(dirOff) + dirSize > src.size() ||
        std::uint64_t(fileOff) + fileSize > src.size())
        fail("tables outside the archive");

    const std::vector<std::uint8_t> dt = readRange(src, dirOff, dirSize, "directory table");
    std::size_t p = 0;
    for (std::uint16_t i = 0; i < dirCount; ++i) {
        if (p + 6 > dt.size()) fail("directory table too short");
        const std::uint16_t entrySize = le16(dt.data() + p + 2), nameLen = le16(dt.data() + p + 4);
        if (entrySize < 6 + nameLen || p + entrySize > dt.size()) fail("malformed directory entry");
        std::string name(reinterpret_cast<const char*>(dt.data() + p + 6), nameLen);
        std::replace(name.begin(), name.end(), '\\', '/');
        while (!name.empty() && name.back() == '/') name.pop_back();
        a.dirs.push_back(name);
        p += entrySize;
    }

    const std::vector<std::uint8_t> ft = readRange(src, fileOff, fileSize, "file table");
    p = 0;
    a.files.reserve(fileCount);
    for (std::uint16_t i = 0; i < fileCount; ++i) {
        if (p + 0x1E > ft.size()) fail("file table too short");
        const std::uint8_t* e = ft.data() + p;
        const std::uint16_t entrySize = le16(e + 0x17);
        const std::uint8_t nameLen = e[0x1D];
        if (entrySize < 0x1Eu + nameLen || p + entrySize > ft.size()) fail("malformed file entry");
        File f;
        f.dir = le16(e + 0x01);
        f.size = le32(e + 0x03);
        f.compressedSize = le32(e + 0x07);
        f.offset = le32(e + 0x0B);
        f.dosDate = le16(e + 0x0F);
        f.dosTime = le16(e + 0x11);
        f.attributes = le32(e + 0x13);
        if (f.dir >= a.dirs.size()) fail("file entry with an unknown directory");
        if (std::uint64_t(f.offset) + f.compressedSize > a.size) fail("file data outside the archive");
        const std::string name(reinterpret_cast<const char*>(e + 0x1E), nameLen);
        f.path = a.dirs[f.dir].empty() ? name : a.dirs[f.dir] + "/" + name;
        a.files.push_back(std::move(f));
        p += entrySize;
    }
    return a;
}

std::vector<std::uint8_t> explode(const std::uint8_t* data, std::size_t size, std::size_t expected) {
    std::vector<std::uint8_t> out;
    out.reserve(expected);
    InBuf in{data, size};
    OutBuf o{&out, expected ? expected : std::size_t(1) << 31};
    const int rc = blast(blastIn, &in, blastOut, &o, nullptr, nullptr);
    if (rc != 0) fail("corrupt compressed data (DCL error " + std::to_string(rc) + ")");
    return out;
}

std::vector<std::uint8_t> readFile(ByteSource& src, const File& file) {
    const std::vector<std::uint8_t> packed = readRange(src, file.offset, file.compressedSize, "file data");
    if (file.size == 0) return {};
    std::vector<std::uint8_t> out = explode(packed.data(), packed.size(), file.size);
    if (out.size() != file.size) fail(file.path + ": unpacked " + std::to_string(out.size()) + " bytes, expected " + std::to_string(file.size));
    return out;
}

}  // namespace d2k::formats::is3
