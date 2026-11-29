// zlib compression for the multiplayer file transfer (formats/compress.hpp).

#include "formats/compress.hpp"

#ifdef D2K_HAVE_ZLIB
#include <zlib.h>
#endif

namespace d2k::formats {

bool deflateZlib(const std::uint8_t* data, std::size_t n, std::vector<std::uint8_t>& out) {
#ifdef D2K_HAVE_ZLIB
    uLongf len = compressBound(static_cast<uLong>(n));
    out.resize(len);
    if (compress2(out.data(), &len, data, static_cast<uLong>(n), 6) != Z_OK || len >= n) {
        out.clear();
        return false;
    }
    out.resize(len);
    return true;
#else
    (void)data;
    (void)n;
    out.clear();
    return false;
#endif
}

}  // namespace d2k::formats
