// The ally call wheel and route drawing. Only the local projection, input and
// feedback live here. NetSession sends map coordinates exclusively to teammates.
#include "platform/session.hpp"
#include "platform/audio.hpp"
#include "platform/gamepad_bindings.hpp"
#include "platform/net_game.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"
#include "formats/aud.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::platform {
namespace {
using net::PingKind;
using render::tr;
constexpr float tau = ping::turn;
using P = SDL_FPoint;

const char* callName(PingKind kind) {
    switch (kind) {
    case PingKind::Attack:
        return tr("Attack here");
    case PingKind::Defend:
        return tr("Defend here");
    case PingKind::Danger:
        return tr("Danger");
    case PingKind::Look:
        return tr("Look here");
    case PingKind::Build:
        return tr("Build here");
    case PingKind::Retreat:
        return tr("Retreat");
    case PingKind::Route:
        return tr("Follow this route");
    default:
        return tr("Map ping");
    }
}

Colour callColour(PingKind kind) {
    switch (kind) {
    case PingKind::Attack:
        return {255, 104, 79, 255};
    case PingKind::Defend:
        return {94, 194, 255, 255};
    case PingKind::Danger:
        return {255, 187, 64, 255};
    case PingKind::Look:
        return {246, 232, 161, 255};
    case PingKind::Build:
        return {105, 229, 160, 255};
    case PingKind::Retreat:
        return {227, 155, 255, 255};
    default:
        return {255, 222, 152, 255};
    }
}

// Short two-note calls, kept out of the announcer channel. Plain pings retain the chat cue.
const formats::AudClip& signalFor(PingKind kind) {
    static const auto clips = [] {
        constexpr std::array<std::array<float, 2>, 8> notes{
            {{554, 554}, {587, 880}, {659, 494}, {987, 932}, {784, 880}, {494, 622}, {784, 392}, {523, 784}}};
        std::array<formats::AudClip, notes.size()> out{};
        for (std::size_t k = 1; k < notes.size(); ++k) {
            auto& clip = out[k];
            clip.sampleRate = 24000;
            for (int i = 0; i < 7200; ++i) {
                float value = 0;
                for (int n = 0; n < 2; ++n) {
                    const float t = float(i) / clip.sampleRate - n * 0.091f;
                    if (t <= 0) continue;
                    const float a = tau * notes[k][n] * t;
                    const float env = std::min(t * 250, 1.0f) * std::exp(-t * 21) * std::min(1.0f, (7199 - i) / 400.f);
                    value += env * (std::sin(a) + 0.21f * std::sin(a * 2.013f));
                }
                clip.samples.push_back(std::int16_t(value * 15200));
            }
        }
        return out;
    }();
    return clips[static_cast<std::size_t>(kind)];
}
}  // namespace

void Session::showPing(NetPing p) {
    // Limit expensive pulsing rings independently of the longer-lived calls.
    const auto kind = p.mark.kind;
    const bool simple = kind == PingKind::Point;
    const Uint64 now = p.since;
    const auto same = [&](const NetPing& q) { return (q.mark.kind == PingKind::Point) == simple; };
    if (std::count_if(netPings_.begin(), netPings_.end(), same) >= 64)
        netPings_.erase(std::find_if(netPings_.begin(), netPings_.end(), same));
    const bool remote = net_ && net_->session && p.player != net_->session->localPlayer();
    const bool fresh = std::none_of(netPings_.begin(), netPings_.end(),
                                    [&](const NetPing& q) { return q.player == p.player && q.mark.kind == kind && now < q.since + 1200; });
    if (remote && fresh) {
        const auto who = pingName(p.player);
        coopNotice(simple ? render::trf("%s pinged the map", who.c_str()) : who + "  ·  " + callName(kind), 4600);
    }
    netPings_.push_back(std::move(p));
    if (cfg_.split && remote) return;  // (the sender's half plays it, on the same loudspeaker)
    if (!audio_ || !audio_->ok() || !sfxVolume() || (lastPingSound_ && now < lastPingSound_ + (simple ? 240 : 90))) return;
    lastPingSound_ = now;
    if (simple) {
        uiSound("S_CHATMSG");
        return;
    }
    for (int i = Audio::kChannels - 1; i > 0; --i) {
        if (audio_->channelBusy(i) && i > 1) continue;
        audio_->startChannel(i, &signalFor(kind), -2, sfxVolume(), 64);
        break;
    }
}

bool Session::mapPingsAvailable() const { return humanPingsAvailable() || allyOrdersAvailable(); }

bool Session::humanPingsAvailable() const {
    if (!world_ || !net_ || !net_->session || !settings_.showPartnerAwareness || chatOpen_ || paused_ || cheatsOpen_ || netBoard_ ||
        result_ != SessionResult::None || myEndState() != game::GameEnd::None)
        return false;
    const auto& ns = *net_->session;
    if (ns.state() != net::NetSession::State::Running) return false;
    for (int i = 0; i < int(ns.start().players.size()); ++i)
        if (ns.alliedPlayer(i) && !ns.leftGame(i)) return true;
    return false;
}

bool Session::pingMapPosition(float x, float y, float& wx, float& wy, bool& radar) const {
    float rx = x, ry = y;
    if (classicUi()) toGame(rx, ry);
    radar = coopRadarPoint(rx, ry, wx, wy);
    if (!radar) {
        if (!toBattlefield(x, y)) return false;
        screenToWorld(x, y, wx, wy, false);
    }
    return wx >= 0 && wy >= 0 && wx < world_->width() * 32 && wy < world_->height() * 32;
}

bool Session::pingTarget(float x, float y, net::PingPoint& point, bool& radar) const {
    float wx = 0, wy = 0;
    if (!pingMapPosition(x, y, wx, wy, radar) || wx >= 32768 || wy >= 32768) return false;
    point = {std::int16_t(wx), std::int16_t(wy)};
    return true;
}

bool Session::startPing(PingSource source, float x, float y, SDL_Scancode key) {
    PingGesture g;
    if (leftDown_ || dragging_ || minimapDrag_ || !mapPingsAvailable()) return false;
    // V, long-press on the minimap or the command ring. Alt is reserved
    // for the existing gestures when a human ally can receive a ping.
    if (!humanPingsAvailable()) return source != PingSource::Alt && openAllyOrders(x, y);
    if (!pingTarget(x, y, g.anchor, g.radar)) return source != PingSource::Alt && openAllyOrders(x, y);
    if (source == PingSource::Alt && !g.radar) {
        // Option+click already means force move, transfer, rally or repeat in the relevant contexts.
        if (anyUnitSelected() || placingType_ >= 0 || cursorMode_ || attackMoveArmed_ || rallyArmed_) return false;
        const auto& me = world_->sides()[static_cast<std::size_t>(playerSide_)];
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i))
            if (me.buildings[static_cast<std::size_t>(i)].selected) return false;
    }
    g.source = source;
    g.key = key;
    g.since = SDL_GetTicks();
    g.x = x;
    g.y = y;
    g.stroke.begin(g.anchor);
    ping_ = std::move(g);
    return true;
}

bool Session::openPingWheel(float x, float y, bool pad) { return startPing(pad ? PingSource::Pad : PingSource::Touch, x, y); }

void Session::movePingWheel(float x, float y) {
    if (ping_.source == PingSource::Pad) {
        if (std::hypot(x, y) > 0.5f) ping_.choice = ping::slice(x, y, 0.5f);
        return;
    }
    const float dx = x - ping_.x, dy = y - ping_.y;
    const float k = std::max(0.7f, gamepadUiScale());
    if (!ping_.drawing) {
        ping_.choice = ping::slice(dx, dy, 13 * k);
        return;
    }
    if (!ping_.dragged && std::hypot(dx, dy) < 4 * k) return;
    net::PingPoint point;
    bool radar = false;
    if (pingTarget(x, y, point, radar) && radar == ping_.radar) {
        ping_.dragged = true;
        ping_.stroke.add(point);
    }
}

void Session::stepPingWheel(int delta) {
    auto it = std::find(ping::sectors.begin(), ping::sectors.end(), ping_.choice);
    const int i = it == ping::sectors.end() ? (delta > 0 ? -1 : 0) : int(it - ping::sectors.begin());
    ping_.choice = ping::sectors[std::size_t((i + delta + 6) % 6)];
}

void Session::finishPingWheel(bool confirm) {
    auto g = std::move(ping_);
    ping_ = {};
    if (!confirm || g.source == PingSource::None) return;
    const bool quick = (g.source == PingSource::Key || g.source == PingSource::Alt) && SDL_GetTicks() - g.since < ping::holdMs;
    if (!g.drawing && g.source == PingSource::Alt && (quick || g.choice == PingKind::Point)) return;
    if (!g.drawing && !quick && g.choice == PingKind::Point && openAllyOrders(g.x, g.y)) return;
    const auto mark = g.drawing ? g.stroke.mark() : net::PingMark{quick ? PingKind::Point : g.choice};
    coopPing(g.anchor.x, g.anchor.y, mark);
}

bool Session::handlePingEvent(const SDL_Event& ev) {
    const bool active = ping_.source != PingSource::None;
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || (active && !mapPingsAvailable())) {
        ping_ = {};
        return false;
    }
    if (ev.type == SDL_EVENT_KEY_DOWN) {
        if (ev.key.repeat) return active && ev.key.scancode == ping_.key;
        if (active) {
            ping_ = {};
            if (ev.key.key == SDLK_ESCAPE) return true;
        }
        const bool alt = ev.key.scancode == SDL_SCANCODE_LALT || ev.key.scancode == SDL_SCANCODE_RALT;
        if (alt && (ev.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL))) return false;
        if (!alt && resolveKey(ev.key.scancode, ev.key.mod, keyContext()) != KeyAction::PingMap) return false;
        float x = mouseX_, y = mouseY_;
        if (classicUi() && gameW_ && gameH_) {
            x = present_.x + rawMouseX_ * present_.w / gameW_;
            y = present_.y + rawMouseY_ * present_.h / gameH_;
        }
        return startPing(alt ? PingSource::Alt : PingSource::Key, x, y, ev.key.scancode);
    }
    if (ev.type == SDL_EVENT_KEY_UP && active && ping_.key == ev.key.scancode) {
        if (!ping_.drawing) finishPingWheel(true);  // button-up finishes a stroke even after the modifier is released
        return true;
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (ev.button.button != SDL_BUTTON_LEFT) {
            ping_ = {};
            return active && ev.button.button == SDL_BUTTON_RIGHT;
        }
        const bool key = ping_.source == PingSource::Key;
        const bool alt = ping_.source == PingSource::Alt || (SDL_GetModState() & SDL_KMOD_ALT);
        const auto sc = ping_.key;
        ping_ = {};
        if ((!key && !alt) || !humanPingsAvailable() || !startPing(key ? PingSource::Key : PingSource::Alt, ev.button.x, ev.button.y, sc)) return false;
        ping_.drawing = true;
        return true;
    }
    if (!active || ping_.source == PingSource::Pad || ping_.source == PingSource::Touch) return false;
    if (ev.type == SDL_EVENT_MOUSE_MOTION) {
        if (ping_.source == PingSource::Alt && !ping_.drawing && !ping_.radar && overUi(ev.motion.x, ev.motion.y)) ping_ = {};
        else movePingWheel(ev.motion.x, ev.motion.y);
        return false;  // keep normal cursor tracking, with no press fed into map selection
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT && ping_.drawing) {
        movePingWheel(ev.button.x, ev.button.y);
        finishPingWheel(true);
        return true;
    }
    return false;
}

namespace {
// Batch all strokes into triangles. Widths remain legible on Retina at
// both zoom extremes and the symbol still identifies a call without colour.
struct Ink {
    std::vector<SDL_Vertex> v;
    void tri(P a, P b, P c, Colour colour) {
        const SDL_FColor t{colour.r / 255.f, colour.g / 255.f, colour.b / 255.f, colour.a / 255.f};
        v.push_back({a, t, {}});
        v.push_back({b, t, {}});
        v.push_back({c, t, {}});
    }
    void line(P a, P b, float w, Colour c) {
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float f = w * 0.5f / std::max(0.01f, std::hypot(dx, dy));
        const float x = dy * f, y = -dx * f;
        const P p{a.x + x, a.y + y}, q{a.x - x, a.y - y}, r{b.x - x, b.y - y}, s{b.x + x, b.y + y};
        tri(p, q, r, c);
        tri(p, r, s, c);
    }
    static P polar(P p, float r, float a) { return {p.x + r * std::sin(a), p.y - r * std::cos(a)}; }
    void arc(P p, float r, float R, Colour c, float a = 0, float b = tau, int n = 28) {
        P q = polar(p, r, a), s = polar(p, R, a);
        for (int i = 1; i <= n; ++i) {
            const float t = a + (b - a) * (float(i) / n);
            P u = polar(p, r, t), w = polar(p, R, t);
            tri(q, s, w, c);
            if (r > 0) tri(q, w, u, c);
            q = u;
            s = w;
        }
    }
    void icon(P p, PingKind kind, float r, Colour c) {
        auto at = [&](float x, float y) { return P{p.x + r * x, p.y + r * y}; };
        auto path = [&](std::initializer_list<P> pts, float w = 0.18f) {
            for (auto i = pts.begin() + 1; i < pts.end(); ++i) line(at((i - 1)->x, (i - 1)->y), at(i->x, i->y), r * w, c);
        };
        switch (kind) {
        case PingKind::Attack:
            arc(p, .55f * r, .73f * r, c);
            for (int j = 0; j < 4; ++j) line(polar(p, .35f * r, j * tau / 4), polar(p, r, j * tau / 4), .18f * r, c);
            arc(p, 0, .13f * r, c);
            break;
        case PingKind::Defend:
            path({{-.78f, -.58f},
                  {0, -.87f},
                  {.78f, -.58f},
                  {.66f, .23f},
                  {.48f, .54f},
                  {0, .91f},
                  {-.48f, .54f},
                  {-.66f, .23f},
                  {-.78f, -.64f}},
                 .2f);
            tri(at(0, -.54f), at(.42f, -.37f), at(0, .52f), c);
            tri(at(.42f, -.37f), at(.34f, .19f), at(0, .52f), c);
            break;
        case PingKind::Danger:
            path({{-.96f, .75f}, {0, -.91f}, {.96f, .75f}, {-1.02f, .75f}}, .19f);
            path({{0, -.29f}, {0, .18f}}, .21f);
            arc(at(0, .43f), 0, .12f * r, c);
            break;
        case PingKind::Look:
            path({{-1, 0}, {-.47f, -.47f}, {0, -.6f}, {.47f, -.47f}, {1, 0}, {.47f, .47f}, {0, .6f}, {-.47f, .47f}, {-1, 0}});
            arc(p, 0, .31f * r, c);
            break;
        case PingKind::Build:
            path({{-.77f, .87f},
                  {-.77f, -.73f},
                  {-.33f, -.73f},
                  {-.33f, -.3f},
                  {.29f, -.3f},
                  {.29f, -.73f},
                  {.77f, -.73f},
                  {.77f, .8f},
                  {-.83f, .8f}},
                 .19f);
            path({{-.18f, .76f}, {-.18f, .2f}, {.18f, .2f}, {.18f, .76f}}, .16f);
            break;
        case PingKind::Retreat:
            for (float dy : {-.71f, .01f}) path({{-.8f, dy}, {0, .69f + dy}, {.8f, dy}}, .28f);
            break;
        default:
            arc(p, .65f * r, .8f * r, c);
            arc(p, 0, .29f * r, c);
            break;
        }
    }
    void draw(SDL_Renderer* renderer) {
        if (!v.empty()) SDL_RenderGeometry(renderer, nullptr, v.data(), int(v.size()), nullptr, 0);
    }
};

void arrow(Ink& ink, const std::vector<P>& path, float k, Colour c) {
    if (path.size() < 2) return;
    const auto tip = path.back();
    auto prev = tip;
    for (std::size_t i = path.size() - 1; i > 0; --i) {
        prev = path[i - 1];
        if (std::hypot(tip.x - prev.x, tip.y - prev.y) > 10 * k) break;
    }
    const float a = std::atan2(tip.x - prev.x, prev.y - tip.y);
    for (bool edge : {true, false}) {
        const auto col = edge ? Colour{20, 12, 8, c.a} : c;
        const float w = edge ? 6.6f * k : 3.8f * k;
        for (std::size_t j = 1; j < path.size(); ++j) {
            ink.line(path[j - 1], path[j], w, col);
            ink.arc(path[j - 1], 0, w * .5f, col, 0, tau, 8);
        }
        const float h = (edge ? 18 : 15) * k;
        ink.tri(Ink::polar(tip, edge ? 4 * k : 1 * k, a), Ink::polar(tip, -h, a - .56f), Ink::polar(tip, -h, a + .56f), col);
    }
}
}  // namespace

void Session::drawPingWheel(Ui& ui) {
    if (!mapPingsAvailable() || (ping_.source == PingSource::Pad && !gamepadInput_)) {
        ping_ = {};
        return;
    }
    const bool mouse = ping_.source == PingSource::Alt || ping_.source == PingSource::Key;
    if (ping_.drawing || (mouse && SDL_GetTicks() - ping_.since < ping::holdMs)) return;
    Ui::ModernScope modern(ui, true);
    const float k = std::min({gamepadUiScale(), outH_ / 244.f, outW_ / 224.f});
    if (k <= 0) return;
    const auto choice = ping_.choice;
    const auto accent = callColour(choice);
    const P anchor{ping_.x, ping_.y};
    const P p{std::clamp(anchor.x, 106 * k, outW_ - 106 * k), std::clamp(anchor.y, 100 * k, outH_ - 138 * k)};
    Ink ink;
    if (std::hypot(anchor.x - p.x, anchor.y - p.y) > 6 * k) {
        ink.line(p, anchor, 4 * k, {23, 15, 12, 240});
        ink.line(p, anchor, 1.5f * k, accent);
        ink.arc(anchor, 3 * k, 6 * k, accent);
    }
    ink.arc(p, 0, 94 * k, {14, 10, 9, 214}, 0, tau, 84);
    ink.arc(p, 91 * k, 92 * k, {184, 143, 87, 220}, 0, tau, 84);
    for (int i = 0; i < 6; ++i) {
        const float a = i * tau / 6, d = tau / 12 - .019f;
        const auto kind = ping::sectors[std::size_t(i)];
        const auto colour = callColour(kind);
        const bool hot = kind == choice;
        ink.arc(p, 33 * k, 88 * k, hot ? colour : Colour{64, 47, 37, 231}, a - d, a + d, 16);
        ink.arc(p, 85 * k, 88 * k, colour, a - d, a + d, 16);
        ink.icon(Ink::polar(p, 61 * k, a), kind, (hot ? 17 : 14) * k, hot ? Colour{32, 20, 13, 255} : colour);
    }
    ink.arc(p, 28 * k, 30 * k, accent);
    ink.icon(p, choice, 13 * k, accent);
    ink.draw(r_);
    float ts = 16 * k / std::max(1.0f, ui.textHeight(1));
    std::string label = choice == PingKind::Point && ping_.source != PingSource::Alt && allyOrdersAvailable()
                            ? tr("Ally orders") : callName(choice);
    if (ping_.source == PingSource::Pad) {
        label = padButtonName(settings_.pad[PadAction::Confirm].button) + "  " + label + "    " +
                padButtonName(settings_.pad[PadAction::Cancel].button) + "  " + tr("Cancel");
    }
    ts *= std::min(1.f, 182 * k / std::max(1.f, ui.textWidth(label, ts)));
    const float w = ui.textWidth(label, ts) + 22 * k;
    const SDL_FRect tag{p.x - w / 2, p.y + 97 * k, w, 28 * k};
    ui.fill(tag, {21, 14, 10, 238});
    ui.fill({tag.x, tag.y, w, 1.5f * k}, accent);
    ui.text(label, p.x, tag.y + (tag.h - ui.textHeight(ts)) * 0.5f, accent, ts, Align::Centre);
}

// Map and radar share exactly the same projected route and endpoint.
// The map adds the caller's name. Minimap symbols stay a constant size.
void Session::drawPingMarks(Ui* ui, const std::function<bool(float, float, float&, float&)>& project, float scale) {
    if (!settings_.showPartnerAwareness || (netPings_.empty() && !ping_.drawing)) return;
    const auto now = SDL_GetTicks();
    const float k = ui ? (classicUi() ? 1.f : std::max(1.f, Ui::bodyScaleFor(outW_, outH_))) : std::max(1.f, scale);
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    Ink paths, ink;
    auto route = [&](net::PingPoint start, const std::vector<net::PingPoint>& trail, Colour colour) {
        std::vector<P> path;
        P pos{};
        if (project(start.x, start.y, pos.x, pos.y)) path.push_back(pos);
        for (auto pt : trail) {
            if (project(pt.x, pt.y, pos.x, pos.y)) {
                if (path.empty() || pos.x != path.back().x || pos.y != path.back().y) path.push_back(pos);
            } else {
                arrow(paths, path, (ui ? 1.f : .44f) * k, colour);
                path.clear();
            }
        }
        arrow(paths, path, (ui ? 1.f : .44f) * k, colour);
    };
    struct Label {
        P at;
        int player;
        Colour c;
    };
    std::vector<Label> labels;
    // On a small radar several calls can land within a single glyph. Prefer
    // the newest one at its true location and quiet the pulse on its neighbours.
    std::vector<P> occupied;
    for (auto it = netPings_.rbegin(); it != netPings_.rend(); ++it) {
        const NetPing& q = *it;
        const float t = float(now - q.since) * .001f;
        const float fade = std::clamp(ping::lifeMs * .001f - t, 0.f, 1.f);
        if (fade <= 0) continue;
        const auto base = pingColour(q.player);
        const auto alpha = Uint8(255 * fade);
        // A dark house still needs a readable route on a shadowed building.
        auto lit = [](Uint8 channel) { return Uint8((channel * 2 + 255) / 3); };
        const Colour team{lit(base.r), lit(base.g), lit(base.b), alpha};
        const auto kind = q.mark.kind;
        if (kind == PingKind::Route) route({std::int16_t(q.x), std::int16_t(q.y)}, q.mark.trail, team);
        P p{};
        if (!project(q.x, q.y, p.x, p.y)) continue;
        if (ui && (p.x < -160 * k || p.y < -60 * k || p.x > viewW_ + 160 * k || p.y > viewH_ + 86 * k)) continue;
        const bool point = kind == PingKind::Point || kind == PingKind::Route;
        Colour marker = point ? team : callColour(kind);
        marker.a = alpha;
        const float disk = (point ? (ui ? 5.f : 3.f) : (ui ? 14.f : 7.5f)) * k;
        bool pulse = true;
        if (!ui) {
            float nearest = 100.f;
            for (P other : occupied) nearest = std::min(nearest, std::hypot(other.x - p.x, other.y - p.y) / k);
            if (nearest < (point ? 9.f : 14.f)) continue;
            pulse = nearest > 25.f;
            occupied.push_back(p);
        }
        const float phase = std::fmod(t * 1.15f, 1.f);
        const float radius = disk + (ui ? 30 : 8) * k * phase;
        if (pulse) ink.arc(p, radius, radius + 1.8f * k, {marker.r, marker.g, marker.b, Uint8(210 * (1 - phase) * fade)});
        ink.arc(p, 0, disk, {21, 14, 10, Uint8(235 * fade)});
        ink.arc(p, disk - 1.6f * k, disk, marker);
        if (point) ink.arc(p, 0, disk * .55f, {255, 242, 208, alpha});
        else ink.icon(p, kind, disk * .68f, marker);
        if (ui && t < 5 && labels.size() < 24) {
            const P at{p.x, p.y - disk - 20 * k};
            const bool overlap = std::any_of(labels.begin(), labels.end(), [&](const Label& other) {
                return std::abs(at.x - other.at.x) < 100 * k && std::abs(at.y - other.at.y) < 18 * k;
            });
            if (!overlap) labels.push_back({at, q.player, team});
        }
    }
    if (ping_.drawing && ping_.dragged) route(ping_.anchor, ping_.stroke.points(), {255, 227, 155, 242});
    paths.draw(r_);
    ink.draw(r_);
    if (!ui || labels.empty()) return;
    Ui::ModernScope modern(*ui, true);
    for (const auto& label : labels) {
        const std::string name = pingName(label.player);
        const float ts = k * 14 / std::max(1.f, ui->textHeight(1));
        const float w = ui->textWidth(name, ts) + 10 * k;
        const SDL_FRect tag{label.at.x - w / 2, label.at.y, w, ui->textHeight(ts) + 3 * k};
        ui->fill(tag, {20, 12, 8, 207});
        ui->fill({tag.x, tag.y, 3 * k, tag.h}, label.c);
        ui->text(name, label.at.x, tag.y + k, theme::kText, ts, Align::Centre);
    }
}
}  // namespace d2k::platform
