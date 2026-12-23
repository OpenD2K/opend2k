#include "platform/game_options.hpp"
#include "formats/content_manifest.hpp"
#include "platform/key_bindings_page.hpp"

#include "platform/horizon_stereo.hpp"
#include "platform/hud_width_editor.hpp"
#include "platform/pointer.hpp"
#include "render/hud_bounds.hpp"
#include "platform/language.hpp"
#include "platform/settings.hpp"
#include "platform/window_mode.hpp"
#include "platform/ui.hpp"
#include "render/art_pack.hpp"
#include "render3d/ground_clutter.hpp"
#include "render3d/models.hpp"
#include "render3d/photo_terrain.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

namespace d2k::platform {

namespace {
bool gRenderFullActive = false;
}  // namespace

void setRenderFullActive(bool full) { gRenderFullActive = full; }
bool renderFullActive() { return gRenderFullActive; }

namespace {
bool gHdrRequested = false, gHdrActive = false;
}  // namespace
void setHdrOutputStart(bool requested, bool active) {
    gHdrRequested = requested;
    gHdrActive = active;
}

namespace {
using render::tr;
// Choice values in the current UI language (render/ui_text.hpp).
std::vector<std::string> trList(std::initializer_list<const char*> v) {
    std::vector<std::string> out;
    for (const char* s : v) out.emplace_back(tr(s));
    return out;
}
}  // namespace

int optionsTabStrip(Ui& ui, int current, const std::function<SDL_FRect(int)>& rect) {
    int tapped = -1;
    for (int i = 0; i < kOptionsTabCount; ++i) {
        Ui::BoldScope bold(ui, i == current);
        if (ui.button(rect(i), tr(optionsTabName(i)), i == current ? ButtonStyle::Primary : ButtonStyle::Normal, true, 0.9f)) tapped = i;
    }
    return tapped;
}

void HudWidthEditor::open(const Settings& s) {
    *this = {};
    active = true;
    aspect = s.hudAspect;
    ratio = s.hudWidthRatio;
}

namespace {
enum class HudEditAction { None, Apply, Full, Cancel };

inline HudEditAction drawHudEditor(Ui& ui, HudWidthEditor& editor, const SDL_FRect& frame,
                                    const render::HudWidthStops& stops) {
    const auto [gameW, gameH, outW, outH] = stops;
    using render::tr;
    if (frame.w <= 0 || frame.h <= 0 || outW <= 0 || outH <= 0) return HudEditAction::None;
    Ui::ModernScope modern(ui);
    const SDL_FRect& b = editor.bounds;
    const float cx = frame.x + frame.w * 0.5f, cy = b.y + b.h * 0.5f;
    const float scale = std::clamp(std::min(outW / 880.f, outH / 680.f), 0.85f, 2.5f);
    const float px = std::max(1.f, std::round(scale));
    const float inset = std::round(14 * scale);
    const Colour brass{235, 165, 61, 255}, glint{255, 229, 154, 255}, shade{25, 12, 4, 225};
    const Colour veil{11, 6, 3, 154};
    const auto box = [&](const SDL_FRect& r) {
        ui.fill({r.x - px, r.y + px, r.w + 2 * px, r.h + 2 * px}, {0, 0, 0, 100});
        ui.panel(r, {56, 35, 18, 245});
        ui.fill({r.x + 3 * px, r.y + px, r.w - 6 * px, px}, {220, 151, 68, 225});
    };

    // Leave the selected battlefield untouched. Frame coordinates also cover letterboxed modes.
    const float right = b.x + b.w, end = frame.x + frame.w;
    if (b.x > frame.x) ui.fill({frame.x, frame.y, b.x - frame.x, frame.h}, veil);
    if (right < end) ui.fill({right, frame.y, end - right, frame.h}, veil);
    ui.outline(b, shade, 3 * px);
    ui.outline(b, editor.dragging ? glint : brass, 2 * px);

    // Short paired marks at the preset widths, with the selected pair picked out in gold.
    for (int ratio : stops.aspects) {
        if (!stops.available(ratio)) continue;
        const auto limit = render::HudBounds::centered(gameW, gameH, ratio);
        const float span = limit.width() * frame.w / gameW;
        const float x0 = frame.x + limit.left * frame.w / gameW;
        const bool active = editor.aspect == ratio;
        const float len = std::round((active ? 14 : 9) * scale);
        for (const float x : {x0, x0 + span - 2 * px}) {
            for (const float y : {b.y + 2 * px, b.y + b.h - len - 2 * px}) {
                ui.fill({x - px, y, 4 * px, len}, {31, 16, 5, 135});
                ui.fill({x, y, 2 * px, len}, active ? glint : Colour{255, 207, 123, 195});
            }
        }
    }

    for (int side : {-1, 1}) {
        const bool hot = (editor.dragging ? editor.dragging : editor.hover) == side;
        const float edge = side < 0 ? b.x : right;
        const float line = side < 0 ? edge : edge - 3 * px;
        if (hot) ui.fill({line, b.y, 3 * px, b.h}, glint);
        // Keep a full-width grab tab visible even when the guide touches the window edge.
        const float half = std::min(12 * scale, std::max(6 * px, editor.handleRadius * 0.65f));
        const float x = std::clamp(edge, frame.x + half, end - half);
        const float h = std::round((hot ? 72 : 60) * scale);
        const SDL_FRect tab{x - half, cy - h * 0.5f, 2 * half, h};
        ui.gradient(tab, hot ? glint : Colour{255, 196, 92, 255}, hot ? brass : Colour{172, 92, 20, 255});
        ui.outline(tab, shade, px);
        ui.outline({tab.x + px, tab.y + px, tab.w - 2 * px, tab.h - 2 * px}, glint, px);
        for (int i = -1; i <= 1; ++i) {
            const float groove = x + i * 2.5f * px - px * 0.5f;
            ui.fill({groove + px, cy - 9 * scale, px, 18 * scale}, glint);
            ui.fill({groove, cy - 9 * scale, px, 18 * scale}, shade);
        }
        // Chevrons point along the drag axis. Omit an outer arrow that would be clipped.
        for (int dir : {-1, 1}) {
            const float base = x + dir * (half + 5 * scale);
            if (base - 9 * px < frame.x || base + 9 * px > end) continue;
            for (int i = -6; i <= 6; ++i) {
                const float ax = base + dir * (6 - std::abs(i)) * px;
                ui.fill({ax - 2 * px, cy + i * px, 5 * px, px}, shade);
                ui.fill({ax - px, cy + i * px, 3 * px, px}, hot ? glint : brass);
            }
        }
    }

    const std::string label = tr("HUD width");
    const std::string hint = tr("Drag either edge to set the HUD width.");
    const std::string value = std::to_string(int(std::round(b.w))) + " px";
    const int ratio = int(std::round(100.f * b.w / std::max(1.f, b.h)));
    const std::string aspect = stops.available(editor.aspect) ? std::to_string(editor.aspect) + ":9"
        : editor.full ? std::string(tr("Full"))
        : std::to_string(ratio / 100) + "." + std::to_string(100 + ratio % 100).substr(1) + ":1";
    const float maxW = std::max(1.f, std::min(frame.w, float(outW)) - 2 * inset);
    const float titleScale = 1.36f * scale, hintScale = 1.1f * scale;
    const float cardW = std::min(maxW, std::max(362 * scale, ui.textWidth(hint, hintScale) + 32 * scale));
    const SDL_FRect header{cx - cardW / 2, frame.y + inset, cardW, 96 * scale};
    box(header);
    const auto lineText = [&](const std::string& text, float x, float y, float w, float ts, Colour color) {
        const float fit = ts * std::min(1.f, w / std::max(1.f, ui.textWidth(text, ts)));
        ui.text(ui.ellipsize(text, w, fit), x, y - ui.textHeight(fit) / 2, color, fit, Align::Centre);
    };
    {
        Ui::BoldScope bold(ui);
        const float y = header.y + 20 * scale;
        const float area = cardW - 24 * scale;
        const float l = header.x + 12 * scale;
        lineText(label, l + area * 0.20f, y, area * 0.38f, titleScale, theme::kTitle);
        lineText(value, l + area * 0.56f, y, area * 0.30f, titleScale, theme::kText);
        ui.fill({l + area * 0.74f, y - 10 * scale, area * 0.26f, 20 * scale}, {105, 63, 21, 230});
        lineText(aspect, l + area * 0.87f, y, area * 0.24f, titleScale, glint);
    }
    lineText(hint, cx, header.y + 43 * scale, cardW - 24 * scale, hintScale, theme::kText);

    const float w = std::min(maxW, 362 * scale), pad = std::round(9 * scale);
    const float buttonW = (w - 4 * pad) / 3, buttonH = std::round(32 * scale);
    const SDL_FRect footer{cx - w / 2, frame.y + frame.h - inset - buttonH - 2 * pad, w, buttonH + 2 * pad};
    box(footer);
    const auto button = [&](int i, const char* key, ButtonStyle style) {
        const SDL_FRect r{footer.x + pad + i * (buttonW + pad), footer.y + pad, buttonW, buttonH};
        const std::string text = tr(key);
        const float ts = 1.2f * scale;
        const float fit = ts * std::min(1.f, (buttonW - 10 * scale) / std::max(1.f, ui.textWidth(text, ts)));
        return ui.button(r, text, style, !editor.dragging, fit / std::max(0.01f, ui.textScale));
    };
    const bool apply = button(0, "Apply", ButtonStyle::Primary);
    const bool full = button(1, "Full", ButtonStyle::Normal);
    const bool cancel = button(2, "Cancel", ButtonStyle::Normal);
    // Keep Apply first in focus order so Enter confirms a drag.
    for (int i = 0; i < int(std::size(stops.aspects)); ++i) {
        const int a = stops.aspects[i];
        const bool available = stops.available(a);
        const bool selected = available && editor.aspect == a;
        const SDL_FRect r{cx - w / 2 + pad + i * (buttonW + pad), header.y + 56 * scale, buttonW, buttonH};
        if (ui.button(r, std::to_string(a) + ":9", selected ? ButtonStyle::Primary : ButtonStyle::Normal,
                      available && !editor.dragging, 1.2f * scale / ui.textScale)) {
            editor.aspect = a;
            editor.ratio = 0;
            ui.resetFocus(0);
        }
    }
    if (apply) return HudEditAction::Apply;
    if (full) return HudEditAction::Full;
    return cancel ? HudEditAction::Cancel : HudEditAction::None;
}
}  // namespace

void HudWidthEditor::draw(Ui& ui, Settings& s, int outW, int outH, SDL_FRect frame, int gameW, int gameH) {
    if (frame.w <= 0 || frame.h <= 0 || gameW <= 0 || gameH <= 0) return;
    using Limits = render::HudBounds;
    const render::HudWidthStops stops{gameW, gameH, outW, outH};
    const float scale = frame.w / gameW;
    const float center = frame.x + frame.w / 2;
    const float unit = Ui::bodyScaleFor(outW, outH);
    ui.textScale = Ui::labelScaleFor(outW, outH);
    handleRadius = std::max(14.f, 14 * unit);
    auto layout = [&] {
        const auto limits = Limits::fits(outW, outH, aspect) ? Limits::centered(gameW, gameH, aspect, ratio)
                                                             : Limits{0, gameW};
        full = limits.width() == gameW;
        bounds = {frame.x + limits.left * scale, frame.y, limits.width() * scale, frame.h};
        return limits.width();
    };
    const int width = layout();
    const float x = ui.mouseX(), y = ui.mouseY();
    const float edge = x < center ? bounds.x : bounds.x + bounds.w;
    hover = y >= frame.y && y < frame.y + frame.h && std::abs(x - edge) <= handleRadius ? (x < center ? -1 : 1) : 0;
    if (ui.mousePressed() && hover) {
        dragging = hover;
        grabOffset = x - edge;
    }
    const int step = ui.takeHorizontal();
    if (dragging && (ui.mouseDown() || ui.clicked())) {
        const float span = 2 * dragging * (x - grabOffset - center) / scale;
        // Each handle travels half the width difference.
        const int radius = int(std::lround(2 * 16 * unit / scale));
        if (int(std::lround(span)) != width)
            stops.choose(int(std::lround(span)), radius, aspect, ratio);
    } else if (step) {
        // Keyboard adjustment bypasses the magnetic stops for fine positioning.
        stops.choose(width + 2 * step, 0, aspect, ratio);
    }
    if (!ui.mouseDown()) dragging = 0;
    layout();
    const auto action = drawHudEditor(ui, *this, frame, stops);
    if (action == HudEditAction::Full) aspect = ratio = 0;
    if (action == HudEditAction::Apply) {
        s.hudAspect = aspect;
        s.hudWidthRatio = ratio;
    }
    if (action == HudEditAction::Apply || action == HudEditAction::Cancel || ui.takeBack()) {
        active = false;
        ui.resetFocus(0);
    }
}

namespace {
SDL_FRect hudFrame(Ui& ui, const Settings& s, int w, int h, int& gameW, int& gameH) {
    gameW = w;
    gameH = h;
    if (s.enhanced()) return {0, 0, float(w), float(h)};
    const float ppp = pixelsPerPoint(ui.renderer());
    Settings::gameResolution(s.resolution, int(std::lround(w / ppp)), int(std::lround(h / ppp)), gameW, gameH);
    const float scale = std::min(float(w) / gameW, float(h) / gameH);
    return {(w - gameW * scale) / 2, (h - gameH * scale) / 2, gameW * scale, gameH * scale};
}
}  // namespace

void HudWidthEditor::drawInMenu(Ui& ui, Settings& s) {
    int w = 0, h = 0, gameW, gameH;
    scaledOutputSize(ui.renderer(), w, h);
    const auto frame = hudFrame(ui, s, w, h, gameW, gameH);
    draw(ui, s, w, h, frame, gameW, gameH);
}
// ---- single controls shared by the in-game rows and the Graphics page ----------------------

namespace {

void modeChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    // Original: the 1998 look; Enhanced: the modern 2D presentation; 3D: the Enhanced UI over a
    // 2.5D battlefield (docs/3d-mode.md). Main menu only: a running game keeps its mode.
    // 3D only with an OpenD2K 3D art pack installed (Settings::modelPackInstalled); otherwise the
    // choice offers Original / Enhanced (the "Mode" header names what 3D needs).
    const bool can3d = Settings::modelPackInstalled();
    int gfx = s.threeD() && can3d ? 2 : s.enhanced() ? 1 : 0;
    if (ui.choice(r, tr("Graphics mode"), gfx, can3d ? trList({"Original", "Enhanced", "3D"}) : trList({"Original", "Enhanced"})))
        s.graphics = gfx == 2 ? Settings::Graphics::ThreeD : gfx == 1 ? Settings::Graphics::Enhanced : Settings::Graphics::Original;
}

constexpr const char* kPs1FixedCameraNote = "PS1 models: fixed camera, no turning (made for one view)";

void models3dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    // What draws units / buildings (docs/3d-models.md): the 3D art pack's models or the PS1 disc's (the types
    // the disc lacks: the original sprites, as in 2D Original).
    int m = static_cast<int>(s.models3d);
    if (ui.choice(r, tr("3D models"), m, trList({"New (art pack)", s.ps1Image.empty() ? "PS1 (no disc)" : "PS1 (disc)"})))
        s.models3d = static_cast<Settings::Models3D>(m);
}

// Graphics: 3D, the infantry (Settings::infantry3d, GitHub issue #6; render only): the art pack's soldier models or
// billboards of the original sprites (as the PS1 models draw them). With the PS1 models the soldiers are sprites
// anyway (the disc has no infantry): the row shows that and has nothing to switch.
void infantry3dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    if (s.models3d == Settings::Models3D::Ps1) {
        int one = 0;
        ui.choice(r, tr("Infantry"), one, trList({"Sprites (PS1)"}));
        return;
    }
    int v = static_cast<int>(s.infantry3d);
    if (ui.choice(r, tr("Infantry"), v, trList({"Models", "Original sprites"}))) s.infantry3d = static_cast<Settings::Infantry3D>(v);
}

// One row per mode, so it is never a no-op: Original graphics - the game resolution (the
// community high-res patch's GameWidth/Height); Enhanced / 3D - the in-game UI scale.
void resolutionOrScale(Ui& ui, Settings& s, const SDL_FRect& r) {
    if (!s.enhanced()) {
        const auto& choices = Settings::resolutionChoices();
        std::vector<std::string> labels;
        int idx = 0;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            labels.push_back(tr(Settings::resolutionLabel(choices[i])));
            if (choices[i] == s.resolution) idx = int(i);
        }
        if (ui.choice(r, tr("Resolution"), idx, labels)) s.resolution = choices[std::size_t(idx)];
    } else {
        const auto& choices = Settings::uiScaleChoices();
        std::vector<std::string> labels;
        int idx = 0;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            labels.push_back(tr(Settings::uiScaleLabel(choices[i])));
            if (choices[i] == s.uiScale) idx = int(i);
        }
        if (ui.choice(r, tr("UI scale"), idx, labels)) s.uiScale = choices[std::size_t(idx)];
    }
}

// The render resolution (Retina pixels or points; read when the window is created).
void renderChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int rr = static_cast<int>(s.renderResolution);
    const bool pending = s.fullPixelDensity() != renderFullActive();
    if (ui.choice(r, tr(pending ? "Restart to apply" : "Render"), rr, trList({"Auto", "Full", "Half"})))
        s.renderResolution = static_cast<Settings::RenderResolution>(rr);
}

// Art: original pixels, the built-in upscale or an installed art pack (docs/enhanced-graphics.md).
void artChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    // Refreshed when a pack is installed while running (platform/artpack_download.hpp).
    static std::vector<std::string> packs;
    static int packsGen = -1;
    if (packsGen != render::ArtPack::generation()) {
        packs = render::ArtPack::available();
        packsGen = render::ArtPack::generation();
    }
    std::vector<std::string> values = {"original", "upscaled"},
                             labels = {tr(redesignArtPackInstalled() ? "Original" : "Original (no art pack)"), tr("Upscaled")};
    for (const auto& p : packs) {
        values.push_back(p);
        labels.push_back(p);
    }
    int art = 1;
    for (std::size_t i = 0; i < values.size(); ++i)
        if (values[i] == s.artPack) art = int(i);
    if (art == 1 && s.artPack != "upscaled") {  // a pack that is not installed (any more)
        values.push_back(s.artPack);
        labels.push_back(s.artPack + " " + tr("(missing)"));
        art = int(values.size()) - 1;
    }
    if (ui.choice(r, tr("Art"), art, labels)) s.artPack = values[std::size_t(art)];
}

// Fullscreen: the share of the desktop's pixels the game draws at (Settings::fullscreenScale, issue #7).
void fullscreenScaleChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int idx = 0;
    for (int i = 0; i < 4; ++i)
        if (Settings::kFullscreenScales[i] == s.fullscreenScale) idx = i;
    const std::vector<std::string> labels = {tr("Desktop (default)"), "75%", "67%", "50%"};
    if (ui.choice(r, tr("Resolution (fullscreen)"), idx, labels)) s.fullscreenScale = Settings::kFullscreenScales[idx];
}

void effectsChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int fx = s.effects == Settings::Effects::Modern ? 1 : 0;
    if (ui.choice(r, tr("Effects"), fx, trList({"Classic", "Modern"})))
        s.effects = fx == 1 ? Settings::Effects::Modern : Settings::Effects::Classic;
}

// Headlights (docs/3d-mode.md "Headlight beams"): Warm cones (the default) | Natural soft beams with light shafts
// (Modern effects in Enhanced 2D, Reimagined 3D; not part of a preset).
// HIDDEN in 0.0.4 (owner 2026-11-27: Natural looks buggy; back in 0.0.5, docs/ROADMAP.md): not called by any page.
[[maybe_unused]] void headlightsChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = s.headlights == Settings::Headlights::Natural ? 1 : 0;
    if (ui.choice(r, tr("Headlights"), v, trList({"Warm", "Natural"})))
        s.headlights = v == 1 ? Settings::Headlights::Natural : Settings::Headlights::Warm;
}

// Optional 3D packs (the "Get all for 3D" extras, Options -> Art pack): is the one a row needs missing? Checked at most
// every 2 s (a folder look-up), so a pack installed from the Art pack page shows up while Options stay open.
enum class OptionalPack { GroundClutter, PhotoTerrain, ReimaginedModels, PreviousModels };
bool packMissing(OptionalPack p) {
    static bool missing[4] = {false, false, false, false};
    static Uint64 checked[4] = {0, 0, 0, 0};
    const int i = static_cast<int>(p);
    const Uint64 now = SDL_GetTicksNS();
    if (checked[i] == 0 || now - checked[i] > 2'000'000'000ull) {
        checked[i] = now;
        missing[i] = p == OptionalPack::GroundClutter ? render3d::GroundClutter::packDir().empty()
                     : p == OptionalPack::PhotoTerrain ? render3d::PhotoTerrain::packDir().empty()
                     : p == OptionalPack::PreviousModels ? render3d::ModelRenderer::packPath(render3d::ModelRenderer::kPreviousPack).empty()
                     : render3d::ModelRenderer::packPath(render3d::ModelRenderer::kReimaginedPack).empty();
    }
    return missing[i];
}
// A row whose feature needs an optional pack: "(pack not installed)" - after the label of a choice (packHint, after the
// widget), in place of the "On"/"Off" word of a toggle (packToggleNote before the widget, then packHint) - and one
// sentence in its hover description saying where to get it. The row stays usable (the setting waits for the pack).
void packToggleNote(Ui& ui, OptionalPack p) {
    if (packMissing(p)) ui.setNextToggleNote(tr("(no pack)"));  // (short: half-width toggle rows are narrow)
}
void packHint(Ui& ui, const SDL_FRect& r, const std::string& label, OptionalPack p, bool toggleRow = false) {
    if (!packMissing(p)) return;
    if (!toggleRow) ui.rowNote(r, label, tr("(pack not installed)"));
    ui.extendDescription(r, p == OptionalPack::GroundClutter ? tr("Needs the ground clutter art pack: Options > Art pack.")
                            : p == OptionalPack::PhotoTerrain ? tr("Needs the photo terrain art pack: Options > Art pack.")
                            : p == OptionalPack::PreviousModels ? tr("Needs the previous models art pack: Options > Art pack.")
                                                              : tr("Its new models need the Reimagined models art pack: Options > Art pack."));
}

// Which version of the OpenD2K models (Settings::modelVersion; docs/3d-models.md "Previous models"): Previous needs the
// optional models-previous pack (the row says so without it; the choice waits for the pack).
void modelVersionChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = static_cast<int>(s.modelVersion);
    if (ui.choice(r, tr("Model version"), v, trList({"Latest", "Previous (lighter)"})))
        s.modelVersion = static_cast<Settings::ModelVersion>(v);
    packHint(ui, r, tr("Model version"), OptionalPack::PreviousModels);
}

// The Reimagined ground clutter (docs/3d-mode.md "Ground clutter"; render3d/ground_clutter.*).
void groundDetailChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int gd = static_cast<int>(s.groundDetail);
    if (ui.choice(r, tr("Ground detail"), gd, trList({"Off", "Sparse", "Dense"}))) s.groundDetail = static_cast<Settings::GroundDetail>(gd);
    packHint(ui, r, tr("Ground detail"), OptionalPack::GroundClutter);
}
// How much of the Modern effects a busy screen gets (render/fx_budget.hpp; not part of any preset).
// The Reimagined atmosphere (docs/3d-mode.md "Dust haze", "Vehicle dust trails", "Placement dust ring"; render only).
void dustRows(Ui& ui, Settings& s, const SDL_FRect& haze, const SDL_FRect& dust) {
    ui.toggle(haze, tr("Dust haze"), s.dustHaze);
    ui.toggle(dust, tr("Ground dust"), s.groundDust);
}

void effectsIntensityChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = static_cast<int>(s.effectsIntensity);
    if (ui.choice(r, tr("Intensity"), v, trList({"Clean", "Balanced", "Cinematic"})))
        s.effectsIntensity = static_cast<Settings::EffectsIntensity>(v);
}

// Render-only hull motion of ground vehicles (render/vehicle_motion.hpp).
void vehicleAnimationChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int va = s.vehicleAnimation == Settings::VehicleAnimation::Modern ? 1 : 0;
    if (ui.choice(r, tr("Vehicle animation"), va, trList({"Original", "Modern"})))
        s.vehicleAnimation = va == 1 ? Settings::VehicleAnimation::Modern : Settings::VehicleAnimation::Original;
}

void healthChoice(Ui& ui, Settings& s, const SDL_FRect& r, const char* label) {
    int hb = static_cast<int>(s.healthBars);
    // (Selected + hover: TAK02, Discord - only selected objects and the one under the pointer)
    if (ui.choice(r, tr(label), hb, trList({"Selected", "Buildings", "Damaged", "Always", "Selected + hover"})))
        s.healthBars = static_cast<Settings::HealthBars>(hb);
}

// Control-group number badges on own units (Enhanced / 3D; MapRenderer / Renderer3D group badges).
void groupNumbersChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int g = static_cast<int>(s.groupNumbers);
    if (ui.choice(r, tr("Group numbers"), g, trList({"Off", "Selected", "Always"}))) s.groupNumbers = static_cast<Settings::GroupNumbers>(g);
}

// Infantry drawn smaller / bigger (Settings::infantryScale; Enhanced / 3D, render only - Graphics: Original draws 1x).
void infantrySizeChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    static constexpr int kScales[] = {50, 80, 100, 125, 150};
    int v = s.infantryScale >= 150 ? 4 : s.infantryScale >= 125 ? 3 : s.infantryScale >= 100 ? 2 : s.infantryScale >= 80 ? 1 : 0;
    if (ui.choice(r, tr("Infantry size"), v, trList({"0.5x", "0.8x", "Original", "1.25x", "1.5x"}))) s.infantryScale = kScales[v];
}

// Zoom-out limit (Settings::zoomLimit; render/zoom_limit.hpp; Nixon / Polf-h7t, an option: TAK02): Free | Wider (1.5x the
// 1998 battlefield across) | Original (the 1998 battlefield's area). Enhanced and 3D (Original graphics has no zoom).
void zoomLimitChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = static_cast<int>(s.zoomLimit);
    if (ui.choice(r, tr("Zoom-out limit"), v, trList({"Free", "Wider", "Original"}))) s.zoomLimit = static_cast<Settings::ZoomLimit>(v);
}

void shroudChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int sh = s.shroud == Settings::Shroud::Soft ? 1 : 0;
    if (ui.choice(r, tr("Shroud"), sh, trList({"Classic", "Soft"})))
        s.shroud = sh == 1 ? Settings::Shroud::Soft : Settings::Shroud::Classic;
}

// What covers the unexplored ground (Settings::shroudLook; docs/enhanced-graphics.md "Sandstorm shroud").
void shroudLookChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = s.shroudLook == Settings::ShroudLook::Sandstorm ? 1 : 0;
    if (ui.choice(r, tr("Shroud look"), v, trList({"Black", "Sandstorm"})))
        s.shroudLook = v == 1 ? Settings::ShroudLook::Sandstorm : Settings::ShroudLook::Black;
}

void sidebarChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int index = static_cast<int>(s.sidebarLayout);
    if (ui.choice(r, tr("Sidebar"), index, trList({"Full", "Compact", "Field orders", "Columns"})))
        s.sidebarLayout = static_cast<Settings::SidebarLayout>(index);
}

void producerDockChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int index = static_cast<int>(s.activeProducerDock());
    if (ui.choice(r, tr("Quick orders"), index, trList({"Off", "Below radar", "Below credits"}))) {
        s.producerDock = static_cast<Settings::ProducerDock>(index);
        s.previewProducerDock.reset();
    }
}

void productionMenuChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int index = static_cast<int>(s.productionMenu);
    if (ui.choice(r, tr("Production menu"), index, trList({"Auto", "Off", "On"})))
        s.productionMenu = static_cast<Settings::ProductionPopup>(index);
}

void minimapLookChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int index = s.detailedMinimap ? 1 : 0;
    if (ui.choice(r, tr("Minimap look"), index, trList({"Original", "Detailed"})))
        s.detailedMinimap = index == 1;
}

void panelChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int pt = static_cast<int>(s.activePanel());
    if (ui.choice(r, tr("Panel transparency"), pt, trList({"Off", "Light", "Medium"})))
        s.activePanel() = static_cast<Settings::PanelTransparency>(pt);
}

void terrain2dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int tt = static_cast<int>(s.terrain2d);
    if (ui.choice(r, tr("Terrain"), tt, trList({"Original tiles", "Upscaled", "Designed", "Faithful"})))
        s.terrain2d = static_cast<Settings::Terrain2D>(tt);
}

// The world beyond the map (docs/3d-mode.md "World beyond the map"): Off | Near (a band that fades to dark) | Full.
void surroundChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = !s.mapSurroundings ? 0 : s.mapSurroundingsFull ? 2 : 1;
    if (ui.choice(r, tr("World beyond the map"), v, trList({"Off", "Near", "Full"}))) {
        s.mapSurroundings = v != 0;
        s.mapSurroundingsFull = v == 2;
    }
}

void terrain3dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int tt = static_cast<int>(s.terrain3d);
    if (ui.choice(r, tr("3D terrain"), tt, trList({"Original tiles", "Designed", "Faithful"})))
        s.terrain3d = static_cast<Settings::Terrain3D>(tt);
}

// Time of day and the lighting style (docs/enhanced-graphics.md "Lighting").
void timeOfDayChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int t = static_cast<int>(s.timeOfDay);
    if (ui.choice(r, tr("Time of day"), t, trList({"Day", "Dawn", "Dusk", "Night", "Cycle"})))
        s.timeOfDay = static_cast<Settings::TimeOfDay>(t);
}
void lightingChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int l = s.lighting == Settings::Lighting::Modern ? 1 : 0;
    if (ui.choice(r, tr("Lighting"), l, trList({"Classic", "Modern"})))
        s.lighting = l == 1 ? Settings::Lighting::Modern : Settings::Lighting::Classic;
}

// Quality (docs/enhanced-graphics.md "Quality"): the Low / Medium / High shortcut, HDR rendering,
// MSAA and anisotropic filtering (3D), the HDR / EDR display output.
void qualityChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int q = static_cast<int>(s.quality());
    if (ui.choice(r, tr("Quality"), q, trList({"Low", "Medium", "High", "Custom"})) && q < 3)
        s.applyQuality(static_cast<Settings::Quality>(q));
}
void msaaChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int m = s.msaa >= 4 ? 2 : s.msaa >= 2 ? 1 : 0;
    if (ui.choice(r, tr("Anti-aliasing (3D)"), m, trList({"Off", "2x", "4x"}))) s.msaa = m == 2 ? 4 : m == 1 ? 2 : 1;
}
void anisoChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int a = s.aniso >= 16 ? 2 : s.aniso >= 4 ? 1 : 0;
    if (ui.choice(r, tr("Texture filtering (3D)"), a, trList({"Off", "4x", "16x"}))) s.aniso = a == 2 ? 16 : a == 1 ? 4 : 1;
}
// 3D resolution (Settings::resolution3d): Auto / 100 % / 75 % / 50 % of the view's pixels per axis.
void resolution3dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    static constexpr int kValues[4] = {0, 100, 75, 50};
    int i = 0;
    for (int k = 0; k < 4; ++k)
        if (kValues[k] == s.resolution3d) i = k;
    if (ui.choice(r, tr("3D resolution"), i, trList({"Auto", "100%", "75%", "50%"}))) s.resolution3d = kValues[i];
}
// 3D upscale (Settings::upscale3d; GitHub #7): Smooth (linear) / Sharp (whole pixel blocks at 50 %).
void upscale3dChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int i = s.upscale3d == Settings::Upscale3D::Sharp ? 1 : 0;
    if (ui.choice(r, tr("3D upscale"), i, trList({"Smooth", "Sharp"})))
        s.upscale3d = i == 1 ? Settings::Upscale3D::Sharp : Settings::Upscale3D::Smooth;
}
void hdrOutputChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int h = s.hdrOutput ? 1 : 0;
    const char* label = s.hdrOutput != gHdrRequested ? "Restart to apply" : "HDR display";
    if (ui.choice(r, tr(label), h, trList({"Off", gHdrActive ? "On (active)" : "On"}))) s.hdrOutput = h == 1;
}
// Display: VSync On / Off / Adaptive and the frame limit.
void vsyncChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = static_cast<int>(s.vsync);
    if (ui.choice(r, tr("VSync"), v, trList({"On", "Off", "Adaptive"}))) s.vsync = static_cast<Settings::VSync>(v);
}
// Windows: Vulkan / Direct3D 12 for the next start (Settings::gpuDriver).
std::string gActiveGpuDriver;  // setActiveGpuDriver
void gpuDriverChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    static const char* const kValues[] = {"auto", "vulkan", "direct3d12", "direct3d11"};
    int g = 0;
    for (int i = 0; i < 4; ++i)
        if (s.gpuDriver == kValues[i]) g = i;
    // Applied when the game starts: the label says so until the chosen one is running (Auto: whatever runs).
    const bool pending = g > 0 && gActiveGpuDriver != kValues[g];
    const std::string active = gActiveGpuDriver == "vulkan" ? "Vulkan" : gActiveGpuDriver == "direct3d12" ? "Direct3D 12"
                               : gActiveGpuDriver == "direct3d11" ? "Direct3D 11" : "";
    const std::vector<std::string> labels = {active.empty() ? std::string(tr("Auto")) : std::string(tr("Auto")) + " (" + active + ")",
                                             "Vulkan", "Direct3D 12", "Direct3D 11 (2D only)"};
    if (ui.choice(r, tr(pending ? "Restart to apply" : "Graphics API"), g, labels)) s.gpuDriver = kValues[g];
}
void fpsLimitChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    // -1 = Display refresh (default), 0 = Unlimited.
    static const int kValues[] = {-1, 30, 60, 120, 144, 240, 0};
    int f = 0;
    for (int i = 0; i < 7; ++i)
        if (kValues[i] == s.fpsLimit) f = i;
    if (ui.choice(r, tr("Frame rate limit"), f, trList({"Display refresh", "30", "60", "120", "144", "240", "Unlimited"}))) s.fpsLimit = kValues[f];
}

// Display adjustments (Settings::brightness / contrast / gamma / saturation; render/hdr.hpp
// DisplayAdjust): one full-width slider row each (half rows left the tracks too short), then
// "Reset picture" and a test pattern
// (grey steps from black to white, the near-black ones to set the black level, and colour patches).
// The pattern is drawn like the rest of the frame, so it shows the adjustments live (in game the
// battlefield behind the options shows them too). Enhanced / 3D only: Original draws the 1998
// picture untouched.
std::string signedText(int v) { return v > 0 ? "+" + std::to_string(v) : std::to_string(v); }
constexpr int kDisplayAdjustRows = 5;
void displayAdjustRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row);
void classicViewChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    // Tab (touch: the "1998" button) shows the battlefield in the original 1998 graphics.
    int cv = static_cast<int>(s.classicView);
    if (ui.choice(r, tr(kTouchPlatform ? "Classic view (1998 button)" : "Classic view key (Tab)"), cv, trList({"Off", "Hold", "Toggle"})))
        s.classicView = static_cast<Settings::ClassicView>(cv);
}

// The touch layout (Auto / Phone / Tablet; docs/ios.md "Phone layout") and the phone UI size.
void touchLayoutChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int tl = static_cast<int>(s.touchLayout);
    if (ui.choice(r, tr("Screen layout"), tl, trList({"Auto", "Phone", "Tablet", "TV"}))) s.touchLayout = static_cast<Settings::TouchLayout>(tl);
}
void phoneUiSizeChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int z = static_cast<int>(s.phoneUiSize);
    if (ui.choice(r, tr("HUD size"), z, trList({"Tiny", "Small", "Normal"}))) s.phoneUiSize = static_cast<Settings::PhoneUiSize>(z);
}

// Left / right halves of a row (8 px apart).
SDL_FRect leftHalf(const SDL_FRect& r) { return {r.x, r.y, std::floor(r.w / 2) - 4, r.h}; }
SDL_FRect rightHalf(const SDL_FRect& r) {
    const float half = std::floor(r.w / 2);
    return {r.x + half + 4, r.y, r.w - half - 4, r.h};
}

// A row split 56 / 44 (a long left label next to a short right one: Tactical pause | Drag keeps selection).
SDL_FRect leftWide(const SDL_FRect& r) { return {r.x, r.y, std::floor(r.w * 0.56f) - 4, r.h}; }
SDL_FRect rightNarrow(const SDL_FRect& r) {
    const float l = std::floor(r.w * 0.56f);
    return {r.x + l + 4, r.y, r.w - l - 4, r.h};
}

// Not original when Navigate (Settings::minimapNav): the radar box without a working radar stays black with
// the camera rectangle and moves the camera; Original keeps the 1998 house logo that takes no clicks.
void minimapNavChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = int(s.minimapNav);
    if (ui.choice(r, tr("Minimap without radar"), v, trList({"Auto", "Original", "Navigate"}))) s.minimapNav = Settings::MinimapNav(v);
}

// Scroll wheel / trackpad (issue #9; render/scroll_input.hpp).
void scrollDeviceChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = static_cast<int>(s.scrollDevice);
    if (ui.choice(r, tr("Scroll wheel / trackpad"), v, trList({"Auto", "Trackpad", "Mouse"})))
        s.scrollDevice = static_cast<Settings::ScrollDevice>(v);
}

// Announcer (not original; game/sound_system.hpp): the 1998 speech queue or the Modern one.
void announcerChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int v = s.modernAnnouncer ? 1 : 0;
    if (ui.choice(r, tr("Announcer"), v, trList({"Original", "Modern"}))) s.modernAnnouncer = v == 1;
}

// The running game's rules (set by the pause menu only; null in the main menu): rows whose value differs from it get a
// "next game" tag, since a game's rules are fixed when it starts.
const Settings* g_ruleRef = nullptr;
SDL_FRect ruleRow(Ui& ui, const SDL_FRect& r, bool differs) {
    if (!differs) return r;
    const float ts = ui.textScale * 0.75f;
    ui.text(tr("next game"), r.x + r.w * 0.47f, r.y + (r.h - ui.textHeight(ts)) / 2, theme::kAccent, ts, Align::Right);
    return r;
}

// Limits (not original when Unlimited; re/notes/limits.md): order limit (64 units per group
// order, applies at once) and unit limit (1000 objects per side, used by the next new game).
void limitChoices(Ui& ui, Settings& s, const SDL_FRect& orders, const SDL_FRect& units) {
    int ol = s.unlimitedOrders ? 1 : 0;
    if (ui.choice(ruleRow(ui, orders, g_ruleRef && s.unlimitedOrders != g_ruleRef->unlimitedOrders), tr("Order limit"), ol, trList({"Original", "Unlimited"}))) s.unlimitedOrders = ol == 1;
    int ul = s.unlimitedUnits ? 1 : 0;
    if (ui.choice(ruleRow(ui, units, g_ruleRef && s.unlimitedUnits != g_ruleRef->unlimitedUnits), tr("Unit limit (new games)"), ul, trList({"Original", "Unlimited"}))) s.unlimitedUnits = ul == 1;
}

void displayAdjustRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row) {
    ui.slider(row(0), tr("Brightness"), s.brightness, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust,
              signedText(s.brightness));
    ui.slider(row(1), tr("Contrast"), s.contrast, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust,
              signedText(s.contrast));
    char g[16];
    std::snprintf(g, sizeof g, "%.2f", double(s.gamma) / 100.0);
    ui.slider(row(2), tr("Gamma"), s.gamma, Settings::kMinGamma, Settings::kMaxGamma, g);
    ui.slider(row(3), tr("Saturation"), s.saturation, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust,
              signedText(s.saturation));
    const SDL_FRect r3 = row(4);
    const SDL_FRect lr = leftHalf(r3);
    const float bw = std::min(lr.w, std::max(lr.w * 0.6f, ui.textWidth(tr("Reset picture"), ui.textScale) + 20 * ui.textScale));
    if (ui.button(SDL_FRect{lr.x, r3.y, bw, r3.h}, tr("Reset picture"), ButtonStyle::Normal, s.displayAdjusted())) s.resetDisplayAdjust();
    const SDL_FRect pr{lr.x + bw + 8, r3.y + 2, r3.x + r3.w - (lr.x + bw + 8), r3.h - 4};
    if (!s.enhanced()) {
        const float ts = ui.textScale;
        ui.text(tr("Enhanced / 3D only"), pr.x + pr.w - 4, r3.y + (r3.h - ui.textHeight(ts)) / 2, theme::kDim, ts, Align::Right);
        return;
    }
    // Test pattern: 12 grey steps (sRGB codes; 0 / 8 / 16 / 28 should stay distinguishable from black),
    // then sand, red, green, blue.
    static const Uint8 kGrey[] = {0, 8, 16, 28, 44, 64, 92, 124, 160, 196, 228, 255};
    static const Colour kColours[] = {{214, 168, 104, 255}, {200, 40, 32, 255}, {48, 160, 60, 255}, {40, 72, 200, 255}};
    const int n = int(std::size(kGrey)) + int(std::size(kColours));
    const float cw = pr.w / float(n + 1);  // one step of gap before the colours
    for (int i = 0; i < int(std::size(kGrey)); ++i)
        ui.fill(SDL_FRect{std::floor(pr.x + i * cw), pr.y, std::ceil(cw), pr.h}, Colour{kGrey[i], kGrey[i], kGrey[i], 255});
    for (int i = 0; i < int(std::size(kColours)); ++i)
        ui.fill(SDL_FRect{std::floor(pr.x + (i + 1 + int(std::size(kGrey))) * cw), pr.y, std::ceil(cw) - 1, pr.h}, kColours[i]);
}

// The same first row on Graphics > Display and the pause menu's Graphics tab.
void resolutionAndHud(Ui& ui, Settings& s, const SDL_FRect& r, HudWidthEditor* editor) {
    if (!s.desktopSidebar() || !editor) {
        resolutionOrScale(ui, s, r);
        return;
    }
    resolutionOrScale(ui, s, leftHalf(r));
    int w = 0, h = 0, gameW, gameH;
    scaledOutputSize(ui.renderer(), w, h);
    const auto frame = hudFrame(ui, s, w, h, gameW, gameH);
    using Limits = render::HudBounds;
    const auto limits = Limits::fits(w, h, s.hudAspect) ? Limits::centered(gameW, gameH, s.hudAspect, s.hudWidthRatio)
                                                       : Limits{0, gameW};
    const SDL_FRect field = rightHalf(r);
    const float ts = ui.textScale, y = field.y + (field.h - ui.textHeight(ts)) / 2;
    const bool adjustable = gameW > Limits::minimum(gameW, gameH);
    std::string value = tr("Full");
    const render::HudWidthStops stops{gameW, gameH, w, h};
    if (stops.available(s.hudAspect))
        value = std::to_string(s.hudAspect) + ":9";
    else if (limits.width() < gameW)
        value = std::to_string(int(std::lround(limits.width() * frame.w / gameW))) + " px";
    const float buttonW = std::min(field.w * 0.4f, std::max(48 * ts, ui.textWidth(tr("Set..."), ts) + 18 * ts));
    const SDL_FRect button{field.x + field.w - buttonW - 5 * ts, field.y + 2, buttonW, field.h - 4};
    const float labelX = field.x + 8 * ts, valueX = button.x - 8 * ts;
    const float room = valueX - labelX - ui.textWidth(value, ts) - 5 * ts;
    ui.text(ui.ellipsize(tr("HUD width"), std::max(0.f, room), ts), labelX, y, theme::kText, ts);
    ui.text(value, valueX, y, adjustable ? theme::kAccent : theme::kDim, ts, Align::Right);
    if (ui.button(button, ui.ellipsize(tr("Set..."), buttonW - 4, ts), ButtonStyle::Normal, adjustable)) {
        editor->open(s);
        ui.resetFocus(0);
    }
    if (const auto* help = render::optionHelp("HUD width")) ui.describe(field, help->text);
}

// Not original, per-game rules (new games): the starport frigate retries a blocked delivery (PR #44; a carryall delivery
// over a building's exit tile goes to the nearest free tile instead of hovering for ever) and buildings /
// concrete may go on map row 0 (issue #28, as the community patch). Their hover descriptions come from the option
// help table (render/ui_text_option_help.inc), like every row's.
void ruleToggles(Ui& ui, Settings& s, const SDL_FRect& r0, const SDL_FRect& r1) {
    ui.toggle(ruleRow(ui, r0, g_ruleRef && s.starportRetry != g_ruleRef->starportRetry), tr("Retry blocked deliveries"), s.starportRetry);
    ui.toggle(ruleRow(ui, r1, g_ruleRef && s.buildTopRow != g_ruleRef->buildTopRow), tr("Build on the top row of the map"), s.buildTopRow);
}

}  // namespace

// Shared by Options and Setup. No campaign or current game state is changed here.
int soundOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row) {
    int i = 0;
    {
        // Off / on / include the startup intro.
        int cut = !s.cutscenes ? 0 : s.introOnStartup ? 2 : 1;
        if (ui.choice(row(i++), tr("Cutscenes"), cut, {tr("Off"), tr("On"), tr("On + intro")})) {
            s.cutscenes = cut > 0;
            s.introOnStartup = cut == 2;
        }
    }
    ui.slider(row(i++), tr("Music volume"), s.musicVolume);
    {
        int shuffle = s.musicShuffle ? 1 : 0;
        if (ui.choice(row(i++), tr("Skirmish music"), shuffle, {tr("Original (one track)"), tr("Shuffle")})) s.musicShuffle = shuffle == 1;
    }
    ui.slider(row(i++), tr("Sound volume"), s.soundVolume);
    return i;
}

void setRunningRules(const Settings* running) { g_ruleRef = running; }

// Options -> General (the game rows; the page adds language, volumes, folders): game speed, announcer | frame time.
int generalGameRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row) {
    // Retain a legacy slider value until the player actually changes the rate.
    int speed = Settings::speedStep(s.gameSpeed);
    if (ui.choice(row(0), render::trf("Game speed (%d ticks/s)", s.ticksPerSecond()), speed, Settings::speedLabels()))
        s.gameSpeed = Settings::speedValues[speed];
    announcerChoice(ui, s, leftHalf(row(1)));
    ui.toggle(rightHalf(row(1)), tr("Frame time"), s.perfOverlay);  // the frame-time overlay (App::drawPerfOverlay)
    // Not original: automatic saves (GitHub #16; Session::autoSaveTick, three rotating autosave slots).
    {
        static const int kMinutes[] = {0, 5, 10, 15};
        int a = 0;
        for (int i = 0; i < 4; ++i)
            if (kMinutes[i] == s.autoSave) a = i;
        if (ui.choice(row(2), tr("Auto save"), a, trList({"Off", "5 min", "10 min", "15 min"}))) s.autoSave = kMinutes[a];
    }
    int menus = static_cast<int>(s.menuStyle);
    if (ui.choice(row(3), tr("Menu style"), menus, trList({"Follow graphics", "Enhanced", "Original"})))
        s.menuStyle = static_cast<Settings::MenuStyle>(menus);
    return kGeneralGameRows;
}

// Options -> Controls.
int controlsOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row, const std::function<void()>& openKeys) {
    // Mouse controls | attack-move (not original; game/attack_move.cpp).
    int controls = s.controls == Settings::Controls::Modern ? 1 : 0;
    if (ui.choice(leftHalf(row(0)), tr("Mouse controls"), controls, trList({"Original", "Modern"}))) {
        s.controls = controls == 1 ? Settings::Controls::Modern : Settings::Controls::Original;
        s.controlsChosen = true;  // never ask the first-run controls question after this
    }
    ui.toggle(rightHalf(row(0)), tr("Attack-move (A)"), s.attackMove);
    // ScrollRate 4..150 pixels per frame (default 20; the original stops at 40).
    ui.slider(row(1), tr("Scroll speed"), s.scrollRate, Settings::kMinScrollRate, Settings::kMaxScrollRate, std::to_string(s.scrollRate));
    scrollDeviceChoice(ui, s, row(2));
    // Not original: the tactical pause (Space; platform/session.cpp).
    if (s.controls == Settings::Controls::Original) {  // (the right button only deselects with Original controls)
        ui.toggle(leftWide(row(3)), tr("Tactical pause (Space)"), s.tacticalPause);
        ui.toggle(rightNarrow(row(3)), tr("Drag keeps selection"), s.rightDragKeepsSelection);
    } else {
        ui.toggle(leftHalf(row(3)), tr("Tactical pause (Space)"), s.tacticalPause);
        // Not original (Slon, Discord 2026-12-18; Session::attackMoveOnRight): which button gives the armed attack-move.
        int amc = s.attackMoveConfirm == Settings::AttackMoveConfirm::LeftClick ? 1 : 0;
        if (ui.choice(rightHalf(row(3)), tr("Attack-move confirm"), amc, trList({"Right click", "Left click"})))
            s.attackMoveConfirm = amc == 1 ? Settings::AttackMoveConfirm::LeftClick : Settings::AttackMoveConfirm::RightClick;
    }
    // Smooth motion (render-only interpolation) | camera inertia / eased zoom (not original; platform/camera_smooth.hpp).
    ui.toggle(leftHalf(row(4)), tr("Smooth unit motion"), s.smoothMotion);
    ui.toggle(rightHalf(row(4)), tr("Smooth camera"), s.smoothCamera);
    // Not original: counted / infinite unit queues (re/notes/economy.md §10) | factory rally points (game/rally.cpp).
    int pq = s.extendedQueue() ? 1 : 0;
    if (ui.choice(leftHalf(row(5)), tr("Production queue"), pq, trList({"Original", "Extended"})))
        s.productionQueue = pq == 1 ? Settings::ProductionQueue::Extended : Settings::ProductionQueue::Original;
    ui.toggle(rightHalf(row(5)), tr("Factory rally points"), s.rallyPoints);
    ui.toggle(leftHalf(row(6)), tr("Upgrade reminder"), s.upgradeReminder);  // not original: the UPGRADE button pulses
    // Not original: the pointer size in Enhanced / 3D (GitHub #20; App::drawCursor).
    {
        static const char* const kSizes[] = {"auto", "100", "150", "200", "300"};
        int c = 0;
        for (int i = 0; i < 5; ++i)
            if (s.cursorSize == kSizes[i]) c = i;
        if (ui.choice(rightHalf(row(6)), tr("Cursor size"), c, trList({"Auto", "100%", "150%", "200%", "300%"}))) s.cursorSize = kSizes[c];
    }
    minimapNavChoice(ui, s, row(7));
    // Not original: Shift + N adds control group N to the selection (GitHub #21; Modern controls only).
    if (s.controls == Settings::Controls::Modern) ui.toggle(row(10), tr("Shift + group key adds the group"), s.shiftAddsGroup);
    // Not original (Slovnoslon, YouTube 2026-12-08): the Modern double-click type selection with the Original controls.
    else ui.toggle(row(10), tr("Double-click selects type"), s.doubleClickOriginal);
    // Not original (0.0.6): double-click range (TAK02), box select without harvesters (l0cal, Deimos_Fresh), Push drag
    // scrolling (a ModDB guest) - Settings::doubleClickRadius / boxSelectHarvesters / dragScroll.
    {
        static const int kRadius[] = {0, 5, 10, 15};
        int d = 0;
        for (int i = 0; i < 4; ++i)
            if (kRadius[i] == s.doubleClickRadius) d = i;
        if (ui.choice(row(8), tr("Double-click selects"), d, trList({"On screen", "Within 5 cells", "Within 10 cells", "Within 15 cells"})))
            s.doubleClickRadius = kRadius[d];
        ui.toggle(leftHalf(row(9)), tr("Box select harvesters"), s.boxSelectHarvesters);
        int ds = s.dragScroll == Settings::DragScroll::Push ? 1 : s.dragScroll == Settings::DragScroll::Off ? 2 : 0;
        if (ui.choice(rightHalf(row(9)), tr("Drag scrolling"), ds, trList({"Grab", "Push", "Off"})))
            s.dragScroll = ds == 1 ? Settings::DragScroll::Push : ds == 2 ? Settings::DragScroll::Off : Settings::DragScroll::Grab;
    }
    // Not original (owner 2026-12-09; platform/last_enemies.*): the last few units of a computer side without buildings
    // pulse on the minimap / radar, and markers at the screen edge point at them.
    ui.toggle(leftHalf(row(12)), tr("Show last enemies"), s.showLastEnemies);
    // Not original (rodion-dolin, GitHub #75 review; App::updateMouseConfine): the pointer kept in the window (stereo: in
    // one eye's picture). Not on touch devices.
    if constexpr (!kDevicePlatform) ui.toggle(rightHalf(row(12)), tr("Confine mouse"), s.mouseConfine);
    // Not original (co-op awareness; strategyfun and MrChaser, YouTube co-op stream; the owner): an ally's placement
    // footprint, pings and camera frame (presentation only).
    ui.toggle(row(13), tr("Show partner's cursor / pings / camera"), s.showPartnerAwareness);
    // Not original (Slovnoslon, YouTube 2026-12-08; Session::playSoundEvents): "unit ready" for every unit or only the
    // last one of a factory's queue.
    int ur = s.unitReadySpeech == Settings::UnitReadySpeech::OrderComplete ? 1 : 0;
    if (ui.choice(row(14), tr("Unit ready announcement"), ur, trList({"Every unit", "When the order is complete"})))
        s.unitReadySpeech = ur == 1 ? Settings::UnitReadySpeech::OrderComplete : Settings::UnitReadySpeech::EveryUnit;
    // Not original (LongJohnNova / CTLN7, Discord; DaveKing12345, GitHub #97; game/order_queue.cpp): Shift + order appends
    // to the units' order lists (Modern controls only) | target lines (Enhanced / 3D presentation).
    if (s.controls == Settings::Controls::Modern) {
        ui.toggle(leftHalf(row(15)), tr("Shift queues orders"), s.shiftQueue);
        {
            int tl = static_cast<int>(s.targetLines);
            if (ui.choice(rightHalf(row(15)), tr("Target lines"), tl, trList({"Off", "Brief", "Always"}))) s.targetLines = static_cast<Settings::TargetLines>(tl);
        }
    } else {
        {
            int tl = static_cast<int>(s.targetLines);
            if (ui.choice(row(15), tr("Target lines"), tl, trList({"Off", "Brief", "Always"}))) s.targetLines = static_cast<Settings::TargetLines>(tl);
        }
    }
    ui.toggle(row(16), tr("Group repair buttons"), s.repairButtons);
    // Not original: the key rebinding page (GitHub #41; platform/key_bindings_page.hpp).
    if (openKeys) {
        const KeyPreset kp = activeKeyPreset(s.keys);
        static const char* const kPresetNames[] = {"Default", "Original", "Modern", "WASD", "Custom"};
        const std::string label = std::string(tr(keyBindingsRowLabel())) + ":  " + tr(kPresetNames[static_cast<int>(kp)]) + "  >";
        if (ui.button(row(11), label)) openKeys();
        if (const render::OptionHelp* h = render::optionHelp(keyBindingsRowLabel())) ui.describe(row(11), h->text);
    }
    return kControlsOptionRows;
}

// Options -> Game rules: what a NEW game uses (the movement rule, the unit limit, the starport and top row rules, the
// computer players' AI) plus the order limit and the cheat switch.
void infantryTurnsChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int value = s.infantryTurns ? 1 : 0;
    if (ui.choice(r, tr("Infantry turns"), value, trList({"Original", "On the move"}))) s.infantryTurns = value == 1;
}

void factoryQueuesChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int value = s.factoryQueues ? 1 : 0;
    const auto row = ruleRow(ui, r, g_ruleRef && s.factoryQueues != g_ruleRef->factoryQueues);
    if (ui.choice(row, tr("Factory queues"), value, trList({"Shared", "Independent"}))) s.factoryQueues = value == 1;
}

void veterancyChoice(Ui& ui, Settings& s, const SDL_FRect& r) {
    int value = s.veterancy ? 1 : 0;
    if (ui.choice(ruleRow(ui, r, g_ruleRef && s.veterancy != g_ruleRef->veterancy), tr("Veterancy"), value, trList({"Off", "On"}))) s.veterancy = value == 1;
}

int rulesOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row) {
    // Not original: Modern movement (game/modern_move.cpp); a rule of the game, chosen when it starts.
    int mv = s.modernMovement ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(0), g_ruleRef && s.modernMovement != g_ruleRef->modernMovement), tr("Unit movement (new games)"), mv, trList({"Original", "Modern"}))) s.modernMovement = mv == 1;
    int next = 1;
    if (s.graphics != Settings::Graphics::Original) {
        infantryTurnsChoice(ui, s, row(next++));
        veterancyChoice(ui, s, row(next++));
    }
    factoryQueuesChoice(ui, s, row(next++));
    limitChoices(ui, s, row(next + 1), row(next));
    ruleToggles(ui, s, row(next + 2), row(next + 3));
    next += 4;
    ui.toggle(ruleRow(ui, row(next++), g_ruleRef && s.cheats != g_ruleRef->cheats), tr("Cheats"), s.cheats);  // not original: the cheat menu (Ctrl+Shift+C)
    // Not original: the computer players' attack logic (game/ai_modern.cpp); a rule of the game, chosen when it starts.
    int ai = s.modernAi ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.modernAi != g_ruleRef->modernAi), tr("AI (new games)"), ai, trList({"Original", "Modern"}))) s.modernAi = ai == 1;
    // Not original (GitHub #90; World::setModernAiScaling, with "AI: Modern" only): waves sized to the enemy's strength.
    int as = s.aiScaleToPlayer ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.aiScaleToPlayer != g_ruleRef->aiScaleToPlayer), tr("AI strength"), as, trList({"Fixed", "Scale to player"}))) s.aiScaleToPlayer = as == 1;
    ui.toggle(ruleRow(ui, row(next++), g_ruleRef && s.wallRepair != g_ruleRef->wallRepair), tr("Wall repair"), s.wallRepair);  // not original (Wolfblade / TAK02, Discord; World::wallRepair)
    // Not original (Duke Falcon, forum.dune2k.com; World::starportOrderLimit): units per starport order.
    int sl = starportLimitIndex(s.starportOrderLimit);
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.starportOrderLimit != g_ruleRef->starportOrderLimit), tr("Starport order limit"), sl, starportLimitNames())) s.starportOrderLimit = kStarportLimitChoices[sl];
    // Not original (owner 2026-12-09; World::ignoreLastHarvesters): a computer side without buildings is not kept alive
    // by its unarmed vehicles.
    int le = s.ignoreLastHarvesters ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.ignoreLastHarvesters != g_ruleRef->ignoreLastHarvesters), tr("Last enemy units"), le, trList({"Original", "Ignore harvesters"}))) s.ignoreLastHarvesters = le == 1;
    // Not original (X3M, Discord 2026-12-05; World::wormsEatThumpers): a worm that reaches a deployed thumper eats it.
    int wt = s.wormsEatThumpers ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.wormsEatThumpers != g_ruleRef->wormsEatThumpers), tr("Worms eat thumpers"), wt, trList({"Original", "On"}))) s.wormsEatThumpers = wt == 1;
    // Not original (Module and TAK02, Discord #suggestions; World::freeHarvester): a side with a refinery and no
    // harvester left gets one by carryall.
    int fh = s.freeHarvester ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.freeHarvester != g_ruleRef->freeHarvester), tr("Free harvester"), fh, trList({"Original", "On"}))) s.freeHarvester = fh == 1;
    // Not original (Slon, Discord; World::noBuildingDecay / fireOnTheMove): concrete not needed (full health, no decay, no
    // concrete offered); turrets fire while
    // driving. Also used by the skirmish Rules tab.
    int bd = s.noBuildingDecay ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.noBuildingDecay != g_ruleRef->noBuildingDecay), tr("Concrete"), bd, trList({"Original", "Not needed"}))) s.noBuildingDecay = bd == 1;
    int fm = s.fireOnTheMove ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.fireOnTheMove != g_ruleRef->fireOnTheMove), tr("Firing on the move"), fm, trList({"Original", "On"}))) s.fireOnTheMove = fm == 1;
    next += rules007Choices(ui, s, row, next);  // (0.0.7: Build speed, Multiplayer-only units, Idle harvesters, Start positions)
    // Not original (the owner, after strategyfun and MrChaser's co-op stream; World::coopScaleEnemies): the co-op
    // lobbies' default "Enemy strength".
    int es = std::clamp(s.coopEnemyStrength, 0, 2);
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.coopEnemyStrength != g_ruleRef->coopEnemyStrength), tr("Co-op enemy strength"), es, trList({"Normal", "Co-op (scaled)", "Hard co-op"}))) s.coopEnemyStrength = es;
    // Not original (Mihail, Discord; snowgoos and strategyfun, YouTube; game/fog.hpp): areas no own unit sees turn grey
    // and hide the enemy. Single player and skirmish; a multiplayer game takes the lobby's rule.
    int fw = s.fogOfWar ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.fogOfWar != g_ruleRef->fogOfWar), tr("Fog of war"), fw, trList({"Off", "On"}))) s.fogOfWar = fw == 1;
    // Not original (disorderforever-cmd, GitHub #90; World::pushInfantry): a building placed over your own soldiers
    // sends them off and goes up once they have left. New games; a multiplayer game takes the lobby's rule.
    int pi = s.pushInfantry ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.pushInfantry != g_ruleRef->pushInfantry), tr("Building placement"), pi, trList({"Original", "Push infantry"}))) s.pushInfantry = pi == 1;
    // The 1998 CD's data only (docs/cd-vs-106.md): its own 1.00 rules or 1.06's (online play with 1.06 / Gruntmods).
    if (formats::installedDataIsCd()) {
        int r = static_cast<int>(s.cdRules);
        if (ui.choice(row(next++), tr("Game rules (1998 CD data)"), r, trList({"Auto", "1.00 (as installed)", "1.06"}))) {
            s.cdRules = static_cast<Settings::CdRules>(r);
            formats::setCdRules106(s.cdRules != Settings::CdRules::Installed);
        }
    }
    return next;
}

int rulesOptionRowCount(const Settings& s) {
    // (+2: Slon's rules; + kRules007Rows: the 0.0.7 rules; +1: Fog of war; +1: AI strength; +1: Building placement)
    return 19 + kRules007Rows + (s.graphics == Settings::Graphics::Original ? 0 : 2) + formats::installedDataIsCd();
}

// Not original, the 0.0.7 per-game rules: "Build speed" (DaveKing12345, GitHub #86; World::buildSpeedPercent),
// "Multiplayer-only units" (DaveKing12345, GitHub #88; World::noMpOnlyUnits), "Idle harvesters" (MrChaser and
// strategyfun, YouTube co-op stream; World::idleHarvesters) and "Start positions" (Pirate667, Discord #suggestions;
// skirmish setup). Also used by the skirmish Rules tab.
int rules007Choices(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row, int first) {
    int next = first;
    int bs = buildSpeedIndex(s.buildSpeed);
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.buildSpeed != g_ruleRef->buildSpeed), tr("Build speed"), bs, buildSpeedNames())) s.buildSpeed = kBuildSpeedChoices[bs];
    int mu = s.noMpOnlyUnits ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.noMpOnlyUnits != g_ruleRef->noMpOnlyUnits), tr("Multiplayer-only units"), mu, trList({"On", "Off"}))) s.noMpOnlyUnits = mu == 1;
    int ih = s.idleHarvesters ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.idleHarvesters != g_ruleRef->idleHarvesters), tr("Idle harvesters"), ih, trList({"Original", "Back to work"}))) s.idleHarvesters = ih == 1;
    int ss = s.sharedStarts ? 1 : 0;
    if (ui.choice(ruleRow(ui, row(next++), g_ruleRef && s.sharedStarts != g_ruleRef->sharedStarts), tr("Start positions"), ss, trList({"Original", "Shared"}))) s.sharedStarts = ss == 1;
    return next - first;
}

std::vector<std::string> buildSpeedNames() {
    return {tr("Original"), "1.5x", "2x", "3x"};
}

int buildSpeedIndex(int percent) {
    for (int i = 0; i < 4; ++i)
        if (kBuildSpeedChoices[i] == percent) return i;
    return 0;
}

std::vector<std::string> starportLimitNames() {
    return {std::string(tr("Original")) + " (6)", "10", "15", "20", tr("Unlimited"), tr("6 per starport")};
}

std::string starportLimitName(int limit) {
    return starportLimitNames()[static_cast<std::size_t>(starportLimitIndex(limit))];
}

int starportLimitIndex(int limit) {
    for (int i = 0; i < 6; ++i)
        if (kStarportLimitChoices[i] == limit) return i;
    return 0;
}

std::string percentText(int v) { return std::to_string(v) + "%"; }

namespace {
// Eye separation / Convergence outside 3D: the dim "3D only" note between the label (and its (i) mark) and the track, as
// the other rows note it - the slider stays editable (the value waits for the 3D view). Skipped when it does not fit.
void stereo3dOnlyNote(Ui& ui, const Settings& s, const SDL_FRect& r, const std::string& label) {
    if (s.threeD()) return;
    const float ts = ui.textScale;
    const float trackX = r.x + r.w * 0.48f;  // (Ui::sliderImpl's track)
    const SDL_FRect m = ui.infoRect(r, label);
    const float left = render::optionHelp(label) ? m.x + m.w : r.x + 10 * ts + ui.textWidth(label, ts);
    const std::string note = tr("3D only");
    const float right = trackX - 10 * ts;
    if (right - ui.textWidth(note, ts) < left + 8 * ts) return;
    ui.text(note, right, r.y + (r.h - ui.textHeight(ts)) / 2, theme::kDim, ts, Align::Right);
}
}  // namespace

void stereoSeparationSlider(Ui& ui, Settings& s, const SDL_FRect& r) {
    const std::string label = tr("Eye separation");
    ui.slider(r, label, s.stereoSeparation, Settings::kMinStereoSeparation, Settings::kMaxStereoSeparation,
              percentText(s.stereoSeparation));
    stereo3dOnlyNote(ui, s, r, label);
}
void stereoConvergenceSlider(Ui& ui, Settings& s, const SDL_FRect& r) {
    const std::string label = tr("Convergence");
    ui.slider(r, label, s.stereoConvergence, Settings::kMinStereoConvergence, Settings::kMaxStereoConvergence,
              percentText(s.stereoConvergence));
    stereo3dOnlyNote(ui, s, r, label);
}

// Horizon OS stereo composition (platform/horizon_stereo.hpp): Off / On (native Full SBS), no Swap eyes.
int stereoRowCount(const Settings& s) {
    if (s.stereo == Settings::Stereo::Off) return 1;
    return horizon::available() ? 3 : 4;
}

void stereoRows(Ui& ui, Settings& s, const std::function<void(const std::function<void(const SDL_FRect&)>&)>& row) {
    const bool native = horizon::available();
    row([&](const SDL_FRect& r) {
        if (native) {
            int on = s.stereo != Settings::Stereo::Off ? 1 : 0;
            if (ui.choice(r, tr("Stereo"), on, trList({"Off", "On"})))
                s.stereo = on ? Settings::Stereo::FullSbs : Settings::Stereo::Off;
            return;
        }
        int st = static_cast<int>(s.stereo);
        if (ui.choice(r, tr("Stereo"), st,
                      trList({"Off", "Side by side (full)", "Side by side (half)", "Side by side (true aspect)", "Top-bottom (full)",
                              "Top-bottom (half)"})))
            s.stereo = static_cast<Settings::Stereo>(st);
    });
    if (s.stereo == Settings::Stereo::Off) return;
    row([&](const SDL_FRect& r) { stereoSeparationSlider(ui, s, r); });
    row([&](const SDL_FRect& r) { stereoConvergenceSlider(ui, s, r); });
    if (!native) row([&](const SDL_FRect& r) { ui.toggle(r, tr("Swap eyes"), s.stereoSwap); });
}

int inGameGraphicsRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& position, HudWidthEditor& hudEditor) {
    const Settings::PresetValues before = s.presetValues();
    resolutionAndHud(ui, s, position(0), &hudEditor);
    const int sidebarRows = s.enhanced() && s.desktopSidebar() ? 1 : 0;
    if (sidebarRows) sidebarChoice(ui, s, position(1));
    const auto rowIn = [&](int i) { return position(i + sidebarRows); };
    // The rows below keep the numbers they had when this list held every in-game option (14 and up: panel ...),
    // shifted down by the 10 rows that moved to the General / Controls / Rules tabs.
    const auto row = [&](int i) { return rowIn(i >= 14 ? i - 10 : i); };
    // Render resolution | (2D) the shroud's look / (3D) the sun shadow map.
    renderChoice(ui, s, leftHalf(rowIn(1)));
    if (s.threeD()) ui.toggle(rightHalf(rowIn(1)), tr("Sun shadows"), s.shadows3d);
    else shroudLookChoice(ui, s, rightHalf(rowIn(1)));  // (3D: row 15)
    // Enhanced presentation (docs/enhanced-graphics.md): art | effects, health bars | shroud.
    artChoice(ui, s, leftHalf(rowIn(2)));
    effectsChoice(ui, s, rightHalf(rowIn(2)));
    healthChoice(ui, s, leftHalf(rowIn(3)), "Health");
    shroudChoice(ui, s, rightHalf(rowIn(3)));
    int n = 4;  // rows 0..3 (the lambda above shifts the later ones)
    // Enhanced / 3D (not original): panel transparency | terrain (2D: Original tiles / Upscaled /
    // Designed / Faithful; 3D: the original tiles on the heightfield or the designed materials,
    // "Designed" (terrain v2) or "Faithful" (v3, laid out after the original tiles; short names:
    // the in-game row is half as wide), then the classic view key.
    if (s.enhanced()) {
        panelChoice(ui, s, leftHalf(row(14)));
        if (s.threeD()) terrain3dChoice(ui, s, rightHalf(row(14)));
        else terrain2dChoice(ui, s, rightHalf(row(14)));
        timeOfDayChoice(ui, s, leftHalf(row(15)));
        lightingChoice(ui, s, rightHalf(row(15)));
        if (s.threeD()) {
            classicViewChoice(ui, s, leftHalf(row(16)));
            packToggleNote(ui, OptionalPack::ReimaginedModels);
            ui.toggle(rightHalf(row(16)), tr("Reimagined (experimental)"), s.reimagined);
            packHint(ui, rightHalf(row(16)), tr("Reimagined (experimental)"), OptionalPack::ReimaginedModels, true);
        } else {
            classicViewChoice(ui, s, row(16));
        }
        touchLayoutChoice(ui, s, leftHalf(row(17)));
        phoneUiSizeChoice(ui, s, rightHalf(row(17)));
        // Effects intensity | 3D: the Reimagined ground clutter (both apply live).
        if (s.threeD()) {
            effectsIntensityChoice(ui, s, leftHalf(row(18)));
            groundDetailChoice(ui, s, rightHalf(row(18)));
        } else {
            // Enhanced 2D: effects intensity | vehicle wrecks (docs/enhanced-graphics.md "Vehicle wrecks").
            effectsIntensityChoice(ui, s, leftHalf(row(18)));
            ui.toggle(rightHalf(row(18)), tr("Vehicle wrecks"), s.vehicleWrecks);
            // The wind: dust haze shadows | sand drift gusts (docs/enhanced-graphics.md "Dust haze and sand drift").
            ui.toggle(leftHalf(row(19)), tr("Dust haze"), s.dustHaze);
            ui.toggle(rightHalf(row(19)), tr("Sand drift"), s.sandDrift);
        }
        // 3D: the Reimagined atmosphere - dust haze | ground dust (docs/3d-mode.md "Dust haze", "Vehicle dust trails"),
        // then the aerial haze (docs/3d-mode.md "Aerial haze") | the world beyond the map ("World beyond the map").
        int r0 = 22;  // (2D: the wind row 19, the wildlife | infantry size row 20, the storm lightning row 21)
        if (s.threeD()) {
            dustRows(ui, s, leftHalf(row(19)), rightHalf(row(19)));
            ui.toggle(leftHalf(row(20)), tr("Aerial haze"), s.aerialHaze);
            surroundChoice(ui, s, rightHalf(row(20)));
            // docs/3d-mode.md "Realistic grade" | "Vehicle wrecks"
            ui.toggle(leftHalf(row(21)), tr("Realistic grade"), s.naturalGrade);
            ui.toggle(rightHalf(row(21)), tr("Vehicle wrecks"), s.vehicleWrecks);
            // docs/3d-mode.md "Photo terrain" | "Ambient occlusion"
            packToggleNote(ui, OptionalPack::PhotoTerrain);
            ui.toggle(leftHalf(row(22)), tr("Photo terrain"), s.photoTerrain);
            packHint(ui, leftHalf(row(22)), tr("Photo terrain"), OptionalPack::PhotoTerrain, true);
            ui.toggle(rightHalf(row(22)), tr("Ambient occlusion"), s.ambientOcclusion);
            // docs/3d-mode.md "Sand drift" | "Wildlife" (render/wildlife.*)
            ui.toggle(leftHalf(row(23)), tr("Sand drift"), s.sandDrift);
            ui.toggle(rightHalf(row(23)), tr("Wildlife"), s.wildlife);
            infantrySizeChoice(ui, s, leftHalf(row(24)));  // Settings::infantryScale (render only)
            infantry3dChoice(ui, s, rightHalf(row(24)));   // Settings::infantry3d: models | original sprites
            shroudLookChoice(ui, s, leftHalf(row(25)));    // Settings::shroudLook (2D: row 1)
            // The Sandstorm shroud's lightning (docs/enhanced-graphics.md "Storm lightning"; 2D: row 21).
            ui.toggle(rightHalf(row(25)), tr("Storm lightning"), s.stormLightning);
            ui.toggle(leftHalf(row(26)), tr("Tilt with zoom"), s.tiltWithZoom);  // docs/3d-mode.md "Tilt with zoom"
            zoomLimitChoice(ui, s, rightHalf(row(26)));  // Settings::zoomLimit (2D: row 21)
            ui.toggle(leftHalf(row(27)), tr("Epic sandworm"), s.epicSandworm);
            // Latest | Previous (lighter) models (Settings::modelVersion; owner, TAK02, Nixon, Discord).
            modelVersionChoice(ui, s, rightHalf(row(27)));
            // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability"; owner 2026-12-18: reachable in 3D too):
            // silhouettes | bold selection - one row past the panel's height, so the 3D tab scrolls a little.
            ui.toggle(leftHalf(row(28)), tr("Unit silhouettes"), s.unitSilhouettes);
            ui.toggle(rightHalf(row(28)), tr("Bold selection"), s.boldSelection);
            // Decoration props (docs/decoration-props.md): our props where the original tiles paint wrecks / bones.
            ui.toggle(leftHalf(row(29)), tr("Decoration props"), s.decorProps);
            r0 = 30;
        } else {
            // Enhanced 2D: the wildlife (docs/enhanced-graphics.md "Wildlife"; render/wildlife.*) | infantry size.
            ui.toggle(leftHalf(row(20)), tr("Wildlife"), s.wildlife);
            infantrySizeChoice(ui, s, rightHalf(row(20)));  // Settings::infantryScale (render only)
            // The Sandstorm shroud's lightning (docs/enhanced-graphics.md "Storm lightning"; 3D: row 25).
            ui.toggle(leftHalf(row(21)), tr("Storm lightning"), s.stormLightning);
            zoomLimitChoice(ui, s, rightHalf(row(21)));  // Settings::zoomLimit (3D: row 26)
            // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability"; 3D: silhouettes | bold selection on row
            // 28, the rest on the Graphics page only): silhouettes | bold selection, infantry halo | unit names.
            ui.toggle(leftHalf(row(22)), tr("Unit silhouettes"), s.unitSilhouettes);
            ui.toggle(rightHalf(row(22)), tr("Bold selection"), s.boldSelection);
            ui.toggle(leftHalf(row(23)), tr("Infantry halo"), s.infantryHalo);
            ui.toggle(rightHalf(row(23)), tr("Unit names"), s.unitNames);
            // The live vehicle / soldier models: Latest | Previous (lighter) (Settings::modelVersion; 3D: row 27).
            modelVersionChoice(ui, s, leftHalf(row(24)));
            // Decoration props (docs/decoration-props.md): sprites of our props where the tiles paint wrecks / bones.
            ui.toggle(rightHalf(row(24)), tr("Decoration props"), s.decorProps);
            r0 = 25;
        }
        if (s.desktopSidebar()) {
            const auto r = row(r0++);
            minimapLookChoice(ui, s, leftHalf(r));
            if (s.fieldOrders()) producerDockChoice(ui, s, rightHalf(r));
            else productionMenuChoice(ui, s, rightHalf(r));
        } else minimapLookChoice(ui, s, row(r0++));
        // Display adjustments: the battlefield behind the options shows them live.
        displayAdjustRows(ui, s, [&](int i) { return row(r0 + i); });
        n = r0 - 10 + kDisplayAdjustRows;  // Stereo starts after Reset picture in either mode.
    }
    // Stereo (platform/stereo.hpp), under every graphics mode (not part of a preset): as the Display group of the main
    // menu's Graphics page, after this mode's rows.
    stereoRows(ui, s, [&](const std::function<void(const SDL_FRect&)>& draw) { draw(rowIn(n++)); });
    s.noteGraphicsEdit(before);
    return n + sidebarRows;
}

namespace {

// A group header of the Graphics page: the name, a note on the right (dim) and a rule below.
float header(Ui& ui, const OptionListLayout& L, float y, const char* label, const char* note = nullptr) {
    const SDL_FRect r = L.rect(y, L.headerH);
    const float ts = ui.textScale;
    const float ty = r.y + r.h - ui.textHeight(ts) - 3;
    ui.text(tr(label), r.x + 4, ty, theme::kAccent, ts);
    if (note) ui.text(tr(note), r.x + r.w - 4, ty, theme::kDim, ts, Align::Right);
    ui.fill(SDL_FRect{r.x, r.y + r.h - 1, r.w, 1}, Colour{150, 102, 52, 140});
    return L.headerH + L.gap;
}

}  // namespace

namespace {
int gRedesignOverride = -1;
}

void overrideRedesignArtPackInstalled(int v) { gRedesignOverride = v; }

bool redesignArtPackInstalled() {
    if (gRedesignOverride >= 0) return gRedesignOverride > 0;
    static bool any = false;
    static int gen = -1;
    if (gen != render::ArtPack::generation()) {
        gen = render::ArtPack::generation();
        any = false;
        // (the downloaded main pack counts even when its pack.ini names no kind)
        for (const std::string& p : render::ArtPack::available())
            any = any || render::ArtPack::isRedesign(p) || p.rfind("opend2k-redesign", 0) == 0;
    }
    return any;
}

void setActiveGpuDriver(const char* driver) { gActiveGpuDriver = driver ? driver : ""; }

float displayOptionList(Ui& ui, Settings& s, const OptionListLayout& L, float y0, SDL_Window* window) {
    float y = y0;
    resolutionAndHud(ui, s, L.rect(y, L.rowH), L.hudEditor);
    y += L.rowH + L.gap;
    const SDL_FRect r = L.rect(y, L.rowH);
    if (ui.toggle(leftHalf(r), tr("Fullscreen"), s.fullscreen) && window) window_mode::setFullscreen(window, s.fullscreen);
    renderChoice(ui, s, rightHalf(r));
    y += L.rowH + L.gap;
    if constexpr (!kDevicePlatform) {  // (touch devices are always full screen at their own resolution)
        fullscreenScaleChoice(ui, s, L.rect(y, L.rowH));
        y += L.rowH + L.gap;
    }
    const SDL_FRect r2 = L.rect(y, L.rowH);
    touchLayoutChoice(ui, s, leftHalf(r2));
    phoneUiSizeChoice(ui, s, rightHalf(r2));
    y += L.rowH + L.gap;
    const SDL_FRect r3 = L.rect(y, L.rowH);
    vsyncChoice(ui, s, leftHalf(r3));
    fpsLimitChoice(ui, s, rightHalf(r3));
    y += L.rowH + L.gap;
    // HDR: rendering (Enhanced / 3D, Modern lighting) and the EDR / HDR display output, under every tab.
    const SDL_FRect r4 = L.rect(y, L.rowH);
    ui.toggle(leftHalf(r4), tr("HDR rendering"), s.hdr);
    hdrOutputChoice(ui, s, rightHalf(r4));
    y += L.rowH + L.gap;
    // Stereo (platform/stereo.hpp), under every tab: not part of a preset,
    // independent of the graphics mode. The output's format (the menus, movies and 2D views stay flat in both eyes),
    // then while it is on the 3D view's two independent depth controls (render3d/camera3d.hpp Camera3D::stereoEye;
    // outside 3D noted "3D only", still editable) and Swap eyes. All apply live (also on the battlefield: the live
    // adjust bar).
    stereoRows(ui, s, [&](const std::function<void(const SDL_FRect&)>& draw) {
        draw(L.rect(y, L.rowH));
        y += L.rowH + L.gap;
    });
    // Brightness, Contrast, Gamma, Saturation, Reset + test pattern (Enhanced / 3D).
    displayAdjustRows(ui, s, [&](int i) { return L.rect(y + float(i) * (L.rowH + L.gap), L.rowH); });
    y += kDisplayAdjustRows * (L.rowH + L.gap);
#if defined(_WIN32)
    gpuDriverChoice(ui, s, L.rect(y, L.rowH));
    y += L.rowH + L.gap;
#endif
    return y - y0;
}

float graphicsOptionListHeight(const OptionListLayout& L, const Settings& s) {
    return 11 * (L.headerH + L.gap) + (30 + int(s.desktopSidebar()) + kDisplayOptionRows + stereoRowCount(s)) * (L.rowH + L.gap);
}

float graphicsOptionList(Ui& ui, Settings& s, const OptionListLayout& L, float y0, SDL_Window* window, PictureProbe* probe) {
    const Settings::PresetValues before = s.presetValues();
    const char* enhancedOnly = s.enhanced() ? nullptr : "Enhanced / 3D only";
    float y = y0;
    PictureOption hovered = PictureOption::None, focused = PictureOption::None;
    int hoverDir = 1;
    // Wraps one widget: notes it when it is under the mouse / has the focus (the previews).
    auto pic = [&](PictureOption o, auto&& draw) {
        const int id0 = ui.widgetCount();
        draw();
        const int id1 = ui.widgetCount();
        if (ui.hoverId() >= id0 && ui.hoverId() < id1) hovered = o, hoverDir = ui.hoverDir();
        if (ui.focus() >= id0 && ui.focus() < id1) focused = o;
    };
    auto row = [&](auto&& draw) {
        draw(L.rect(y, L.rowH));
        y += L.rowH + L.gap;
    };
    if (L.group == GraphicsGroup::All || L.group == GraphicsGroup::Effects) {
        y += header(ui, L, y, "Mode", Settings::modelPackInstalled() ? nullptr : Settings::kNeeds3dPackNote);
        row([&](const SDL_FRect& r) { pic(PictureOption::Mode, [&] { modeChoice(ui, s, r); }); });
        y += header(ui, L, y, "Terrain", enhancedOnly);
        row([&](const SDL_FRect& r) { pic(PictureOption::Terrain2D, [&] { terrain2dChoice(ui, s, r); }); });
        if (L.getArtPack && !redesignArtPackInstalled()) {
            // No redesign pack: "Original" here means the 1998 sprites - offer the download.
            const SDL_FRect hr = L.rect(y, L.headerH);
            header(ui, L, y, "Art", nullptr);
            const float bw = std::min(hr.w * 0.5f, ui.textWidth(tr("Get the art pack"), ui.textScale * 0.85f) + 16 * ui.textScale);
            if (ui.button(SDL_FRect{hr.x + hr.w - bw, hr.y + 1, bw, hr.h - 3}, tr("Get the art pack"), ButtonStyle::Primary, true, 0.85f))
                L.getArtPack();
            y += L.headerH + L.gap;
        } else {
            y += header(ui, L, y, "Art", enhancedOnly);
        }
        row([&](const SDL_FRect& r) { pic(PictureOption::Art, [&] { artChoice(ui, s, r); }); });
        y += header(ui, L, y, "Effects", enhancedOnly);
        row([&](const SDL_FRect& r) {
            pic(PictureOption::Effects, [&] { effectsChoice(ui, s, leftHalf(r)); });
            effectsIntensityChoice(ui, s, rightHalf(r));
        });
        row([&](const SDL_FRect& r) {
            vehicleAnimationChoice(ui, s, leftHalf(r));
            // Vehicles drive round corners, turrets slew (render/smooth_drive.hpp; not part of the preset match).
            ui.toggle(rightHalf(r), tr("Smooth driving"), s.smoothDriving);
        });
        // Vehicle wrecks (with Modern effects): a destroyed vehicle stays a few seconds as a charred hulk - Enhanced 2D its
        // darkened sprite (docs/enhanced-graphics.md "Vehicle wrecks"), Reimagined 3D its burning model (docs/3d-mode.md
        // "Vehicle wrecks"). Off = it vanishes in its explosion.
        // | Wildlife (Enhanced 2D and 3D; docs/enhanced-graphics.md "Wildlife"): a few small desert animals - mice, hawks,
        // bats at night, scorpions - render only, never on shrouded cells.
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Vehicle wrecks"), s.vehicleWrecks);
            ui.toggle(rightHalf(r), tr("Wildlife"), s.wildlife);
        });
        // The wind (Enhanced 2D and Reimagined 3D, one switch each): the dust haze - soft shadows of high dust veils
        // drifting over the map (docs/enhanced-graphics.md "Dust haze and sand drift", docs/3d-mode.md "Dust haze") |
        // the sand drift - rare gusts of sand skimming the open sand (docs/3d-mode.md "Sand drift").
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Dust haze"), s.dustHaze);
            ui.toggle(rightHalf(r), tr("Sand drift"), s.sandDrift);
        });
        y += header(ui, L, y, "Lighting", enhancedOnly);
        row([&](const SDL_FRect& r) {
            pic(PictureOption::TimeOfDay, [&] { timeOfDayChoice(ui, s, leftHalf(r)); });
            pic(PictureOption::Lighting, [&] { lightingChoice(ui, s, rightHalf(r)); });
        });
        // (The Headlights Warm | Natural row is hidden in 0.0.4: Natural is buggy, back in 0.0.5; docs/ROADMAP.md.)
        y += header(ui, L, y, "Quality", enhancedOnly);
        // (HDR rendering / HDR display moved to Display, under every tab: owner 2026-11-13)
        row([&](const SDL_FRect& r) {
            pic(PictureOption::Quality, [&] { qualityChoice(ui, s, leftHalf(r)); });
            pic(PictureOption::Msaa, [&] { msaaChoice(ui, s, rightHalf(r)); });
        });
        row([&](const SDL_FRect& r) {
            pic(PictureOption::Aniso, [&] { anisoChoice(ui, s, leftHalf(r)); });
            resolution3dChoice(ui, s, rightHalf(r));
        });
        row([&](const SDL_FRect& r) { upscale3dChoice(ui, s, rightHalf(r)); });  // (under 3D resolution)
        y += header(ui, L, y, "Shroud", enhancedOnly);
        // The edge | what covers the unexplored ground (black / a drifting sandstorm haze).
        row([&](const SDL_FRect& r) {
            pic(PictureOption::Shroud, [&] { shroudChoice(ui, s, leftHalf(r)); });
            shroudLookChoice(ui, s, rightHalf(r));
        });
        // The Sandstorm look's lightning: rare soft flashes deep inside the storm (off: none at all).
        row([&](const SDL_FRect& r) { ui.toggle(r, tr("Storm lightning"), s.stormLightning); });
    }
    if (L.group == GraphicsGroup::All || L.group == GraphicsGroup::Interface) {
        y += header(ui, L, y, "Interface", enhancedOnly);
        if (s.desktopSidebar())
            row([&](const SDL_FRect& r) {
                sidebarChoice(ui, s, leftHalf(r));
                if (s.fieldOrders()) producerDockChoice(ui, s, rightHalf(r));
                else productionMenuChoice(ui, s, rightHalf(r));
            });
        row([&](const SDL_FRect& r) { minimapLookChoice(ui, s, r); });
        row([&](const SDL_FRect& r) { pic(PictureOption::Panel, [&] { panelChoice(ui, s, r); }); });
        row([&](const SDL_FRect& r) { pic(PictureOption::HealthBars, [&] { healthChoice(ui, s, r, "Health bars"); }); });
        row([&](const SDL_FRect& r) { groupNumbersChoice(ui, s, r); });
        row([&](const SDL_FRect& r) { infantrySizeChoice(ui, s, r); });
        // Latest | Previous (lighter) models (Settings::modelVersion: the models-previous pack, 3D and the Enhanced 2D
        // live models; owner, TAK02, Nixon, Discord).
        row([&](const SDL_FRect& r) { modelVersionChoice(ui, s, r); });
        // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability"; Enhanced 2D and 3D, render only): own units seen
        // through buildings | bold selection marks, a ring under soldiers | the sandworm's health bar, the name of the unit
        // under the pointer | a soft fade at the map's edge.
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Unit silhouettes"), s.unitSilhouettes);
            ui.toggle(rightHalf(r), tr("Bold selection"), s.boldSelection);
        });
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Infantry halo"), s.infantryHalo);
            ui.toggle(rightHalf(r), tr("Sandworm health bar"), s.wormHealthBar);
        });
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Unit names"), s.unitNames);
            ui.toggle(rightHalf(r), tr("Soft map edge"), s.softMapEdge);
        });
        // How much of the map the view may show zoomed out (Settings::zoomLimit; 3D: also a tilt cap).
        row([&](const SDL_FRect& r) { zoomLimitChoice(ui, s, r); });
    }
    if (L.group == GraphicsGroup::All || L.group == GraphicsGroup::ThreeD) {
        y += header(ui, L, y, "3D", !Settings::modelPackInstalled() ? Settings::kNeeds3dPackNote : s.threeD() ? nullptr : "3D only");
        row([&](const SDL_FRect& r) { pic(PictureOption::Terrain3D, [&] { terrain3dChoice(ui, s, r); }); });
        row([&](const SDL_FRect& r) {
            pic(PictureOption::Shadows, [&] { ui.toggle(leftHalf(r), tr("Sun shadows"), s.shadows3d); });
            pic(PictureOption::Models3D, [&] { models3dChoice(ui, s, rightHalf(r)); });
        });
        // The PS1 disc's models were made for one fixed camera (open backs): with them the 3D camera keeps its
        // default yaw (Renderer3D::constrainPose; tilt and zoom still work) - say why under the row.
        if (s.models3d == Settings::Models3D::Ps1) {
            const float h = L.rowH * 0.8f;  // (page units, as the rows)
            const SDL_FRect r = L.rect(y, h);
            ui.text(tr(kPs1FixedCameraNote), r.x + r.w - 4, r.y + (r.h - ui.textHeight(ui.textScale)) / 2, theme::kDim, ui.textScale,
                    Align::Right);
            y += h + L.gap;
        }
        // The infantry: the models or the original sprites standing in the 3D scene (GitHub issue #6).
        row([&](const SDL_FRect& r) { infantry3dChoice(ui, s, r); });
        row([&](const SDL_FRect& r) { ui.toggle(r, tr("Epic sandworm"), s.epicSandworm); });
        // The "Reimagined" look (docs/3d-mode.md "Reimagined"): the 3D preset has it, 3D Classic not (part of their match).
        row([&](const SDL_FRect& r) {
            packToggleNote(ui, OptionalPack::ReimaginedModels);
            ui.toggle(r, tr("Reimagined look (experimental)"), s.reimagined);
            packHint(ui, r, tr("Reimagined look (experimental)"), OptionalPack::ReimaginedModels, true);
        });
        // Its ground clutter (docs/3d-mode.md "Ground clutter"; render3d/ground_clutter.*).
        row([&](const SDL_FRect& r) { groundDetailChoice(ui, s, r); });
        // Its atmosphere: dust behind vehicles and round new buildings | its aerial perspective: the far part of a tilted
        // view fades into a warm desert haze (+ a gentle bloom). (Dust haze and Sand drift: under Effects, 2D and 3D.)
        row([&](const SDL_FRect& r) {
            ui.toggle(leftHalf(r), tr("Ground dust"), s.groundDust);
            ui.toggle(rightHalf(r), tr("Aerial haze"), s.aerialHaze);
        });
        // Its world beyond the map: a decorative desert around the battlefield instead of the void, and a little
        // camera travel past the edges (docs/3d-mode.md "World beyond the map"; render3d/surround.*).
        row([&](const SDL_FRect& r) { surroundChoice(ui, s, r); });
        // Its camera: the view lowers towards the horizon as you zoom in (docs/3d-mode.md "Tilt with zoom").
        row([&](const SDL_FRect& r) { ui.toggle(r, tr("Tilt with zoom"), s.tiltWithZoom); });
        // Its natural colour grade (docs/3d-mode.md "Realistic grade"): calmer ground, rust spice, darker dusty models,
        // a filmic grade, ground occlusion. Off = the vivid look.
        row([&](const SDL_FRect& r) { ui.toggle(r, tr("Realistic grade"), s.naturalGrade); });
        // Its photographed ground (docs/3d-mode.md "Photo terrain": the CC0 scans of the photo terrain pack instead of
        // the procedural detail; without the pack the procedural ground stays) | its screen-space ambient occlusion
        // (docs/3d-mode.md "Ambient occlusion": soft creases where things meet, on the sky light only).
        row([&](const SDL_FRect& r) {
            packToggleNote(ui, OptionalPack::PhotoTerrain);
            ui.toggle(leftHalf(r), tr("Photo terrain"), s.photoTerrain);
            packHint(ui, leftHalf(r), tr("Photo terrain"), OptionalPack::PhotoTerrain, true);
            ui.toggle(rightHalf(r), tr("Ambient occlusion"), s.ambientOcclusion);
        });
        // How placed building models appear (render/building_dropin.hpp, render/building_assemble.hpp; not part of the preset match).
        row([&](const SDL_FRect& r) {
            int bp = static_cast<int>(s.buildingPlacement);
            if (ui.choice(r, tr("Building animation"), bp, trList({"Rise from rock", "Drop-in", "Assemble"})))
                s.buildingPlacement = static_cast<Settings::BuildingPlacement>(bp);
        });
    }
    if (L.group == GraphicsGroup::All || L.group == GraphicsGroup::Display) {
        y += header(ui, L, y, "Display", "Not part of a preset");
        y += displayOptionList(ui, s, L, y, window);
        y += header(ui, L, y, "Classic view", enhancedOnly);
        row([&](const SDL_FRect& r) { classicViewChoice(ui, s, r); });
    }
    if (probe) *probe = hovered != PictureOption::None ? PictureProbe{hovered, hoverDir} : PictureProbe{focused, 1};
    s.noteGraphicsEdit(before);
    return y - y0;
}

bool stepPictureOption(Settings& s, PictureOption o, int dir) {
    auto cyc = [dir](int v, int n) { return ((v + dir) % n + n) % n; };
    using P = PictureOption;
    switch (o) {
    case P::Mode: s.graphics = static_cast<Settings::Graphics>(cyc(static_cast<int>(s.graphics), 3)); return true;
    case P::Terrain2D: s.terrain2d = static_cast<Settings::Terrain2D>(cyc(static_cast<int>(s.terrain2d), 4)); return true;
    case P::Art: {
        static const std::vector<std::string> packs = render::ArtPack::available();  // as artChoice
        std::vector<std::string> values = {"original", "upscaled"};
        for (const auto& p : packs) values.push_back(p);
        int i = 1;
        for (std::size_t k = 0; k < values.size(); ++k)
            if (values[k] == s.artPack) i = int(k);
        s.artPack = values[std::size_t(cyc(i, int(values.size())))];
        return true;
    }
    case P::Effects: s.effects = s.effects == Settings::Effects::Modern ? Settings::Effects::Classic : Settings::Effects::Modern; return true;
    case P::TimeOfDay: s.timeOfDay = static_cast<Settings::TimeOfDay>(cyc(static_cast<int>(s.timeOfDay), 5)); return true;
    case P::Lighting: s.lighting = s.lighting == Settings::Lighting::Modern ? Settings::Lighting::Classic : Settings::Lighting::Modern; return true;
    case P::Quality: {
        const int q = static_cast<int>(s.quality());
        int n = cyc(q, 4);
        if (n == 3) n = cyc(n, 4);  // "Custom" is not a step
        s.applyQuality(static_cast<Settings::Quality>(n));
        return true;
    }
    case P::Hdr: s.hdr = !s.hdr; return true;
    case P::Msaa: {
        const int m = cyc(s.msaa >= 4 ? 2 : s.msaa >= 2 ? 1 : 0, 3);
        s.msaa = m == 2 ? 4 : m == 1 ? 2 : 1;
        return true;
    }
    case P::Aniso: {
        const int a = cyc(s.aniso >= 16 ? 2 : s.aniso >= 4 ? 1 : 0, 3);
        s.aniso = a == 2 ? 16 : a == 1 ? 4 : 1;
        return true;
    }
    case P::Shroud: s.shroud = s.shroud == Settings::Shroud::Soft ? Settings::Shroud::Classic : Settings::Shroud::Soft; return true;
    case P::Panel: s.activePanel() = static_cast<Settings::PanelTransparency>(cyc(static_cast<int>(s.activePanel()), 3)); return true;
    case P::HealthBars: s.healthBars = static_cast<Settings::HealthBars>(cyc(static_cast<int>(s.healthBars), 5)); return true;
    case P::Terrain3D: s.terrain3d = static_cast<Settings::Terrain3D>(cyc(static_cast<int>(s.terrain3d), 3)); return true;
    case P::Shadows: s.shadows3d = !s.shadows3d; return true;
    case P::Models3D: s.models3d = static_cast<Settings::Models3D>(cyc(static_cast<int>(s.models3d), 2)); return true;  // New, PS1
    case P::None: break;
    }
    return false;
}

void setPictureOption(Settings& dst, const Settings& src, PictureOption o) {
    using P = PictureOption;
    switch (o) {
    case P::Mode: dst.graphics = src.graphics; break;
    case P::Terrain2D: dst.terrain2d = src.terrain2d; break;
    case P::Art: dst.artPack = src.artPack; break;
    case P::Effects: dst.effects = src.effects; break;
    case P::TimeOfDay: dst.timeOfDay = src.timeOfDay; break;
    case P::Lighting: dst.lighting = src.lighting; break;
    case P::Quality:
        dst.hdr = src.hdr;
        dst.msaa = src.msaa;
        dst.aniso = src.aniso;
        break;
    case P::Hdr: dst.hdr = src.hdr; break;
    case P::Msaa: dst.msaa = src.msaa; break;
    case P::Aniso: dst.aniso = src.aniso; break;
    case P::Shroud: dst.shroud = src.shroud; break;
    case P::Panel: dst.activePanel() = src.activePanel(); break;
    case P::HealthBars: dst.healthBars = src.healthBars; break;
    case P::Terrain3D: dst.terrain3d = src.terrain3d; break;
    case P::Shadows: dst.shadows3d = src.shadows3d; break;
    case P::Models3D: dst.models3d = src.models3d; break;
    case P::None: break;
    }
}

const char* pictureOptionLabel(PictureOption o) {
    static const char* const kLabels[] = {"",         "Graphics mode", "Terrain",       "Art",
                                          "Effects",  "Time of day",   "Lighting",      "Quality",
                                          "HDR rendering", "Anti-aliasing (3D)", "Texture filtering (3D)", "Shroud",
                                          "Panel transparency", "Health bars", "3D terrain", "Sun shadows", "3D models"};
    return kLabels[static_cast<int>(o)];
}

std::string pictureOptionValue(const Settings& s, PictureOption o) {
    using P = PictureOption;
    auto pick = [](int i, std::initializer_list<const char*> names) {
        const int n = int(names.size());
        return std::string(tr(names.begin()[std::clamp(i, 0, n - 1)]));
    };
    switch (o) {
    case P::Mode: return pick(static_cast<int>(s.graphics), {"Original", "Enhanced", "3D"});
    case P::Terrain2D: return pick(static_cast<int>(s.terrain2d), {"Original tiles", "Upscaled", "Designed", "Faithful"});
    case P::Art: return s.artPack == "original" ? tr("Original") : s.artPack == "upscaled" || s.artPack.empty() ? tr("Upscaled") : s.artPack;
    case P::Effects: return pick(static_cast<int>(s.effects), {"Classic", "Modern"});
    case P::TimeOfDay: return pick(static_cast<int>(s.timeOfDay), {"Day", "Dawn", "Dusk", "Night", "Cycle"});
    case P::Lighting: return pick(static_cast<int>(s.lighting), {"Classic", "Modern"});
    case P::Quality: return pick(static_cast<int>(s.quality()), {"Low", "Medium", "High", "Custom"});
    case P::Hdr: return pick(s.hdr ? 1 : 0, {"Off", "On"});
    case P::Msaa: return pick(s.msaa >= 4 ? 2 : s.msaa >= 2 ? 1 : 0, {"Off", "2x", "4x"});
    case P::Aniso: return pick(s.aniso >= 16 ? 2 : s.aniso >= 4 ? 1 : 0, {"Off", "4x", "16x"});
    case P::Shroud: return pick(static_cast<int>(s.shroud), {"Classic", "Soft"});
    case P::Panel: return pick(static_cast<int>(s.activePanel()), {"Off", "Light", "Medium"});
    case P::HealthBars: return pick(static_cast<int>(s.healthBars), {"Selected", "Buildings", "Damaged", "Always", "Selected + hover"});
    case P::Terrain3D: return pick(static_cast<int>(s.terrain3d), {"Original tiles", "Designed", "Faithful"});
    case P::Shadows: return pick(s.shadows3d ? 1 : 0, {"Off", "On"});
    case P::Models3D: return pick(static_cast<int>(s.models3d), {"New (art pack)", "PS1"});
    case P::None: break;
    }
    return {};
}

int languageOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row) {
    namespace lang = formats::lang;
    const int cp = lang::activeCodepage();
    const lang::Sources& src = languageSources();
    // Offered: every language with at least one part available, plus the current pick.
    std::vector<lang::Id> ids;
    std::vector<std::string> labels;
    const auto selected = lang::fromCode(languageCode(s));
    for (lang::Id id : lang::kAll) {
        if (!lang::availability(id, src).any() && selected != id) continue;
        ids.push_back(id);
        labels.push_back(id == lang::Id::ChineseSimplified && !src.zhOwnText.empty()
                             ? lang::nativeName(id)
                             : lang::displayName(id, cp));
    }
    int cur = 0;
    for (std::size_t i = 0; i < ids.size(); ++i)
        if (selected == ids[i]) cur = int(i);
    if (!ids.empty() && ui.choice(row(0), tr("Language"), cur, labels)) {
        s.language = lang::code(ids[std::size_t(cur)]);
        s.languageText = s.languageVoices = s.languageMovies = "";  // one pick switches everything
        s.languageChosen = true;
    }
    // Advanced: each part from any language ("Same" = the language above).
    static const char* const kShort[lang::kCount] = {"EN", "FR", "DE", "ES", "RU PS1", "RU PC", "RU", "UK", "简体中文", "NL"};
    auto part = [&](const SDL_FRect& r, const char* label, std::string& value, bool lang::Availability::*has) {
        std::vector<std::string> opts = {tr("Same")};
        std::vector<std::optional<lang::Id>> codes = {std::nullopt};
        const auto selectedPart = lang::fromCode(value);
        for (lang::Id id : lang::kAll) {
            if (!(lang::availability(id, src).*has) && selectedPart != id) continue;
            opts.push_back(id == lang::Id::ChineseSimplified && src.zhOwnText.empty()
                               ? lang::englishName(id) : kShort[static_cast<int>(id)]);
            codes.push_back(id);
        }
        int i = 0;
        for (std::size_t k = 0; k < codes.size(); ++k)
            if (codes[k] == selectedPart) i = int(k);
        if (ui.choice(r, tr(label), i, opts)) {
            const auto code = codes[std::size_t(i)];
            value = code ? lang::code(*code) : "";
            s.languageChosen = true;
        }
    };
    const SDL_FRect r1 = row(1), r2 = row(2);
    const float half = std::floor(r1.w / 2);
    part(SDL_FRect{r1.x, r1.y, half - 4, r1.h}, "Text", s.languageText, &lang::Availability::text);
    part(SDL_FRect{r1.x + half + 4, r1.y, r1.w - half - 4, r1.h}, "Voices", s.languageVoices, &lang::Availability::voices);
    part(SDL_FRect{r2.x, r2.y, half - 4, r2.h}, "Cutscenes", s.languageMovies, &lang::Availability::movies);
    // (the same label as the Cutscenes On / Off row below: its own description)
    ui.describe(SDL_FRect{r2.x, r2.y, half - 4, r2.h}, tr("The language of the story videos. Same = the language chosen above."));
    // What the chosen language lacks (falls back to English), e.g. "needs the Russian PS1 disc image".
    if (const auto id = lang::fromCode(languageCode(s))) {
        const lang::Availability a = lang::availability(*id, src);
        const std::string hint = a.needs.empty() ? std::string(tr("Advanced: mix text, voices, cutscenes")) : std::string(tr(a.needs));
        const float ts = ui.textScale;
        ui.text(ui.ellipsize(hint, r2.w - half - 16 * ts, ts), r2.x + half + 10 * ts, r2.y + (r2.h - ui.textHeight(ts)) / 2,
                a.needs.empty() ? theme::kDim : theme::kBad, ts);
    }
    // Russian text: the Fargus translation alone, with our fixes, or OpenD2K's own text (Settings::russianText;
    // docs/languages.md, docs/russian-translation-review.md). Shown only when the text language is Russian (owner
    // request). Without a Fargus folder the text is OpenD2K's whatever is chosen (formats resolve()).
    const std::string textLang = s.languageText.empty() ? s.language : s.languageText;
    const auto textId = lang::fromCode(textLang);
    const bool russianText = textId && lang::isRussian(*textId);
    if (russianText && lang::availability(lang::Id::RussianPc, src).text) {
        const lang::RuText cur = lang::ruTextFromCode(s.russianText).value_or(lang::RuText::Fixes);
        int fx = cur == lang::RuText::Fargus ? 0 : cur == lang::RuText::Fixes ? 1 : 2;
        const bool fargus = !src.translation.textDir.empty();
        const bool have = !src.ruFixesDir.empty();
        if (ui.choice(row(3), tr("Russian text"), fx,
                      trList({fargus ? "Fargus" : "Fargus (not found)",
                              !fargus ? "Fargus + fixes (not found)" : have ? "Fargus + fixes" : "Fargus + fixes (not found)",
                              src.ruOwnText.empty() ? "OpenD2K (not found)" : "OpenD2K"})))
            s.russianText = lang::ruTextCode(fx == 0 ? lang::RuText::Fargus : fx == 1 ? lang::RuText::Fixes : lang::RuText::OpenD2K);
    }
    return kLanguageOptionRows;
}

}  // namespace d2k::platform
