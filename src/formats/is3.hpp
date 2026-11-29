#pragma once
// InstallShield 3 compressed archive (".Z", e.g. SETUP/SETUP.Z on the original Dune 2000 CD):
// reader + extractor for the CD import (platform/cd_import.*). Layout worked out from the file
// itself (docs/formats.md "InstallShield 3 .Z"); all numbers little endian:
//   header (255 bytes): u32 0x8C655D13 signature, u16 @0x0C file count, u32 @0x12 archive size,
//     u32 @0x29 directory table offset, u32 @0x2D its size, u16 @0x31 directory count,
//     u32 @0x33 file table offset, u32 @0x37 its size;
//   directory entry: u16 files, u16 entry size, u16 name length, name ("DUNE\Data"), padding;
//   file entry: u8 0, u16 directory index, u32 size, u32 compressed size, u32 data offset,
//     u16 DOS date, u16 DOS time, u32 attributes, u16 entry size, u32 0, u8 name length @0x1D, name @0x1E;
//   file data: one PKWARE DCL "implode" stream per file (decoded with third_party/blast).
// No SDL; plain file I/O. open() throws std::runtime_error on malformed archives.

#include "formats/byte_source.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace d2k::formats::is3 {

constexpr std::uint32_t kSignature = 0x8C655D13;

struct File {
    std::string path;  // '/'-separated: "DUNE/Data/bin/VARS.BIN" (the directory's own spelling)
    std::uint16_t dir = 0;
    std::uint32_t size = 0, compressedSize = 0;
    std::uint32_t offset = 0;
    std::uint16_t dosDate = 0, dosTime = 0;
    std::uint32_t attributes = 0;
};

struct Archive {
    std::uint64_t size = 0;             // archive size from the header
    std::vector<std::string> dirs;      // '/'-separated ("" = the archive root)
    std::vector<File> files;            // in table order
    std::uint64_t compressedTotal() const;
};

// True when `src` starts with the IS3 signature.
bool isArchive(ByteSource& src);
Archive open(ByteSource& src);

// One file's bytes (decompressed). Throws std::runtime_error on a corrupt stream or size mismatch.
std::vector<std::uint8_t> readFile(ByteSource& src, const File& file);

// Decodes one PKWARE DCL "implode" stream (blast). Throws std::runtime_error when it is corrupt.
std::vector<std::uint8_t> explode(const std::uint8_t* data, std::size_t size, std::size_t expected = 0);

}  // namespace d2k::formats::is3
