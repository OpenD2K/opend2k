// Small insignia drawn from paths, at the same scale as their UI panel.
// Submit one batch per badge, including the raised rim.
#include "platform/award_icon.hpp"

#include "platform/ui.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace d2k::platform::awards {
namespace {
using Point = SDL_FPoint;
struct Die {
    SDL_FRect bounds;
    SDL_FColor colour;
    std::vector<SDL_Vertex> vertices;
    void v(float x, float y) { vertices.push_back({{bounds.x + x * bounds.w / 64, bounds.y + y * bounds.h / 64}, colour, {}}); }
    void tri(Point a, Point b, Point c) {
        v(a.x, a.y);
        v(b.x, b.y);
        v(c.x, c.y);
    }
    void box(float x, float y, float w, float h) {
        tri({x, y}, {x + w, y}, {x, y + h});
        tri({x + w, y}, {x + w, y + h}, {x, y + h});
    }
    void line(Point a, Point b, float weight = 3.2f) {
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float k = weight * .5f / std::max(.01f, std::hypot(dx, dy));
        const float nx = -dy * k, ny = dx * k;
        Point p{a.x + nx, a.y + ny}, q{a.x - nx, a.y - ny}, s{b.x + nx, b.y + ny}, t{b.x - nx, b.y - ny};
        tri(p, q, s);
        tri(s, q, t);
    }
    void path(std::initializer_list<Point> points, float weight = 3.2f) {
        auto p = *points.begin();
        for (auto q : points) {
            line(p, q, weight);
            p = q;
        }
    }
    void circle(float x, float y, float r, float weight = 0) {
        Point p{x + r, y};
        for (int i = 1; i <= 24; ++i) {
            const float a = i * (6.2831853f / 24);
            Point q{x + r * std::cos(a), y + r * std::sin(a)};
            if (weight)
                line(p, q, weight);
            else
                tri({x, y}, p, q);
            p = q;
        }
    }
    void diamond(float x, float y, float r) {
        tri({x, y - r}, {x + r, y}, {x, y + r});
        tri({x, y - r}, {x, y + r}, {x - r, y});
    }
    void star(float x, float y, float r) {
        auto p = [&](int i) {
            const float a = (i - 2.5f) * .62831853f;
            const float d = i % 2 ? .48f * r : r;
            return Point{x + d * std::cos(a), y + d * std::sin(a)};
        };
        for (int i = 0; i < 10; ++i) tri({x, y}, p(i), p(i + 1));
    }
    void shield() { path({{32, 51}, {19, 39}, {16, 20}, {32, 15}, {48, 20}, {45, 39}, {32, 51}}, 3); }
    void tank(float x, float y) {
        box(x - 11, y - 1, 22, 6);
        box(x - 6, y - 7, 11, 6);
        box(x + 3, y - 6, 12, 2.7f);
    }
    void crystal(float x, float y, float k) {
        tri({x - 6 * k, y}, {x - 3 * k, y - 14 * k}, {x + 1 * k, y});
        tri({x, y}, {x + 4 * k, y - 9 * k}, {x + 6 * k, y});
    }
    void glyph(Award id) {
        switch (id) {
        case Award::Atreides:
            tri({11, 22}, {28, 26}, {33, 43});
            tri({53, 22}, {36, 26}, {31, 43});
            path({{32, 42}, {32, 19}, {39, 21}}, 4);
            diamond(32, 45, 5);
            break;
        case Award::Harkonnen:
            path({{13, 16}, {17, 29}, {32, 32}, {47, 29}, {51, 16}}, 4);
            tri({21, 27}, {43, 27}, {32, 51});
            box(28, 42, 8, 6);
            break;
        case Award::Ordos:
            path({{42, 24}, {35, 18}, {22, 20}, {19, 27}, {24, 32}, {39, 33}, {44, 38}, {39, 45}, {24, 46}, {17, 40}}, 4.5f);
            tri({47, 28}, {35, 25}, {43, 17});
            break;
        case Award::Emperor:
            path({{32, 50}, {21, 44}, {15, 27}, {22, 18}, {32, 14}, {42, 18}, {49, 27}, {43, 44}, {32, 50}}, 3);
            tri({21, 24}, {31, 28}, {28, 32});
            tri({43, 24}, {33, 28}, {36, 32});
            diamond(32, 36, 5);
            box(28, 42, 8, 2);
            break;
        case Award::Hard:
            star(32, 27, 15);
            path({{20, 41}, {32, 48}, {44, 41}}, 4);
            break;
        case Award::YourHouse:
            path({{21, 49}, {21, 15}, {45, 22}, {21, 27}});
            tri({27, 29}, {50, 33}, {27, 40});
            break;
        case Award::Full:
            box(13, 27, 22, 10);
            box(36, 23, 9, 14);
            box(43, 31, 7, 6);
            circle(21, 41, 4);
            circle(40, 41, 4);
            crystal(25, 26, .8f);
            break;
        case Award::Convoy:
            for (float x : {18.f, 32.f, 46.f}) {
                box(x - 5, 24, 10, 14);
                box(x - 3, 18, 6, 4);
                box(x - 4, 40, 8, 4);
            }
            break;
        case Award::Spice:
            crystal(29, 46, 2);
            crystal(42, 46, 1.1f);
            box(18, 47, 28, 2);
            break;
        case Award::Fortune:
            crystal(23, 44, 1.2f);
            crystal(33, 44, 2.1f);
            crystal(44, 44, 1.35f);
            box(16, 46, 32, 3);
            break;
        case Award::Power:
            tri({35, 12}, {18, 35}, {34, 35});
            tri({29, 52}, {46, 28}, {30, 28});
            break;
        case Award::Port:
            path({{15, 45}, {15, 32}, {32, 19}, {49, 32}, {49, 45}}, 3);
            tri({32, 24}, {26, 38}, {38, 38});
            box(30, 38, 4, 8);
            break;
        case Award::Builder:
            box(14, 39, 36, 6);
            box(17, 31, 30, 6);
            box(22, 23, 20, 6);
            box(29, 15, 6, 6);
            break;
        case Award::Walls:
            for (float y : {21.f, 37.f}) {
                box(17, y, 14, 6);
                box(33, y, 14, 6);
            }
            box(14, 29, 8, 6);
            box(24, 29, 16, 6);
            box(42, 29, 8, 6);
            break;
        case Award::Army:
            tank(30, 39);
            for (float x : {22.f, 32.f, 42.f}) diamond(x, 23, 4);
            break;
        case Award::Elite:
            for (float y : {16.f, 25.f, 34.f}) path({{18, y + 8}, {32, y}, {46, y + 8}}, 4);
            break;
        case Award::Palace:
            path({{19, 41}, {15, 23}, {25, 31}, {32, 17}, {39, 31}, {49, 23}, {45, 41}, {19, 41}});
            box(20, 45, 24, 3);
            diamond(32, 33, 3);
            break;
        case Award::Engineer:
            path({{29, 47}, {29, 33}, {22, 28}, {22, 19}, {29, 24}, {36, 24}, {42, 18}, {42, 28}, {35, 33}, {35, 47}, {29, 47}}, 3);
            break;
        case Award::Sabotage:
            circle(29, 36, 12, 4);
            path({{33, 25}, {37, 18}, {41, 22}, {45, 16}}, 3);
            diamond(47, 15, 3);
            break;
        case Award::Deviate:
            tank(31, 40);
            path({{19, 28}, {25, 21}, {36, 19}, {43, 25}}, 3);
            tri({46, 29}, {36, 27}, {45, 19});
            break;
        case Award::Worm:
            circle(32, 31, 16, 3);
            circle(32, 31, 7, 2.5f);
            for (int i = 0; i < 9; ++i) {
                const float a = i * .698132f, x = std::cos(a), y = std::sin(a);
                tri({32 + 15 * x - 3 * y, 31 + 15 * y + 3 * x}, {32 + 15 * x + 3 * y, 31 + 15 * y - 3 * x},
                    {32 + 9 * x, 31 + 9 * y});
            }
            break;
        case Award::Meals:
            path({{12, 34}, {18, 42}, {32, 48}, {46, 42}, {52, 34}}, 4);
            path({{25, 27}, {32, 35}, {39, 27}}, 4);
            box(30, 14, 4, 18);
            break;
        case Award::PlayAs:
            path({{16, 24}, {46, 24}, {38, 16}}, 4);
            path({{48, 39}, {18, 39}, {26, 47}}, 4);
            break;
        case Award::Community:
            for (float x : {20.f, 44.f}) {
                circle(x, 27, 4);
                box(x - 4, 33, 8, 9);
            }
            circle(32, 23, 5);
            box(27, 30, 10, 15);
            break;
        case Award::Win:
            path({{22, 18}, {42, 18}, {40, 31}, {32, 37}, {24, 31}, {22, 18}}, 3.5f);
            path({{21, 21}, {14, 21}, {16, 28}, {24, 31}});
            path({{43, 21}, {50, 21}, {48, 28}, {40, 31}});
            box(30, 36, 4, 10);
            box(23, 45, 18, 3);
            break;
        case Award::Houses:
            for (float x : {23.f, 39.f})
                for (float y : {23.f, 39.f}) diamond(x, y, 7);
            break;
        case Award::Outnumbered:
            for (float x : {20.f, 32.f, 44.f}) diamond(x, 23, 5);
            star(32, 39, 11);
            break;
        case Award::Rush:
            circle(32, 34, 14, 3);
            box(27, 13, 10, 4);
            path({{32, 23}, {32, 34}, {40, 38}}, 3.5f);
            break;
        case Award::Hold:
            shield();
            box(25, 29, 14, 5);
            break;
        case Award::Untouched:
            shield();
            path({{23, 31}, {30, 38}, {41, 25}}, 4);
            break;
        case Award::Coop:
            star(23, 29, 11);
            star(41, 29, 11);
            path({{22, 40}, {32, 46}, {42, 40}}, 3);
            break;
        case Award::Multiplayer:
            path({{19, 45}, {46, 18}}, 4);
            path({{45, 45}, {18, 18}}, 4);
            path({{15, 34}, {29, 48}});
            path({{35, 48}, {49, 34}});
            break;
        case Award::Original:
            for (int i = 0; i < 5; ++i) {
                box(15 + 6 * i, 17 + 5 * i, 6, 5);
                box(15 + 5 * i, 21 + 6 * i, 5, 6);
            }
            box(15, 21, 5, 23);
            box(15, 41, 12, 4);
            box(28, 37, 15, 4);
            break;
        case Award::Enhanced:
            diamond(28, 33, 14);
            box(17, 32, 22, 3);
            diamond(44, 22, 6);
            diamond(43, 42, 4);
            break;
        case Award::Reimagined:
            circle(39, 23, 7);
            path({{13, 40}, {26, 26}, {37, 41}, {45, 32}, {51, 40}});
            box(18, 44, 28, 3);
            break;
        case Award::Classic:
            path({{32, 14}, {48, 23}, {48, 41}, {32, 50}, {16, 41}, {16, 23}, {32, 14}}, 3);
            path({{16, 23}, {32, 32}, {48, 23}}, 3);
            box(30.5f, 31, 3, 18);
            break;
        case Award::Count:
            break;
        }
    }
};
} // namespace

void drawBadge(Ui& ui, SDL_FRect box, Award id, bool earned) {
    constexpr SDL_FColor crests[]{{.39f, .79f, 1, 1}, {1, .44f, .24f, 1}, {.45f, .94f, .65f, 1}, {.83f, .63f, 1, 1}};
    const SDL_FColor gold{1, .8f, .42f, 1}, steel{.67f, .60f, .51f, 1};
    const SDL_FColor ink = !earned ? steel : int(id) < 4 ? crests[int(id)] : gold;
    Die d{box, {}, {}};
    d.vertices.reserve(448);
    constexpr Point rim[]{{32, 2}, {55, 14}, {59, 36}, {48, 53}, {32, 62}, {16, 53}, {5, 36}, {9, 14}};
    for (int i = 0; i < 8; ++i) {
        const auto p = rim[i], q = rim[(i + 1) % 8];
        d.colour = !earned ? SDL_FColor{.14f, .12f, .10f, 1} : SDL_FColor{.26f, .18f, .11f, 1};
        d.tri({32, 32}, p, q);
        d.colour = ink;
        const float f = earned ? (p.y < 38 ? .90f : .52f) : .42f;
        d.colour.r *= f;
        d.colour.g *= f;
        d.colour.b *= f;
        d.line(p, q, earned ? 2.3f : 1.4f);
    }
    d.colour = ink;
    d.glyph(id);
    if (earned) {
        d.colour = {1, .91f, .58f, 1};
        d.diamond(32, 56, 2.7f);
    }
    SDL_RenderGeometry(ui.renderer(), nullptr, d.vertices.data(), int(d.vertices.size()), nullptr, 0);
}

} // namespace d2k::platform::awards
