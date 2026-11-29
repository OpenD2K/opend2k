#pragma once
// ISO 9660 CD image reader (the original Dune 2000 PC CD for the CD import, platform/cd_import.*).
// Written from ECMA-119 and the Joliet specification (docs/formats.md "ISO 9660"):
//  - volume descriptors from logical sector 16 (2048 bytes each): type 1 = primary, type 2 =
//    supplementary (Joliet when its escape sequence at byte 88 is "%/@", "%/C" or "%/E"), 255 = end;
//  - directory records (length, extent LBA, data length, flags bit 1 = directory, name), never
//    crossing a sector boundary; names "NAME.EXT;1" lose the ";1" and a trailing '.';
//  - Joliet names are UCS-2 big endian (converted to UTF-8) and preferred when present.
// Accepts a plain 2048-byte-sector image (.iso), a raw 2352-byte-sector track (.bin, MODE1 or
// MODE2 form 1) and a .cue naming that .bin. No SDL; plain file I/O.

#include "formats/byte_source.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace d2k::formats::iso9660 {

struct Entry {
    std::string path;  // '/'-separated from the root, as spelled on the disc ("SETUP/SETUP.Z")
    bool directory = false;
    std::uint32_t lba = 0;   // first logical (2048-byte) sector
    std::uint64_t size = 0;  // bytes
};

class Image {
public:
    // `path`: .iso / raw .bin / .cue. False + error() when it is not a readable ISO 9660 image.
    bool open(const std::string& path);
    // The same over any byte source of 2048-byte sectors (tests).
    bool open(std::unique_ptr<ByteSource> source);
    const std::string& error() const { return error_; }

    const std::string& volumeId() const { return volumeId_; }  // trailing spaces removed
    bool joliet() const { return joliet_; }
    // Every file and directory below the root (not the root itself), parents before children.
    const std::vector<Entry>& entries() const { return entries_; }
    // An entry by path, ignoring case ("setup/setup.z"); null when missing.
    const Entry* find(const std::string& path) const;
    // A view of a file's bytes (valid while this Image lives).
    std::unique_ptr<ByteSource> openFile(const Entry& e);

private:
    bool readSector(std::uint32_t lba, std::uint8_t* out);
    bool walk(std::uint32_t lba, std::uint64_t size, const std::string& prefix, bool joliet, int depth);
    std::unique_ptr<ByteSource> file_;     // the image file
    std::unique_ptr<ByteSource> logical_;  // 2048-byte logical sectors (raw images: translated)
    std::string error_, volumeId_;
    bool joliet_ = false;
    std::vector<Entry> entries_;
};

}  // namespace d2k::formats::iso9660
