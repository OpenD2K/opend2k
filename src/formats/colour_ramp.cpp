#include "formats/colour_ramp.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::formats {
namespace {

constexpr double kPi = 3.14159265358979323846;

// The original's COLOURS.BIN shade 8 of rows 0..7 (as RGB555 expanded; tested against the data file).
constexpr std::uint32_t kPreset[8] = {
    0x5A7394,  // Atreides
    0xD64A42,  // Harkonnen
    0x5A9473,  // Ordos
    0x73007B,  // Emperor
    0x848484,  // Fremen
    0x7B2910,  // Smugglers
    0x9C8408,  // Mercenaries
    0x8C6342,  // Sandworm
};

double toLinear(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double fromLinear(double c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055; }

struct Ok { double L, a, b; };
Ok linearToOk(double r, double g, double b) {
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}
void okToLinear(const Ok& o, double& r, double& g, double& b) {
    const double l = o.L + 0.3963377774 * o.a + 0.2158037573 * o.b;
    const double m = o.L - 0.1055613458 * o.a - 0.0638541728 * o.b;
    const double s = o.L - 0.0894841775 * o.a - 1.2914855480 * o.b;
    const double l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    r = 4.0767416621 * l3 - 3.3077115913 * m3 + 0.2309699292 * s3;
    g = -1.2684380046 * l3 + 2.6097574011 * m3 - 0.3413193965 * s3;
    b = -0.0041960863 * l3 - 0.7034186147 * m3 + 1.7076147010 * s3;
}
Ok rgbToOk(std::uint32_t rgb) {
    return linearToOk(toLinear((rgb >> 16 & 255) / 255.0), toLinear((rgb >> 8 & 255) / 255.0), toLinear((rgb & 255) / 255.0));
}
bool okInGamut(const Ok& o) {
    double r, g, b;
    okToLinear(o, r, g, b);
    constexpr double e = 0.0005;
    return r >= -e && r <= 1 + e && g >= -e && g <= 1 + e && b >= -e && b <= 1 + e;
}
std::uint32_t okToRgb(const Ok& o) {
    double r, g, b;
    okToLinear(o, r, g, b);
    auto q = [](double v) { return int(std::lround(std::clamp(fromLinear(std::clamp(v, 0.0, 1.0)), 0.0, 1.0) * 255.0)); };
    return packRgb(q(r), q(g), q(b));
}

// The shape of the original ramps (mean of Atreides, Harkonnen, Ordos, Emperor, Smugglers, Mercenaries):
// below shade 8 the lightness as a fraction of the base's, above it the fraction of the way to white;
// chroma as a fraction of the base's.
constexpr double kDark[8] = {0.409, 0.481, 0.590, 0.654, 0.718, 0.801, 0.864, 0.941};
constexpr double kLight[8] = {0.0, 0.081, 0.163, 0.283, 0.371, 0.465, 0.571, 0.685};
constexpr double kChroma[16] = {0.532, 0.686, 0.732, 0.836, 0.911, 0.980, 0.975, 1.044,
                                1.000, 0.992, 0.946, 0.911, 0.858, 0.835, 0.763, 0.636};

}  // namespace

std::uint32_t presetRgb(int p) { return kPreset[std::clamp(p, 0, 7)]; }

int nearestPreset(std::uint32_t rgb) {
    int best = 0;
    double bd = 1e9;
    for (int i = 0; i < 8; ++i) {
        const double d = colourDistance(rgb, kPreset[i]);
        if (d < bd) bd = d, best = i;
    }
    return best;
}

std::uint32_t hsvToRgb(float h, float s, float v) {
    h = std::fmod(h, 360.0f);
    if (h < 0) h += 360.0f;
    s = std::clamp(s, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);
    const float c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1)), m = v - c;
    float r = 0, g = 0, b = 0;
    const int sector = int(h / 60.0f) % 6;
    switch (sector) {
        case 0: r = c, g = x; break;
        case 1: r = x, g = c; break;
        case 2: g = c, b = x; break;
        case 3: g = x, b = c; break;
        case 4: r = x, b = c; break;
        default: r = c, b = x; break;
    }
    return packRgb(int(std::lround((r + m) * 255)), int(std::lround((g + m) * 255)), int(std::lround((b + m) * 255)));
}

void rgbToHsv(std::uint32_t rgb, float& h, float& s, float& v) {
    const float r = (rgb >> 16 & 255) / 255.0f, g = (rgb >> 8 & 255) / 255.0f, b = (rgb & 255) / 255.0f;
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    v = mx;
    s = mx <= 0 ? 0 : d / mx;
    if (d <= 0) return;  // grey: the hue is kept
    if (mx == r) h = 60.0f * std::fmod((g - b) / d, 6.0f);
    else if (mx == g) h = 60.0f * ((b - r) / d + 2);
    else h = 60.0f * ((r - g) / d + 4);
    if (h < 0) h += 360.0f;
}

Lab rgbToLab(std::uint32_t rgb) {
    const double r = toLinear((rgb >> 16 & 255) / 255.0), g = toLinear((rgb >> 8 & 255) / 255.0), b = toLinear((rgb & 255) / 255.0);
    const double X = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
    const double Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double Z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
    auto f = [](double t) { return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16) / 116; };
    const double fx = f(X), fy = f(Y), fz = f(Z);
    return {116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)};
}

double deltaE2000(const Lab& x, const Lab& y) {
    const double C1 = std::hypot(x.a, x.b), C2 = std::hypot(y.a, y.b), Cm = (C1 + C2) / 2;
    const double Cm7 = std::pow(Cm, 7), G = 0.5 * (1 - std::sqrt(Cm7 / (Cm7 + std::pow(25.0, 7))));
    const double a1 = (1 + G) * x.a, a2 = (1 + G) * y.a;
    const double c1 = std::hypot(a1, x.b), c2 = std::hypot(a2, y.b);
    auto hue = [](double b, double a) {
        if (a == 0 && b == 0) return 0.0;
        double h = std::atan2(b, a) * 180 / kPi;
        return h < 0 ? h + 360 : h;
    };
    const double h1 = hue(x.b, a1), h2 = hue(y.b, a2);
    const double dL = y.L - x.L, dC = c2 - c1;
    double dh = 0;
    if (c1 * c2 != 0) {
        dh = h2 - h1;
        if (dh > 180) dh -= 360;
        else if (dh < -180) dh += 360;
    }
    const double dH = 2 * std::sqrt(c1 * c2) * std::sin(dh * kPi / 360);
    const double Lm = (x.L + y.L) / 2, cm = (c1 + c2) / 2;
    double hm = h1 + h2;
    if (c1 * c2 != 0) {
        if (std::fabs(h1 - h2) <= 180) hm /= 2;
        else hm = (h1 + h2 < 360) ? (hm + 360) / 2 : (hm - 360) / 2;
    }
    const double T = 1 - 0.17 * std::cos((hm - 30) * kPi / 180) + 0.24 * std::cos(2 * hm * kPi / 180) +
                     0.32 * std::cos((3 * hm + 6) * kPi / 180) - 0.20 * std::cos((4 * hm - 63) * kPi / 180);
    const double dTheta = 30 * std::exp(-std::pow((hm - 275) / 25, 2));
    const double cm7 = std::pow(cm, 7), Rc = 2 * std::sqrt(cm7 / (cm7 + std::pow(25.0, 7)));
    const double Sl = 1 + 0.015 * std::pow(Lm - 50, 2) / std::sqrt(20 + std::pow(Lm - 50, 2));
    const double Sc = 1 + 0.045 * cm, Sh = 1 + 0.015 * cm * T;
    const double Rt = -std::sin(2 * dTheta * kPi / 180) * Rc;
    const double tl = dL / Sl, tc = dC / Sc, th = dH / Sh;
    return std::sqrt(tl * tl + tc * tc + th * th + Rt * tc * th);
}

double colourDistance(std::uint32_t a, std::uint32_t b) { return deltaE2000(rgbToLab(a), rgbToLab(b)); }

std::array<Rgba, 16> makeColourRamp(std::uint32_t rgb) {
    const Ok base = rgbToOk(rgb);
    const double C8 = std::hypot(base.a, base.b), hue = std::atan2(base.b, base.a);
    std::array<Rgba, 16> out{};
    for (int k = 0; k < 16; ++k) {
        if (k == 8) {
            out[8] = rgbToRgba(rgb);
            continue;
        }
        Ok o;
        o.L = k < 8 ? base.L * kDark[k] : base.L + (1 - base.L) * kLight[k - 8];
        double C = C8 * kChroma[k];
        o.a = C * std::cos(hue);
        o.b = C * std::sin(hue);
        for (int i = 0; i < 24 && !okInGamut(o); ++i) {  // keep the hue and lightness, lose chroma
            C *= 0.9;
            o.a = C * std::cos(hue);
            o.b = C * std::sin(hue);
        }
        out[std::size_t(k)] = rgbToRgba(okToRgb(o));
    }
    return out;
}

ColourProblem colourExtreme(std::uint32_t rgb) {
    const Lab l = rgbToLab(rgb);
    if (l.L < kMinColourL) return ColourProblem::TooDark;
    if (l.L > kMaxColourL) return ColourProblem::TooPale;
    if (std::hypot(l.a, l.b) < kMinColourChroma) return ColourProblem::TooGrey;
    return ColourProblem::None;
}

namespace {
int closestOther(std::uint32_t rgb, std::span<const std::uint32_t> others) {
    int at = -1;
    double best = kMinColourDistance;
    for (int i = 0; i < int(others.size()); ++i) {
        const double d = colourDistance(rgb, others[std::size_t(i)]);
        if (d < best) best = d, at = i;
    }
    return at;
}
}  // namespace

ColourVerdict checkCustomColour(std::uint32_t rgb, std::span<const std::uint32_t> others) {
    rgb &= 0xFFFFFF;
    ColourVerdict v;
    v.problem = colourExtreme(rgb);
    if (v.ok()) {
        v.closeTo = closestOther(rgb, others);
        if (v.closeTo >= 0) v.problem = ColourProblem::TooClose;
    }
    if (v.ok()) return v;
    // The nearest colour that passes: a search over lightness / chroma / hue offsets of the colour in LCh,
    // the smallest colour difference to the wish wins (ties: the first, so the result is deterministic).
    const Lab w = rgbToLab(rgb);
    const double C0 = std::hypot(w.a, w.b), h0 = std::atan2(w.b, w.a);
    std::uint32_t best = 0;
    double bd = 1e9;
    for (int dh = -90; dh <= 90; dh += 6)
        for (int dl = -40; dl <= 40; dl += 4)
            for (int dc = -30; dc <= 40; dc += 5) {
                const double L = std::clamp(w.L + dl, kMinColourL + 2, kMaxColourL - 2);
                const double C = std::max(C0 + dc, kMinColourChroma + 2);
                const double h = h0 + dh * kPi / 180;
                // LCh -> sRGB through XYZ would need the inverse; go through OKLab-free HSV search instead:
                // find the RGB nearest to (L, C, h) by bisecting the chroma into gamut.
                Lab t{L, C * std::cos(h), C * std::sin(h)};
                // Lab -> XYZ -> sRGB
                const double fy = (t.L + 16) / 116, fx = fy + t.a / 500, fz = fy - t.b / 200;
                auto inv = [](double f) { return f * f * f > 216.0 / 24389.0 ? f * f * f : (116 * f - 16) / (24389.0 / 27.0); };
                const double X = inv(fx) * 0.95047, Y = (t.L > 8 ? fy * fy * fy : t.L / (24389.0 / 27.0)), Z = inv(fz) * 1.08883;
                const double lr = 3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z;
                const double lg = -0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z;
                const double lb = 0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z;
                if (lr < -0.002 || lr > 1.002 || lg < -0.002 || lg > 1.002 || lb < -0.002 || lb > 1.002) continue;
                auto q = [](double c) { return int(std::lround(std::clamp(fromLinear(std::clamp(c, 0.0, 1.0)), 0.0, 1.0) * 255)); };
                const std::uint32_t cand = packRgb(q(lr), q(lg), q(lb));
                if (colourExtreme(cand) != ColourProblem::None || closestOther(cand, others) >= 0) continue;
                const double d = colourDistance(cand, rgb);
                if (d < bd) bd = d, best = cand;
            }
    v.suggestion = best;
    return v;
}

}  // namespace d2k::formats
