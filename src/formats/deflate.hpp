#pragma once
// zlib streams (RFC 1950 / 1951) for the workshop's packages (docs/workshop.md). Our own, not the optional zlib of
// formats/compress.hpp: every build can write them, the same input gives the same bytes on every platform, and the
// reader is made for hostile files: it never writes more than `size` bytes, and refuses a stream that is damaged,
// ends early, has a wrong checksum or anything behind it.
//
// The work is bounded too. A block costs time even when it is empty, so a stream that unpacks to N bytes may have at
// most maxDeflateBlocks(N) blocks of any kind. Ordinary compressors stay far below: zlib with its smallest memory
// setting ends a block after 126 bytes at the earliest, with the usual one after thousands. The website has the same
// rule (docs/workshop.md); change both or none.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace d2k::formats {

constexpr std::size_t maxDeflateBlocks(std::size_t size) { return 16 + size / 100; }
std::vector<std::uint8_t> packZlib(std::span<const std::uint8_t> data);
// True when `packed` is one complete stream of exactly `size` bytes. `out` is empty otherwise.
bool unpackZlib(std::span<const std::uint8_t> packed, std::size_t size, std::vector<std::uint8_t>& out);

}  // namespace d2k::formats
