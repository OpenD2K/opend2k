#include "render/haze_noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <future>
#include <memory>
#include <mutex>

namespace d2k::render {

namespace {

std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
std::uint32_t hashCell(int x, int y, std::uint32_t seed) {
    return mix32(std::uint32_t(x) * 0x8da6b343U ^ std::uint32_t(y) * 0xd8163841U ^ seed);
}
int wrapI(int v, int p) {
    v %= p;
    return v < 0 ? v + p : v;
}
float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// 256 unit vectors (the gradient noise's lattice gradients).
const std::array<float, 512>& unitTable() {
    static const std::array<float, 512> t = [] {
        std::array<float, 512> a{};
        for (int i = 0; i < 256; ++i) {
            const float ang = (float(i) + 0.5f) * (6.2831853f / 256.0f);
            a[std::size_t(i) * 2] = std::cos(ang);
            a[std::size_t(i) * 2 + 1] = std::sin(ang);
        }
        return a;
    }();
    return t;
}

// Gradient noise (quintic fade) on a lattice that repeats every p cells; about -0.7 .. 0.7.
float gnoise(float x, float y, int p, std::uint32_t seed) {
    const float xf = std::floor(x), yf = std::floor(y);
    const int x0 = wrapI(int(xf), p), y0 = wrapI(int(yf), p), x1 = (x0 + 1) % p, y1 = (y0 + 1) % p;
    const float fx = x - xf, fy = y - yf;
    const std::array<float, 512>& T = unitTable();
    auto grad = [&](int cx, int cy, float dx, float dy) {
        const std::size_t k = std::size_t(hashCell(cx, cy, seed) >> 24) * 2;
        return T[k] * dx + T[k + 1] * dy;
    };
    const float a = grad(x0, y0, fx, fy), b = grad(x1, y0, fx - 1, fy), c = grad(x0, y1, fx, fy - 1),
                d = grad(x1, y1, fx - 1, fy - 1);
    const float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

// fbm over the tile (u, v in tiles): `oct` octaves from `base` cells per tile, amplitude x gain per octave.
// ridge 0 = plain (about -1 .. 1), 1 = ridged (thin crests where the noise crosses zero; about -1 .. 1).
float fbm(float u, float v, int base, int oct, float gain, std::uint32_t seed, float ridge = 0) {
    float s = 0, a = 1, norm = 0;
    int p = base;
    for (int k = 0; k < oct; ++k) {
        const float n = gnoise(u * float(p) + 0.31f * float(k), v * float(p) + 0.57f * float(k), p, seed + std::uint32_t(k) * 0x9E3779B9U);
        const float plain = n * 1.6f, crest = 1.0f - std::min(1.0f, std::abs(n) * 3.4f) * 2.0f;
        s += a * (plain + (crest - plain) * ridge);
        norm += a;
        a *= gain;
        p *= 2;
    }
    return s / norm;
}

// Cell noise: the squared distance (cells) to the nearest of the jittered points, one per cell, p cells per tile;
// *id = that point's hash.
float cellDist2(float x, float y, int p, std::uint32_t seed, std::uint32_t* id = nullptr) {
    const float xf = std::floor(x), yf = std::floor(y);
    const int cx = int(xf), cy = int(yf);
    float best = 9;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const std::uint32_t h = hashCell(wrapI(cx + i, p), wrapI(cy + j, p), seed);
            const float px = float(cx + i) + (float(h & 0xFFFF) + 0.5f) / 65536.0f;
            const float py = float(cy + j) + (float((h >> 16) & 0xFFFF) + 0.5f) / 65536.0f;
            const float d = (px - x) * (px - x) + (py - y) * (py - y);
            if (d < best) {
                best = d;
                if (id) *id = mix32(h ^ 0x5bd1e995U);
            }
        }
    return best;
}
// Round domes on the cell noise, softly merged: 1 at a point, falling to 0 about 0.8 cells away; `k` sets how
// sharp the creases between neighbouring domes are (a log-sum-exp union of the points' bumps; high = sharp).
float domes(float u, float v, int p, std::uint32_t seed, float k) {
    const float x = u * float(p), y = v * float(p);
    const float xf = std::floor(x), yf = std::floor(y);
    const int cx = int(xf), cy = int(yf);
    float sum = 0;
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const std::uint32_t h = hashCell(wrapI(cx + i, p), wrapI(cy + j, p), seed);
            const float px = float(cx + i) + (float(h & 0xFFFF) + 0.5f) / 65536.0f;
            const float py = float(cy + j) + (float((h >> 16) & 0xFFFF) + 0.5f) / 65536.0f;
            sum += std::exp(-k * ((px - x) * (px - x) + (py - y) * (py - y)));
        }
    return 1.0f - std::min(1.0f, -std::log(sum) / k * 1.55f);
}

// height (any range) -> the n x n RGBA8 texture: the height normalised to mean 0.5 and the given spread, its
// slopes by central differences on the wrapped grid, `aux` (0..1) in alpha.
std::vector<std::uint8_t> pack(std::vector<float>& h, const std::vector<float>& aux, int n, float spread) {
    double m = 0, q = 0;
    for (float x : h) m += x;
    m /= double(h.size());
    for (float x : h) q += (x - m) * (x - m);
    const float k = spread / float(std::max(1e-6, std::sqrt(q / double(h.size()))));
    for (float& x : h) x = 0.5f + (x - float(m)) * k;
    std::vector<std::uint8_t> px(std::size_t(n) * n * 4);
    auto at = [&](int i, int j) { return h[std::size_t(wrapI(j, n)) * n + std::size_t(wrapI(i, n))]; };
    auto code = [](float s) { return std::uint8_t(std::clamp(std::lround(128.0f + s * (127.0f / HazeNoise::kSlopeRange)), 1L, 255L)); };
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const std::size_t o = (std::size_t(j) * n + std::size_t(i)) * 4;
            px[o] = std::uint8_t(std::clamp(std::lround(at(i, j) * 255.0f), 0L, 255L));
            px[o + 1] = code((at(i + 1, j) - at(i - 1, j)) * (float(n) * 0.5f));
            px[o + 2] = code((at(i, j + 1) - at(i, j - 1)) * (float(n) * 0.5f));
            px[o + 3] = std::uint8_t(std::clamp(std::lround(aux[std::size_t(j) * n + std::size_t(i)] * 255.0f), 0L, 255L));
        }
    return px;
}

HazeNoise bake() {
    HazeNoise out;
    {
        // cloud: soft billows. A slow warp bends everything (no straight lattice lines); a smooth fbm gives the
        // masses, two octaves of softly merged round domes the puffy tops with gentle folds between them.
        const int n = HazeNoise::kCloudSize;
        std::vector<float> h(std::size_t(n) * n), aux(std::size_t(n) * n);
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const float u = (float(i) + 0.5f) / float(n), v = (float(j) + 0.5f) / float(n);
                const float wu = fbm(u, v, 2, 3, 0.5f, 101), wv = fbm(u, v, 2, 3, 0.5f, 202);
                const float uu = u + 0.10f * wu, vv = v + 0.10f * wv;
                const float body = fbm(uu, vv, 3, 4, 0.45f, 303);
                const float d = 0.6f * domes(uu, vv, 4, 404, 3.5f) + 0.4f * domes(uu + 0.02f * wv, vv - 0.02f * wu, 9, 505, 4.5f);
                h[std::size_t(j) * n + std::size_t(i)] = 0.5f * body + 0.8f * (d - 0.5f);
                aux[std::size_t(j) * n + std::size_t(i)] = std::clamp(0.5f + 0.5f * fbm(u, v, 2, 4, 0.5f, 707), 0.0f, 1.0f);
            }
        out.cloud = pack(h, aux, n, 0.19f);
    }
    {
        // wisp: strands. Mostly a plain fbm with weight on the fine octaves, a quarter ridged (thin crests);
        // alpha: specks - soft dots on a third of the points of a fine cell noise, of random size and brightness.
        const int n = HazeNoise::kWispSize;
        std::vector<float> h(std::size_t(n) * n), aux(std::size_t(n) * n);
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const float u = (float(i) + 0.5f) / float(n), v = (float(j) + 0.5f) / float(n);
                const float wu = fbm(u, v, 3, 2, 0.5f, 111), wv = fbm(u, v, 3, 2, 0.5f, 222);
                const float uu = u + 0.03f * wu, vv = v + 0.03f * wv;
                h[std::size_t(j) * n + std::size_t(i)] = 0.75f * fbm(uu, vv, 4, 6, 0.55f, 333) + 0.25f * fbm(uu, vv, 4, 4, 0.5f, 444, 1.0f);
                std::uint32_t id = 0;
                const float d2 = cellDist2(u * 44.0f, v * 44.0f, 44, 555, &id);
                float s = 0;
                if ((id & 0xFF) < 84) {
                    const float r = 0.16f + 0.2f * float((id >> 8) & 0xFF) / 255.0f;  // radius (cells)
                    s = (1.0f - smooth(0.0f, r * r, d2)) * (0.45f + 0.55f * float((id >> 16) & 0xFF) / 255.0f);
                }
                aux[std::size_t(j) * n + std::size_t(i)] = s;
            }
        out.wisp = pack(h, aux, n, 0.19f);
    }
    return out;
}

// The one bake: started by the first hazeNoisePrewarm() / hazeNoise() on a worker thread.
std::shared_future<std::shared_ptr<const HazeNoise>>& job() {
    static std::shared_future<std::shared_ptr<const HazeNoise>> f;
    return f;
}

}  // namespace

void hazeNoisePrewarm() {
    static std::once_flag once;
    std::call_once(once, [] { job() = std::async(std::launch::async, [] { return std::make_shared<const HazeNoise>(bake()); }).share(); });
}

const HazeNoise& hazeNoise() {
    hazeNoisePrewarm();
    return *job().get();
}

std::vector<std::uint8_t> hazeNoiseHalf(const std::vector<std::uint8_t>& px, int n) {
    const int m = std::max(1, n / 2);
    std::vector<std::uint8_t> out(std::size_t(m) * m * 4);
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i)
            for (int c = 0; c < 4; ++c) {
                const std::size_t a = (std::size_t(2 * j) * n + std::size_t(2 * i)) * 4 + std::size_t(c);
                const std::size_t b = a + std::size_t(n) * 4;
                out[(std::size_t(j) * m + std::size_t(i)) * 4 + std::size_t(c)] =
                    std::uint8_t((int(px[a]) + int(px[a + 4]) + int(px[b]) + int(px[b + 4]) + 2) / 4);
            }
    return out;
}

}  // namespace d2k::render
