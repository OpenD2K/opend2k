// A tile-targeted request panel shared by mouse, touch and controller.
// The panel never moves a computer unit directly. A request enters the
// local or multiplayer order queue, then the AI decides what it can spare.
#include "platform/session.hpp"
#include "platform/net_game.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {
namespace {
using C = game::AllyCommand;
using R = game::AllyReply;
using render::tr;

const char* commandName(C c) {
    switch (c) {
    case C::Attack:
        return tr("Attack here");
    case C::Defend:
        return tr("Defend here");
    case C::GuardBase:
        return tr("Guard my base");
    case C::Retreat:
        return tr("Retreat");
    case C::Escort:
        return tr("Escort harvester");
    case C::Follow:
        return tr("Follow my army");
    case C::Tanks:
        return tr("Build more tanks");
    case C::AntiAir:
        return tr("Build anti-air");
    case C::Units:
        return tr("Request troops");
    case C::Credits:
        return tr("Request 500 credits");
    case C::Cancel:
        return tr("End my requests");
    case C::None:
        return tr("Close");
    }
    return "";
}
const char* commandHelp(C c, R answer) {
    switch (answer) {
    case R::TransfersOff:
        return tr("Transfers are disabled.");
    case R::CoolingDown:
        return tr("Wait before requesting more aid.");
    case R::LowFunds:
        return tr("Your ally needs its remaining credits.");
    case R::LowForces:
        return tr("Your ally has no troops to spare.");
    case R::NoHarvester:
        return tr("You need a harvester first.");
    case R::NoEscort:
        return tr("You need a combat unit first.");
    case R::Busy:
        return tr("Helping another commander.");
    case R::Unavailable:
        return tr("Unavailable");
    case R::Ok:
        break;
    }
    switch (c) {
    case C::Attack:
        return tr("Send a squad to attack the marked area.");
    case C::Defend:
        return tr("Hold the marked area with a small squad.");
    case C::GuardBase:
        return tr("Send reinforcements to your base.");
    case C::Retreat:
        return tr("Call the allied attack force back to its base.");
    case C::Escort:
        return tr("Guard your harvester nearest the marker.");
    case C::Follow:
        return tr("Follow your combat unit nearest the marker.");
    case C::Tanks:
    case C::AntiAir:
        return tr("Prioritise up to three units when available.");
    case C::Units:
        return tr("Ask for up to two spare combat units.");
    case C::Credits:
        return tr("Your ally keeps at least 2,000 credits.");
    case C::Cancel:
        return tr("Release the squad and end production requests.");
    case C::None:
        return tr("Close");
    }
    return "";
}

// Line symbols in a 24-point square. Shared weight on large and small displays.
void symbol(Ui& ui, const SDL_FRect& r, C c, Colour colour) {
    const float k = r.w / 24;
    auto line = [&](float x, float y, float u, float v) {
        const float h = 1.13f / std::max(.01f, std::hypot(u - x, v - y));
        const float dx = (y - v) * h, dy = (u - x) * h;
        std::array<SDL_Vertex, 4> vs{};
        const SDL_FColor shade{colour.r / 255.f, colour.g / 255.f, colour.b / 255.f, colour.a / 255.f};
        auto at = [&](float a, float b) { return SDL_Vertex{{r.x + a * k, r.y + b * k}, shade, {}}; };
        vs = {at(x + dx, y + dy), at(u + dx, v + dy), at(u - dx, v - dy), at(x - dx, y - dy)};
        constexpr int edges[]{0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(ui.renderer(), nullptr, vs.data(), 4, edges, 6);
    };
    auto box = [&](float x, float y, float w, float h) { ui.outline({r.x + x * k, r.y + y * k, w * k, h * k}, colour, 2 * k); };
    auto arrow = [&](float x, float y) {
        line(x, y + 5, x + 6, y);
        line(x + 6, y, x + 12, y + 5);
    };
    auto diamond = [&](float x, float y, float d) {
        line(x, y - d, x + d, y);
        line(x + d, y, x, y + d);
        line(x, y + d, x - d, y);
        line(x - d, y, x, y - d);
    };
    switch (c) {
    case C::Defend:
        line(3, 6, 12, 3);
        line(12, 3, 21, 6);
        line(3, 5, 5, 15);
        line(21, 5, 19, 15);
        line(5, 15, 12, 21);
        line(19, 15, 12, 21);
        line(7, 11, 17, 11);
        break;
    case C::Attack:
        line(4, 20, 19, 5);
        line(9, 5, 20, 5);
        line(19, 4, 19, 15);
        line(4, 13, 11, 20);
        break;
    case C::GuardBase:
        line(2, 12, 12, 3);
        line(12, 3, 22, 12);
        line(5, 10, 5, 20);
        line(19, 10, 19, 20);
        line(4, 20, 20, 20);
        line(12, 13, 12, 20);
        break;
    case C::Retreat:
        for (int x : {3, 12}) {
            line(x + 8, 4, x, 12);
            line(x, 12, x + 8, 20);
        }
        break;
    case C::Escort:
        box(6, 7, 12, 9);
        box(2, 6, 4, 12);
        box(18, 6, 4, 12);
        line(12, 3, 12, 7);
        break;
    case C::Follow:
        arrow(6, 3);
        arrow(6, 10);
        line(12, 10, 12, 22);
        break;
    case C::Tanks:
        box(2, 14, 20, 6);
        box(5, 8, 11, 6);
        line(13, 10, 22, 4);
        break;
    case C::AntiAir:
        line(12, 3, 12, 10);
        line(12, 6, 3, 12);
        line(12, 6, 21, 12);
        line(3, 19, 10, 12);
        line(21, 19, 14, 12);
        box(8, 18, 8, 3);
        break;
    case C::Units:
        for (int x : {6, 17}) {
            box(x - 2, 5, 5, 5);
            line(x, 10, x, 20);
            line(x - 4, 14, x + 4, 14);
        }
        break;
    case C::Credits:
        diamond(12, 12, 9);
        diamond(12, 12, 4);
        break;
    case C::Cancel:
        box(4, 4, 16, 16);
        line(8, 12, 16, 12);
        break;
    case C::None:
        line(5, 5, 19, 19);
        line(5, 19, 19, 5);
        break;
    }
}
} // namespace

std::vector<int> Session::computerAllies() const {
    std::vector<int> allies;
    if (world_)
        for (int s = 0; s < game::kMaxSides; ++s)
            if (world_->canAskAlly(playerSide_, s)) allies.push_back(s);
    return allies;
}

bool Session::allyOrdersAvailable() const {
    if (!world_ || !world_->skirmish || !world_->modernAi() || replay_ || chatOpen_ || paused_ || cheatsOpen_ || netBoard_ ||
        result_ != SessionResult::None || myEndState() != game::GameEnd::None)
        return false;
    if (net_ && (!net_->session || net_->session->state() != net::NetSession::State::Running)) return false;
    for (int i = 0; i < game::kMaxSides; ++i)
        if (world_->canAskAlly(playerSide_, i)) return true;
    return false;
}

AllyPanelLayout Session::allyLayout() const {
    const bool gifts = world_ && world_->multiplayer() && game::mp_rules::transfersOf(world_->mpRules()) > 0;
    SDL_FRect sa = safe_;
    if (sa.w < 1 || sa.h < 1) sa = {0, 0, float(outW_), float(outH_)};
    const float scale = std::max(1.f, std::min(sa.w / 925.f, sa.h / 545.f));
    return {sa, allyMenu_.screenX, (touchInput_ || gamepadInput_) ? std::max(scale, sa.h / 400.f) : scale, gifts,
            computerAllies().size() > 1};
}

bool Session::openAllyOrders(float x, float y) {
    if (!allyOrdersAvailable() || leftDown_ || dragging_ || minimapDrag_) return false;
    float wx = 0, wy = 0;
    bool radar = false;
    if (!pingMapPosition(x, y, wx, wy, radar)) return false;
    const auto allies = computerAllies();
    if (allies.empty()) return false;
    allyMenu_ = {};
    auto& p = allyMenu_;
    p.side = allies.front();
    if (std::find(allies.begin(), allies.end(), lastAlly_) != allies.end()) p.side = lastAlly_;
    p.tileX = int(wx / 32);
    p.tileY = int(wy / 32);
    p.screenX = x;
    p.screenY = y;
    ping_ = {};
    return true;
}

void Session::switchAlly(int step) {
    const auto sides = computerAllies();
    const auto it = std::find(sides.begin(), sides.end(), allyMenu_.side);
    if (it == sides.end()) {
        allyMenu_ = {};
        return;
    }
    const int n = int(sides.size());
    allyMenu_.side = sides[(int(it - sides.begin()) + step + n) % n];
    allyMenu_.pressed = -1;
}

void Session::allyPanelDirection(int d) {
    auto& p = allyMenu_;
    const auto layout = allyLayout();
    if (p.choice == layout.cells() && (d == 1 || d == 3))
        switchAlly(d == 1 ? 1 : -1);
    else
        p.choice = layout.step(p.choice, d);
}

void Session::allyPanelConfirm(bool confirm) {
    auto& p = allyMenu_;
    if (!confirm || !allyOrdersAvailable() || !world_->canAskAlly(playerSide_, p.side)) {
        p = {};
        return;
    }
    const auto layout = allyLayout();
    if (p.choice == layout.cells()) {
        switchAlly(1);
        return;
    }
    const auto cmd = layout.command(p.choice);
    if (cmd == C::None) {
        p = {};
        return;
    }
    if (!world_->orderAlly(playerSide_, p.side, cmd, p.tileX, p.tileY)) return;
    lastAlly_ = p.side;
    coopNotice(std::string(tr(houseName(world_->sides()[p.side].house))) + "  /  " + commandName(cmd), 2300);
    p = {};
}

void Session::allyPointer(float x, float y, int action) {
    auto& p = allyMenu_;
    const auto layout = allyLayout();
    const int choice = layout.hit(x, y);
    if (choice >= 0) p.choice = choice;
    if (action == 1) p.pressed = choice;
    if (action != 2) return;
    const auto old = p.pressed;
    p.pressed = -1;
    if (choice != old) return;
    if (choice < 0) {
        p = {};
        return;
    }
    if (choice == layout.cells())
        switchAlly(x < layout.box.x + layout.box.w * .5f ? -1 : 1);
    else
        allyPanelConfirm(true);
}

void Session::allyPanelTouch(const SDL_Event& ev, float x, float y) {
    auto& f = allyMenu_.finger;
    const auto who = ev.tfinger.fingerID;
    if (ev.type == SDL_EVENT_FINGER_DOWN && !f) {
        f = who;
        allyPointer(x, y, 1);
    }
    if (f != who) return;
    if (ev.type == SDL_EVENT_FINGER_MOTION) allyPointer(x, y, 0);
    if (ev.type == SDL_EVENT_FINGER_UP) {
        f.reset();
        allyPointer(x, y, 2);
    }
    if (ev.type == SDL_EVENT_FINGER_CANCELED) {
        f.reset();
        allyPanelConfirm(false);
    }
}

bool Session::handleAllyEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        allyMenu_ = {};
        return false;
    case SDL_EVENT_KEY_DOWN:
        if (e.key.repeat) return true;
        switch (e.key.key) {
        case SDLK_UP:
            allyPanelDirection(0);
            break;
        case SDLK_RIGHT:
            allyPanelDirection(1);
            break;
        case SDLK_DOWN:
            allyPanelDirection(2);
            break;
        case SDLK_LEFT:
            allyPanelDirection(3);
            break;
        case SDLK_TAB:
            switchAlly((e.key.mod & SDL_KMOD_SHIFT) ? -1 : 1);
            break;
        case SDLK_ESCAPE:
            allyPanelConfirm(false);
            break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
            allyPanelConfirm(true);
            break;
        default:
            break;
        }
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        allyPointer(e.motion.x, e.motion.y, 0);
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (e.button.button == SDL_BUTTON_LEFT) allyPointer(e.button.x, e.button.y, 1);
        return true;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT)
            allyPointer(e.button.x, e.button.y, 2);
        else if (e.button.button == SDL_BUTTON_RIGHT)
            allyPanelConfirm(false);
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        if (e.wheel.y != 0) switchAlly(e.wheel.y > 0 ? -1 : 1);
        return true;
    default:
        return false;
    }
}

void Session::drawAllyPanel(Ui& ui) {
    auto& p = allyMenu_;
    if (!allyOrdersAvailable() || !world_->canAskAlly(playerSide_, p.side)) {
        p = {};
        return;
    }
    const auto l = allyLayout();
    const float k = l.k;
    if (k <= 0) return;
    if (p.choice >= l.cells() && !l.selectorVisible) p.choice = 0;
    Ui::ModernScope modern(ui, true);
    auto label = [&](const std::string& str, SDL_FRect r, float h, Colour c, Align align = Align::Left) {
        const float sc = k * h / std::max(1.f, ui.textHeight(1.f));
        if (h < 20 && ui.textWidth(str, sc * .9f) > r.w) {
            for (float small : {sc * .91f, sc * .82f, sc * .74f}) {
                const auto lines = ui.textLines(str, r.w, small);
                const float dy = ui.textHeight(small);
                if (lines.size() != 2 || dy * 2 > r.h - 1 || ui.textWidth(lines[0], small) > r.w ||
                    ui.textWidth(lines[1], small) > r.w)
                    continue;
                const float x = align == Align::Centre ? r.x + r.w * .5f : align == Align::Right ? r.x + r.w : r.x;
                ui.text(lines[0], x, r.y + .5f * r.h - dy, c, small, align);
                ui.text(lines[1], x, r.y + .5f * r.h, c, small, align);
                return;
            }
        }
        // Ui::fitScale measures wrapped text. Here we draw a single
        // line, so make sure the complete string fits its actual width.
        float s = sc;
        for (float scale : {1.f, .96f, .92f, .88f, .84f, .80f, .76f, .72f, .68f}) {
            s = sc * scale;
            if (ui.textWidth(str, s) <= r.w && ui.textHeight(s) <= r.h) break;
        }
        const float x = align == Align::Centre ? r.x + r.w * .5f : align == Align::Right ? r.x + r.w : r.x;
        ui.text(ui.ellipsize(str, r.w, s), x, r.y + .5f * (r.h - ui.textHeight(s)), c, s, align);
    };
    const float stroke = std::max(1.f, 1.15f * k);
    const auto colour = sideRgb(p.side);
    constexpr Colour amber{247, 193, 98, 255}, pale{248, 234, 207, 255}, green{135, 228, 180, 255};
    const Colour marker{colour.r, colour.g, colour.b, 255};
    const auto& plan = world_->allyPlan(p.side);
    const auto box = l.box;
    ui.fill({box.x + 2 * k, box.y + 4 * k, box.w, box.h}, {0, 0, 0, 94});
    ui.gradient(box, {47, 34, 21, 250}, {23, 19, 15, 250});
    ui.outline(box, theme::kEdge, stroke);
    const auto bar = l.selector();
    const bool header = p.choice == l.cells();
    if (header) ui.outline(bar, amber, stroke);
    const float gap = l.selectorVisible ? 25.f : 0.f;
    if (l.selectorVisible) {
        label("<", l.rect(12, 6, 25, 42), 22, amber, Align::Centre);
        label(">", l.rect(391, 6, 25, 42), 22, amber, Align::Centre);
    }
    const auto chip = l.rect(17 + gap, 12, 5, 30);
    ui.fill(chip, marker);
    ui.outline(chip, {226, 202, 162, 100}, stroke);
    label(tr("Ally orders"), l.rect(31 + gap, 7, 161, 39), 21, pale);
    const auto title = std::string(tr(houseName(world_->sides()[p.side].house))) + "  /  " + sideOwnerName(p.side);
    label(title, l.rect(203, 9, 205 - gap, 36), 16, amber, Align::Right);
    for (int i = 0; i < l.cells(); ++i) {
        const C c = l.command(i);
        const bool current = i == p.choice;
        const bool ready = c == C::None || world_->allyReply(playerSide_, p.side, c) == R::Ok;
        const bool doing = (plan.by == playerSide_ && c == plan.task) || (plan.trainFor == playerSide_ && c == plan.training);
        const bool on = doing && c != C::None;
        const auto r = l.cell(i);
        if (current)
            ui.gradient(r, {101, 71, 35, 255}, {68, 46, 24, 255});
        else
            ui.fill(r, i >= l.cells() - 2 ? Colour{34, 28, 21, 240} : Colour{55, 44, 32, 220});
        ui.outline(r, current ? amber : on ? green : Colour{113, 87, 56, 133}, stroke);
        const Colour ink = on ? green : ready ? amber : theme::kDisabled;
        symbol(ui, {r.x + 9 * k, r.y + 9 * k, 23 * k, 23 * k}, c, ink);
        label(commandName(c), {r.x + 41 * k, r.y, r.w - 48 * k, r.h}, 16.5f, ready ? (current ? pale : theme::kText) : theme::kDim);
        if (on) ui.fill({r.x + stroke, r.y + stroke, 2 * k, r.h - 2 * stroke}, green);
    }
    const auto cmd = l.command(p.choice);
    const R ans = cmd == C::None ? R::Ok : world_->allyReply(playerSide_, p.side, cmd);
    const float y = 57.f + 44 * l.rows();
    label(header ? tr("Next ally") : commandHelp(cmd, ans), l.rect(12, y, 404, 35), 15, ans == R::Ok ? theme::kText : amber,
          Align::Centre);
    // Keep a reticle at the exact spot the player picked. The command
    // itself uses the map tile captured when opening, even after a pan.
    const float x0 = p.screenX, y0 = p.screenY;
    if (x0 >= box.x - 14 * k && x0 <= box.x + box.w + 14 * k && y0 >= box.y - 14 * k && y0 <= box.y + box.h + 14 * k) return;
    for (int dir : {-1, 1}) {
        for (auto c : {Colour{16, 10, 5, 220}, amber}) {
            const float wide = (c.r == 16 ? 4 : 2) * k;
            const float off = dir < 0 ? -13 * k : 4 * k;
            ui.fill({x0 + off, y0 - wide * .5f, 9 * k, wide}, c);
            ui.fill({x0 - wide * .5f, y0 + off, wide, 9 * k}, c);
        }
    }
}
} // namespace d2k::platform
