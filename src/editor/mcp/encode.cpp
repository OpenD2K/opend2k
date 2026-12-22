#include "editor/mcp/encode.hpp"

#include "formats/compress.hpp"

#include <cmath>
#include <cstdio>

namespace d2k::editor::mcp {

std::string quote(std::string_view s) { return formats::json::quote(s); }

std::string dump(const formats::json::Value& v) {
    using formats::json::Value;
    switch (v.kind) {
    case Value::Null: return "null";
    case Value::Bool: return v.b ? "true" : "false";
    case Value::Number: {
        if (std::isfinite(v.num) && v.num == std::floor(v.num) && std::fabs(v.num) < 9e15) {
            char b[32];
            std::snprintf(b, sizeof b, "%lld", static_cast<long long>(v.num));
            return b;
        }
        char b[40];
        std::snprintf(b, sizeof b, "%.17g", v.num);
        return b;
    }
    case Value::String: return quote(v.str);
    case Value::Array: {
        std::string o = "[";
        for (std::size_t i = 0; i < v.arr.size(); ++i) o += (i ? "," : "") + dump(v.arr[i]);
        return o + "]";
    }
    case Value::Object: {
        std::string o = "{";
        bool first = true;
        for (const auto& [k, x] : v.obj) {
            o += (first ? "" : ",") + quote(k) + ":" + dump(x);
            first = false;
        }
        return o + "}";
    }
    }
    return "null";
}

std::string base64(const std::vector<std::uint8_t>& b) {
    static const char* const t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve((b.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 2 < b.size(); i += 3) {
        const std::uint32_t v = std::uint32_t(b[i]) << 16 | std::uint32_t(b[i + 1]) << 8 | b[i + 2];
        o += t[v >> 18], o += t[(v >> 12) & 63], o += t[(v >> 6) & 63], o += t[v & 63];
    }
    if (i + 1 == b.size()) {
        const std::uint32_t v = std::uint32_t(b[i]) << 16;
        o += t[v >> 18], o += t[(v >> 12) & 63], o += "==";
    } else if (i + 2 == b.size()) {
        const std::uint32_t v = std::uint32_t(b[i]) << 16 | std::uint32_t(b[i + 1]) << 8;
        o += t[v >> 18], o += t[(v >> 12) & 63], o += t[(v >> 6) & 63], o += '=';
    }
    return o;
}

namespace {
std::uint32_t crc32(const std::uint8_t* p, std::size_t n, std::uint32_t c = 0) {
    static std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            t[i] = v;
        }
        return t;
    }();
    c = ~c;
    for (std::size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}
void put32(std::vector<std::uint8_t>& o, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) o.push_back(std::uint8_t(v >> s));
}
void chunk(std::vector<std::uint8_t>& o, const char* type, const std::vector<std::uint8_t>& data) {
    put32(o, std::uint32_t(data.size()));
    const std::size_t at = o.size();
    o.insert(o.end(), type, type + 4);
    o.insert(o.end(), data.begin(), data.end());
    put32(o, crc32(o.data() + at, data.size() + 4));
}
// A zlib stream of stored blocks (the fallback without zlib).
std::vector<std::uint8_t> storedZlib(const std::vector<std::uint8_t>& raw) {
    std::vector<std::uint8_t> o{0x78, 0x01};
    std::size_t i = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - i);
        o.push_back(i + n == raw.size() ? 1 : 0);
        o.push_back(std::uint8_t(n)), o.push_back(std::uint8_t(n >> 8));
        o.push_back(std::uint8_t(~n)), o.push_back(std::uint8_t(~n >> 8));
        o.insert(o.end(), raw.begin() + std::ptrdiff_t(i), raw.begin() + std::ptrdiff_t(i + n));
        i += n;
    } while (i < raw.size());
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
    put32(o, b << 16 | a);
    return o;
}
}  // namespace

std::vector<std::uint8_t> encodePng(int w, int h, const std::vector<std::uint8_t>& pixels, const std::vector<std::array<std::uint8_t, 3>>& palette) {
    std::vector<std::uint8_t> o{0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<std::uint8_t> ihdr;
    put32(ihdr, std::uint32_t(w));
    put32(ihdr, std::uint32_t(h));
    ihdr.insert(ihdr.end(), {8, 3, 0, 0, 0});  // 8 bits, indexed colour
    chunk(o, "IHDR", ihdr);
    std::vector<std::uint8_t> plte;
    for (const auto& c : palette) plte.insert(plte.end(), c.begin(), c.end());
    chunk(o, "PLTE", plte);
    std::vector<std::uint8_t> raw;
    raw.reserve(std::size_t(w + 1) * std::size_t(h));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);  // filter: none
        raw.insert(raw.end(), pixels.begin() + std::ptrdiff_t(y) * w, pixels.begin() + std::ptrdiff_t(y + 1) * w);
    }
    std::vector<std::uint8_t> z;
    if (!formats::deflateZlib(raw.data(), raw.size(), z)) z = storedZlib(raw);
    chunk(o, "IDAT", z);
    chunk(o, "IEND", {});
    return o;
}

}  // namespace d2k::editor::mcp
