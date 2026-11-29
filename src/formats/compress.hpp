#pragma once
// Compression for the multiplayer file transfer (net/file_transfer.hpp): zlib streams. A build without zlib
// (D2K_HAVE_ZLIB off, e.g. Windows without it) sends stored data instead; every build inflates (stb's decoder).

#include <cstddef>
#include <cstdint>
#include <vector>

namespace d2k::formats {

// zlib-compresses `n` bytes into `out`; false when this build has no zlib or the data does not shrink (send stored).
bool deflateZlib(const std::uint8_t* data, std::size_t n, std::vector<std::uint8_t>& out);
// Inflates a zlib stream that must give exactly `rawSize` bytes (formats/zip_reader.cpp).
bool inflateZlib(const std::uint8_t* data, std::size_t n, std::size_t rawSize, std::vector<std::uint8_t>& out);

}  // namespace d2k::formats
