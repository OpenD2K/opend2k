#include "formats/deflate.hpp"

#include <algorithm>
#include <array>
#include <queue>

namespace d2k::formats {
namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;

constexpr u16 kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr u8 kLengthBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr u16 kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                               8193, 12289, 16385, 24577};
constexpr u8 kDistBits[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr u8 kCodeOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

u32 adler32(std::span<const u8> data) {
    u32 a = 1, b = 0;
    for (std::size_t i = 0; i < data.size();) {
        const auto end = std::min(data.size(), i + 5552);
        for (; i < end; ++i) b += a += data[i];
        a %= 65521;
        b %= 65521;
    }
    return b << 16 | a;
}

u32 reversed(u32 v, int bits) {
    u32 r = 0;
    for (; bits > 0; --bits, v >>= 1) r = r << 1 | (v & 1);
    return r;
}

// ---- writing ------------------------------------------------------------------------------------------------------

class Writer {
public:
    explicit Writer(std::vector<u8>& out) : out_(out) {}
    void bits(u32 v, int n) {
        hold_ |= std::uint64_t(v) << count_;
        for (count_ += n; count_ >= 8; count_ -= 8, hold_ >>= 8) out_.push_back(u8(hold_));
    }
    void align() {
        if (count_ > 0) bits(0, 8 - count_);
    }

private:
    std::vector<u8>& out_;
    std::uint64_t hold_ = 0;
    int count_ = 0;
};

struct Code {
    std::vector<u8> length;
    std::vector<u16> code;  // bit-reversed, ready to send

    // Huffman lengths of at most `limit` bits. At least two symbols get a code, as zlib's own reader wants it.
    Code(std::vector<u32> count, int limit) : length(count.size()), code(count.size()) {
        for (std::size_t i = 0, used = std::size_t(std::count_if(count.begin(), count.end(), [](u32 n) { return n > 0; })); used < 2; ++i)
            if (!count[i]) count[i] = 1, ++used;
        while (!measure(count, limit))
            for (u32& n : count) if (n) n = (n + 1) / 2;  // flatter counts, a flatter tree
        std::array<u32, 17> next{};
        std::array<u32, 17> per{};
        for (u8 n : length) ++per[n];
        per[0] = 0;
        for (int i = 1; i < 17; ++i) next[std::size_t(i)] = (next[std::size_t(i - 1)] + per[std::size_t(i - 1)]) << 1;
        for (std::size_t i = 0; i < length.size(); ++i)
            if (length[i]) code[i] = u16(reversed(next[length[i]]++, length[i]));
    }

private:
    bool measure(const std::vector<u32>& count, int limit) {
        struct Node {
            std::uint64_t weight;
            int id;
            bool operator>(const Node& o) const { return weight != o.weight ? weight > o.weight : id > o.id; }
        };
        std::priority_queue<Node, std::vector<Node>, std::greater<>> heap;
        std::vector<int> parent(count.size() * 2, -1);
        for (std::size_t i = 0; i < count.size(); ++i) if (count[i]) heap.push({count[i], int(i)});
        int id = int(count.size());
        while (heap.size() > 1) {
            const Node a = heap.top();
            heap.pop();
            const Node b = heap.top();
            heap.pop();
            parent[std::size_t(a.id)] = parent[std::size_t(b.id)] = id;
            heap.push({a.weight + b.weight, id++});
        }
        for (std::size_t i = 0; i < count.size(); ++i) {
            int n = 0;
            if (count[i]) for (int p = parent[i]; p >= 0; p = parent[std::size_t(p)]) ++n;
            if (n > limit) return false;
            length[i] = u8(n);
        }
        return true;
    }
};

struct Token {
    u16 length, dist;  // dist 0: `length` is a literal
};

int lengthSymbol(int n) { return int(std::upper_bound(std::begin(kLengthBase), std::end(kLengthBase), n) - std::begin(kLengthBase)) - 1; }
int distSymbol(int n) { return int(std::upper_bound(std::begin(kDistBase), std::end(kDistBase), n) - std::begin(kDistBase)) - 1; }

void writeBlock(Writer& w, const std::vector<Token>& tokens, bool last) {
    std::vector<u32> lits(286), dists(30);
    ++lits[256];
    for (const Token& t : tokens) {
        if (!t.dist) ++lits[t.length];
        else ++lits[std::size_t(257 + lengthSymbol(t.length))], ++dists[std::size_t(distSymbol(t.dist))];
    }
    const Code lit(std::move(lits), 15), dist(std::move(dists), 15);
    int nl = 286, nd = 30;
    while (nl > 257 && !lit.length[std::size_t(nl - 1)]) --nl;
    while (nd > 1 && !dist.length[std::size_t(nd - 1)]) --nd;
    // The code lengths, run-length coded: {symbol, extra value}.
    std::vector<u8> all(lit.length.begin(), lit.length.begin() + nl);
    all.insert(all.end(), dist.length.begin(), dist.length.begin() + nd);
    std::vector<std::pair<int, int>> runs;
    for (std::size_t i = 0; i < all.size();) {
        std::size_t n = 1;
        while (i + n < all.size() && all[i + n] == all[i]) ++n;
        std::size_t left = n;
        if (all[i] == 0) {
            for (; left >= 11; left -= std::min<std::size_t>(left, 138)) runs.push_back({18, int(std::min<std::size_t>(left, 138)) - 11});
            if (left >= 3) runs.push_back({17, int(left) - 3}), left = 0;
        } else {
            runs.push_back({all[i], 0});
            for (--left; left >= 3; left -= std::min<std::size_t>(left, 6)) runs.push_back({16, int(std::min<std::size_t>(left, 6)) - 3});
        }
        for (; left > 0; --left) runs.push_back({all[i], 0});
        i += n;
    }
    std::vector<u32> counts(19);
    for (const auto& r : runs) ++counts[std::size_t(r.first)];
    const Code lens(std::move(counts), 7);
    int nc = 19;
    while (nc > 4 && !lens.length[kCodeOrder[nc - 1]]) --nc;
    w.bits(last ? 1 : 0, 1);
    w.bits(2, 2);
    w.bits(u32(nl - 257), 5);
    w.bits(u32(nd - 1), 5);
    w.bits(u32(nc - 4), 4);
    for (int i = 0; i < nc; ++i) w.bits(lens.length[kCodeOrder[i]], 3);
    const auto put = [&](const Code& c, int s) { w.bits(c.code[std::size_t(s)], c.length[std::size_t(s)]); };
    for (const auto& [s, extra] : runs) {
        put(lens, s);
        if (s >= 16) w.bits(u32(extra), s == 16 ? 2 : s == 17 ? 3 : 7);
    }
    for (const Token& t : tokens) {
        if (!t.dist) {
            put(lit, t.length);
            continue;
        }
        const int l = lengthSymbol(t.length), d = distSymbol(t.dist);
        put(lit, 257 + l);
        w.bits(u32(t.length - kLengthBase[l]), kLengthBits[l]);
        put(dist, d);
        w.bits(u32(t.dist - kDistBase[d]), kDistBits[d]);
    }
    put(lit, 256);
}

// Hash chains over the last 32 KiB with one step of lazy matching.
class Matcher {
public:
    explicit Matcher(std::span<const u8> d) : d_(d), head_(1u << 15, -1), prev_(kWindow, -1) {}
    void add(std::size_t at) {
        if (at + 3 > d_.size()) return;
        int& h = head_[hash(at)];
        prev_[at % kWindow] = h;
        h = int(at);
    }
    Token best(std::size_t at) const {
        Token t{0, 0};
        if (at + 3 > d_.size()) return t;
        const std::size_t most = std::min<std::size_t>(258, d_.size() - at);
        int steps = 96;
        for (int p = head_[hash(at)]; p >= 0 && at - std::size_t(p) <= kWindow && steps-- > 0; p = prev_[std::size_t(p) % kWindow]) {
            const u8 *a = d_.data() + p, *b = d_.data() + at;
            if (t.length && a[t.length] != b[t.length]) continue;
            std::size_t n = 0;
            while (n < most && a[n] == b[n]) ++n;
            if (n > t.length && n >= 3) t = {u16(n), u16(at - std::size_t(p))};
            if (n == most) break;
        }
        return t;
    }

private:
    static constexpr std::size_t kWindow = 32768 - 1;
    std::size_t hash(std::size_t i) const { return ((d_[i] | u32(d_[i + 1]) << 8 | u32(d_[i + 2]) << 16) * 0x9E3779B1u) >> 17; }
    std::span<const u8> d_;
    std::vector<int> head_, prev_;
};

// ---- reading ------------------------------------------------------------------------------------------------------

class Reader {
public:
    explicit Reader(std::span<const u8> in) : in_(in) {}
    void fill() {
        while (count_ <= 56) {
            // Past the end zeros go in, and are counted: over() tells when one of them was used.
            if (at_ < in_.size()) hold_ |= std::uint64_t(in_[at_]) << count_;
            else ++missing_;
            ++at_;
            count_ += 8;
        }
    }
    u32 peek(int n) const { return u32(hold_ & ((std::uint64_t(1) << n) - 1)); }
    void drop(int n) { hold_ >>= n, count_ -= n; }
    u32 take(int n) {
        fill();
        const u32 v = peek(n);
        drop(n);
        return v;
    }
    void align() { drop(count_ & 7); }
    bool over() const { return missing_ * 8 > std::size_t(count_); }
    // Bytes not used yet (after align).
    std::size_t left() const { return over() ? 0 : std::size_t(count_ / 8) - missing_ + (in_.size() > at_ ? in_.size() - at_ : 0); }

private:
    std::span<const u8> in_;
    std::size_t at_ = 0, missing_ = 0;
    std::uint64_t hold_ = 0;
    int count_ = 0;
};

// Canonical decoding: a table for the first kFast bits, a walk over the longer codes.
class Table {
public:
    // False for a set of lengths that is no code. As in zlib a set with one code of one bit is fine.
    bool set(std::span<const u8> lengths, bool allowEmpty) {
        count_.fill(0);
        for (u8 n : lengths) ++count_[n];
        const bool empty = count_[0] == lengths.size();
        count_[0] = 0;
        int left = 1;
        std::size_t codes = 0;
        for (int i = 1; i <= 15; ++i) {
            left = left * 2 - int(count_[std::size_t(i)]);
            if (left < 0) return false;
            codes += count_[std::size_t(i)];
        }
        if (left > 0 && !(allowEmpty && (empty || (codes == 1 && count_[1] == 1)))) return false;
        std::array<u16, 17> at{};
        for (std::size_t i = 1; i < 16; ++i) at[i + 1] = u16(at[i] + count_[i]);
        symbol_.assign(codes, 0);
        for (std::size_t s = 0; s < lengths.size(); ++s) if (lengths[s]) symbol_[at[lengths[s]]++] = u16(s);
        fast_.fill(0);
        u32 code = 0;
        std::size_t index = 0;
        for (int n = 1; n <= kFast; ++n, code <<= 1)
            for (u16 k = 0; k < count_[std::size_t(n)]; ++k, ++code, ++index)
                for (u32 i = reversed(code, n); i < (1u << kFast); i += 1u << n) fast_[i] = u16(symbol_[index] << 4 | n);
        return true;
    }
    int read(Reader& r) const {
        const u16 f = fast_[r.peek(kFast)];
        if (f) {
            r.drop(f & 15);
            return f >> 4;
        }
        const u32 bits = r.peek(15);
        int code = 0, first = 0, index = 0;
        for (int n = 1; n <= 15; ++n) {
            code |= int(bits >> (n - 1) & 1);
            const int count = count_[std::size_t(n)];
            if (code - count < first) {
                r.drop(n);
                return symbol_[std::size_t(index + code - first)];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

private:
    static constexpr int kFast = 10;
    std::array<u16, 16> count_{};
    std::vector<u16> symbol_;
    std::array<u16, 1 << kFast> fast_{};
};

bool readCodes(Reader& r, Table& lit, Table& dist) {
    const auto nl = r.take(5) + 257, nd = r.take(5) + 1, nc = r.take(4) + 4;
    if (nl > 286 || nd > 30) return false;
    std::array<u8, 19> order{};
    for (u32 i = 0; i < nc; ++i) order[kCodeOrder[i]] = u8(r.take(3));
    Table lens;
    if (!lens.set(order, false)) return false;
    std::vector<u8> all;
    while (all.size() < nl + nd) {
        r.fill();
        const int s = lens.read(r);
        if (s < 0 || r.over()) return false;
        if (s < 16) {
            all.push_back(u8(s));
            continue;
        }
        if (s == 16 && all.empty()) return false;
        const u8 v = s == 16 ? all.back() : u8(0);
        const u32 n = s == 16 ? 3 + r.take(2) : s == 17 ? 3 + r.take(3) : 11 + r.take(7);
        if (all.size() + n > nl + nd) return false;
        all.insert(all.end(), n, v);
    }
    const std::span<const u8> view(all);
    return all[256] && lit.set(view.first(nl), true) && dist.set(view.subspan(nl), true);
}

// The codes of block type 1, always the same.
struct FixedTables {
    Table lit, dist;
    FixedTables() {
        std::array<u8, 288> l{};
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        std::array<u8, 32> d{};
        d.fill(5);
        lit.set(l, false);
        dist.set(d, false);
    }
};

bool inflate(Reader& r, std::size_t size, std::vector<u8>& out) {
    static const FixedTables fixed;
    Table ownLit, ownDist;
    std::size_t blocks = 0;
    for (bool last = false; !last;) {
        if (++blocks > maxDeflateBlocks(size)) return false;
        last = r.take(1);
        const u32 type = r.take(2);
        if (type == 3 || r.over()) return false;
        if (type == 0) {
            r.align();
            const u32 n = r.take(16);
            if (r.take(16) != (n ^ 0xffff) || r.over() || n > size - out.size()) return false;
            for (u32 i = 0; i < n; ++i) out.push_back(u8(r.take(8)));
            if (r.over()) return false;
            continue;
        }
        if (type == 2 && !readCodes(r, ownLit, ownDist)) return false;
        const Table &lit = type == 1 ? fixed.lit : ownLit, &dist = type == 1 ? fixed.dist : ownDist;
        for (;;) {
            r.fill();
            const int s = lit.read(r);
            if (s < 0 || r.over()) return false;
            if (s < 256) {
                if (out.size() == size) return false;
                out.push_back(u8(s));
                continue;
            }
            if (s == 256) break;
            if (s > 285) return false;
            const std::size_t n = kLengthBase[s - 257] + r.peek(kLengthBits[s - 257]);
            r.drop(kLengthBits[s - 257]);
            r.fill();
            const int d = dist.read(r);
            if (d < 0 || d > 29) return false;
            const std::size_t back = kDistBase[d] + r.peek(kDistBits[d]);
            r.drop(kDistBits[d]);
            if (r.over() || back > out.size() || n > size - out.size()) return false;
            const std::size_t at = out.size();
            out.resize(at + n);
            for (std::size_t i = 0; i < n; ++i) out[at + i] = out[at + i - back];
        }
    }
    return out.size() == size;
}

}  // namespace

std::vector<std::uint8_t> packZlib(std::span<const std::uint8_t> data) {
    std::vector<u8> out{0x78, 0x9c};
    Writer w(out);
    Matcher m(data);
    std::vector<Token> tokens;
    constexpr std::size_t kBlock = 32768;
    tokens.reserve(kBlock);
    std::size_t at = 0;
    Token now = m.best(0);
    while (at < data.size()) {
        m.add(at);
        const Token next = now.length < 64 ? m.best(at + 1) : Token{0, 0};
        if (now.length >= 3 && next.length <= now.length) {
            tokens.push_back(now);
            for (std::size_t i = 1; i < now.length; ++i) m.add(at + i);
            at += now.length;
            now = m.best(at);
        } else {
            tokens.push_back({data[at++], 0});
            now = next;
        }
        if (tokens.size() == kBlock && at < data.size()) {
            writeBlock(w, tokens, false);
            tokens.clear();
        }
    }
    writeBlock(w, tokens, true);
    w.align();
    const u32 sum = adler32(data);
    for (int i = 3; i >= 0; --i) out.push_back(u8(sum >> (8 * i)));
    return out;
}

bool unpackZlib(std::span<const std::uint8_t> packed, std::size_t size, std::vector<std::uint8_t>& out) {
    out.clear();
    // The method, a window of at most 32 KiB, no preset dictionary.
    if (packed.size() < 8 || (packed[0] & 15) != 8 || packed[0] >> 4 > 7 || (packed[0] * 256 + packed[1]) % 31 || (packed[1] & 32)) return false;
    // One byte unpacks to at most 1032: a small file can't ask for much memory.
    if (size / 1032 > packed.size()) return false;
    out.reserve(size);
    Reader r(packed.subspan(2));
    bool ok = inflate(r, size, out);
    if (ok) {
        r.align();
        ok = r.left() == 4;
        u32 sum = 0;
        for (int i = 0; ok && i < 4; ++i) sum = sum << 8 | r.take(8);
        ok = ok && sum == adler32(out);
    }
    if (!ok) out = {};
    return ok;
}

}  // namespace d2k::formats
