// Setup is another view of the existing options. A visit never reapplies a preset
// unless the player selects one. File imports still belong to the normal importers.
#include "platform/menu.hpp"
#include "platform/app_update.hpp"
#include "platform/game_options.hpp"
#include "platform/menu_starts.hpp"
#include "platform/option_clips.hpp"
#include "platform/pad_glyphs.hpp"
#include "platform/platform_info.hpp"
#include "platform/preset_previews.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::platform {
using render::tr;

namespace {
using Step = SetupStep;
using Preset = Settings::GraphicsPreset;

struct Topic {
    const char* id;
    const char* title;
    const char* brief;
    const char* clip;
};

constexpr Topic topics[]{
    {"news", "New in this version", "Keep your current settings or try the new options.", "models-3d"},
    {"preset", "Graphics preset", "Choose a starting look.", "graphics-mode"},
    {"controls", "Controls", "Choose how you give orders.", "smooth-unit-motion"},
    {"general", "General", "Set the game speed, menus and automatic saves.", "frame-time"},
    {"effects", "Look and feel", "Adjust terrain, lighting and effects.", "lighting"},
    {"interface", "Interface", "Tune the sidebar, minimap and unit markers.", "production-menu"},
    {"3d", "3D", "Adjust models, shadows and the camera.", "sun-shadows"},
    {"display", "Display", "Choose your resolution and picture settings.", "display-adjust"},
    {"rules", "Game rules", "Set the defaults for new games.", "factory-queues"},
    {"mods", "Mods", "Choose mods and their order.", ""},
    {"sound", "Sound", "Set music, sound and intro playback.", ""},
    {"language", "Language", "Choose text, voices and movie languages.", ""},
    {"movies", "Cutscenes", "Add movies from your game files.", ""},
    {"art", "Art pack", "Add redesigned units and 3D terrain.", "art"},
    {"models", "PS1 models", "Use your own PlayStation disc image.", "models-3d"},
    {"voices", "AI voices", "Choose optional voice packs.", ""},
};
static_assert(std::size(topics) == std::size_t(Step::Count));

constexpr const char* presetNames[]{"Original", "Enhanced", "3D", "3D Classic"};
const char* presetNote(int i, bool installed, bool can3d) {
    switch (i) {
    case 0:
        return "The 1998 game, exactly: the original pixels, sidebar, shroud and effects.";
    case 1:
        return installed ? "Modern 2D: redesigned units and buildings, designed terrain, lighting, modern effects and the modern panel."
                         : "Modern 2D: designed terrain, lighting, modern effects and the modern panel, with the original 1998 unit and "
                           "building sprites.";
    case 2:
        return can3d ? "A 2.5D battlefield: 3D models, 3D terrain with sun shadows, modern effects."
                     : "A 2.5D battlefield with 3D models. Needs the art pack.";
    default:
        return can3d ? "The original 1998 tiles on the 3D battlefield, with 3D models."
                     : "The original 1998 tiles in 3D. Needs the art pack.";
    }
}

void checkMark(Ui& ui, float x, float y, float side, Colour colour) {
    auto* r = ui.renderer();
    SDL_SetRenderDrawColor(r, colour.r, colour.g, colour.b, colour.a);
    const int weight = std::max(1, int(std::round(side * .13f)));
    for (int i = 0; i < weight; ++i) {
        const SDL_FPoint points[]{{x, y + i}, {x + side * .36f, y + side * .34f + i}, {x + side, y - side * .42f + i}};
        SDL_RenderLines(r, points, 3);
    }
}

// File and audio steps have no gameplay clip. Use the same copper and teal as
// the option controls. These illustrations need no files, fonts or game data.
void illustration(Ui& ui, const SDL_FRect& r, Step step) {
    constexpr Colour cyan{92, 187, 172, 255}, shadow{24, 17, 14, 255};
    ui.gradient(r, Colour{31, 37, 35, 255}, shadow);
    auto point = [&](float x, float y) { return SDL_FPoint{r.x + r.w * x / 160, r.y + r.h * y / 100}; };
    auto rect = [&](float x, float y, float w, float h, Colour c) {
        const auto p = point(x, y);
        ui.fill({p.x, p.y, w * r.w / 160, h * r.h / 100}, c);
    };
    auto triangle = [&](float a, float b, float c, float d, float e, float f, Colour col) {
        const SDL_FColor tint{col.r / 255.f, col.g / 255.f, col.b / 255.f, 1.f};
        const SDL_Vertex v[]{{point(a, b), tint, {}}, {point(c, d), tint, {}}, {point(e, f), tint, {}}};
        SDL_RenderGeometry(ui.renderer(), nullptr, v, 3, nullptr, 0);
    };
    if (step == Step::Mods) {
        for (int i = 0; i < 3; ++i) {
            const float top = 14.f + i*25;
            rect(17, top, 126, 20, {74, 58, 42, 255});
            rect(23, top + 5, 10, 10, i == 2 ? shadow : cyan);
            if (i != 2) checkMark(ui, point(24, top+10).x, point(24, top+10).y, r.h*.07f, shadow);
            rect(40, top + 5, i == 1 ? 46 : 57, 3, theme::kTitle);
            rect(40, top + 12, 67, 2, theme::kDim);
            if (i > 0) triangle(121, top + 12, 126, top + 6, 131, top + 12, cyan);
            else triangle(121, top + 7, 126, top + 13, 131, top + 7, cyan);
        }
    } else if (step == Step::Movies) {
        rect(0, 20, 160, 60, Colour{101, 56, 28, 255});
        triangle(0, 57, 99, 31, 151, 72, Colour{189, 109, 48, 255});
        triangle(0, 54, 160, 28, 160, 80, Colour{215, 144, 63, 255});
        triangle(0, 41, 160, 80, 0, 80, Colour{116, 70, 37, 255});
        for (int i = 0; i < 10; ++i)
            for (int y : {8, 85}) rect(5 + i * 16, y, 8, 7, theme::kDim);
        triangle(71, 32, 71, 72, 103, 52, shadow);
        triangle(68, 29, 68, 69, 100, 49, theme::kTitle);
    } else if (step == Step::Language) {
        rect(23, 18, 75, 42, cyan);
        triangle(40, 56, 40, 74, 60, 56, cyan);
        for (int i = 0; i < 3; ++i) rect(35, 29 + 8 * i, i == 2 ? 23 : 47, 3, shadow);
        rect(64, 39, 76, 45, shadow);
        rect(67, 42, 70, 39, theme::kTitle);
        triangle(124, 76, 124, 91, 105, 76, theme::kTitle);
        for (int i = 0; i < 3; ++i) rect(84 + 15 * i, 59, 6, 6, shadow);
    } else {
        const bool voice = step == Step::Voices;
        constexpr int levels[]{2, 5, 11, 7, 3, 13, 28, 32, 20, 8, 5, 9, 5, 17, 23, 11, 5, 9, 20, 27, 34, 32, 15, 7, 13, 5, 3};
        for (int i = 0; i < 27; ++i) {
            const float h = levels[i];
            rect(13 + i * 5, 50 - h, 3, 2 * h, voice ? cyan : theme::kAccent);
        }
        rect(12, 86, 136, 1, theme::kEdge);
        if (voice) triangle(37, 86, 37, 96, 55, 86, cyan);
        else rect(102, 82, 5, 9, theme::kTitle);
    }
    ui.outline(r, theme::kEdge);
}
}  // namespace

void Menu::startSetup(SetupEntry why) {
    guide_.begin(why, settings_.graphics == Settings::Graphics::Original);
    modOptions_ = {};
    classicPickFailed_ = false;
    guideStepScroll_ = guideBodyScroll_ = guideHeight_ = guideHelpScroll_ = 0;
    guideFollow_ = true;
    guideTip_.clear();
    guideClip_.clear();
    if (why == SetupEntry::Install && !settings_.controlsChosen)
        settings_.controls = guide_.brief ? Settings::Controls::Original : Settings::Controls::Modern;
    open(MenuPage::Setup);
    SDL_Log("Setup guide: %s", why == SetupEntry::Install ? "new player" : why == SetupEntry::Update ? "update" : "options");
}

void Menu::leaveSetup() {
    // Skip keeps choices already made. A downgrade must not forget a newer visit.
    if (settings_.setupGuideVersion.empty() || formats::compareSemver(settings_.setupGuideVersion, appVersion()) < 0)
        settings_.setupGuideVersion = appVersion();
    settings_.controlsChosen = true;
    settings_.firstRunArtPackAsked = true;
    wantSave = true;
    const bool options = guide_.entry == SetupEntry::Options;
    guide_.entry = SetupEntry::None;
    if (options) optionsTab_ = int(OptionsTab::General);
    open(options ? MenuPage::Options : MenuPage::Main);
}

bool Menu::openSetupPreview(const std::string& name) {
    if (name == "setup" || name == "setup-new") {
        startSetup(SetupEntry::Install);
        return true;
    }
    for (int i = 0; i < int(Step::Count); ++i)
        if (name == std::string("setup-") + topics[i].id) {
            startSetup(i == 0 ? SetupEntry::Update : SetupEntry::Options);
            if (!guide_.visible(Step(i))) guide_.showAll();
            return guide_.go(Step(i));
        }
    return false;
}

void Menu::setupPreset(int index) {
    const auto chosen = Preset(index);
    if (Settings::isThreeDPreset(chosen) && !Settings::modelPackInstalled()) {
        // Use the welcome screen's deferred choice. Nothing is downloaded by selecting a card.
        welcomeWants3d_ = true;
        welcomeWanted3d_ = index;
    } else {
        welcomeWants3d_ = false;
        settings_.applyPreset(chosen);
    }
    guide_.setOriginal(chosen == Preset::Original);
    if (guide_.entry == SetupEntry::Install && !settings_.controlsChosen)
        settings_.controls = guide_.brief ? Settings::Controls::Original : Settings::Controls::Modern;
    wantSave = true;
}

float Menu::setupRows(MenuResult& res, const SDL_FRect& body, float rowH, float gap, float unit) {
    const auto step = guide_.current;
    auto& ui = ui_;
    auto& s = settings_;
    const float pitch = rowH + gap;
    auto row = [&](int i) { return SDL_FRect{body.x, body.y + i * pitch, body.w, rowH}; };
    auto action = [&](int i, const std::string& text, bool primary = false, bool enabled = true) {
        return ui.button(row(i), ui.ellipsize(text, body.w - 12 * unit, ui.textScale), primary ? ButtonStyle::Primary : ButtonStyle::Normal,
                         enabled);
    };
    auto openPacks = [&](bool voices = false) {
        artPackExtrasScroll_ = voices ? 1e6f : 0;
        openArtPackFrom("guide");
    };
    switch (step) {
    case Step::News: {
        constexpr Step links[]{Step::Models, Step::Mods, Step::Rules};
        const char* captions[]{"Use your own disc models in 3D Classic.",
                               "Choose mods and their order.",
                               "Let carryalls return repaired vehicles to a rally point."};
        const float descScale = phoneUi() ? ts_ : ts_ * 1.40f;
        const float h = std::max(rowH, std::min(body.h / 3 - gap, 2 * ui.textHeight(ui.textScale) + 18 * unit));
        for (int i = 0; i < 3; ++i) {
            const SDL_FRect r{body.x, body.y + i * (h + gap), body.w, h};
            const auto open = ui.button(r, "");
            const auto& topic = topics[std::size_t(links[i])];
            const float nameH = ui.textHeight(ui.textScale);
            const float top = r.y + (r.h - nameH - ui.textHeight(descScale) - unit) * .5f;
            {
                Ui::BoldScope bold(ui);
                ui.text(tr(topic.title), r.x + 9 * unit, top, theme::kTitle, ui.textScale);
            }
            ui.text(ui.ellipsize(tr(captions[i]), r.w - 24 * unit, descScale), r.x + 9 * unit, top + nameH + unit, theme::kText, descScale);
            if (open) {
                if (!guide_.visible(links[i])) guide_.showAll();
                guide_.go(links[i]);
            }
        }
        return 3 * (h + gap);
    }
    case Step::Preset: {
        const float w = (body.w - gap) * .5f;
        const float h = std::clamp((body.h - gap - 2 * unit) * .5f, phoneUi() ? 74 * unit : 82 * unit, 132 * unit);
        const int chosen = welcomeWants3d_ ? welcomeWanted3d_ : int(s.activePreset());
        const bool available = Settings::modelPackInstalled();
        for (int i = 0; i < 4; ++i) {
            const SDL_FRect r{body.x + (i % 2) * (w + gap), body.y + (i / 2) * (h + gap), w, h};
            const bool locked = i >= 2 && !available;
            const bool selected = i == chosen;
            if (ui.button(r, "", selected ? ButtonStyle::Primary : ButtonStyle::Normal)) setupPreset(i);
            const float pad = 4 * unit, labelH = ui.textHeight(ui.textScale) + pad;
            GraphicsPreviews::Picture pic;
            if (previews_ && !locked) pic = previews_->preset(i, s);
            else pic.unavailable = true;
            const SDL_FRect picture{r.x + pad, r.y + pad, r.w - 2 * pad, h - labelH - pad};
            drawPreviewCard(ui, picture, pic, i == 0 ? "1998" : i == 1 ? "2D" : "3D", locked ? tr("Needs the art pack") : nullptr, ts_);
            setup_ui::centred(ui, {r.x, r.y + h - labelH, r.w, labelH}, tr(presetNames[i]), ui.textScale,
                              selected ? theme::kTitle : theme::kText);
            if (selected) checkMark(ui, r.x + 10 * unit, r.y + h - labelH / 2, 10 * unit, theme::kTitle);
        }
        return 2 * h + gap;
    }
    case Step::General: {
        int n = generalGameRows(ui, s, row);
        if (action(n++, tr("Game data folder"))) open(MenuPage::DataDir);
        if (action(n++, tr("Updates"))) open(MenuPage::Updates);
        return n * pitch;
    }
    case Step::Controls:
        return pitch * controlsOptionRows(ui, s, row, [&] {
                   keyEditor_ = KeyEditorState{};
                   open(MenuPage::Keys);
               });
    case Step::Rules:
        return pitch * rulesOptionRows(ui, s, row);
    case Step::Mods:
        // ModOptions provides its own scroll view, including the action buttons above it.
        modOptions_.draw(ui, s, body, false);
        return body.h;
    case Step::Language:
        return pitch * languageOptionRows(ui, s, row);
    case Step::Sound:
        return pitch * soundOptionRows(ui, s, row);
    case Step::Effects:
    case Step::Interface:
    case Step::ThreeD:
    case Step::Display: {
        OptionListLayout layout;
        layout.rowH = rowH;
        layout.headerH = std::max(16 * unit, ui.textHeight(ts_) + 6 * unit);
        layout.gap = gap;
        layout.rect = [&](float y, float h) { return SDL_FRect{body.x, y, body.w, h}; };
        layout.getArtPack = [&] { openPacks(); };
        layout.group = step == Step::Effects     ? GraphicsGroup::Effects
                       : step == Step::Interface ? GraphicsGroup::Interface
                       : step == Step::ThreeD    ? GraphicsGroup::ThreeD
                                                 : GraphicsGroup::Display;
        const auto mode = s.graphics;
        const float content = graphicsOptionList(ui, s, layout, body.y, window_);
        if (s.graphics != mode) welcomeWants3d_ = false;
        return content;
    }
    case Step::Art:
    case Step::Voices: {
        const bool voices = step == Step::Voices;
        int line = 0;
        if (action(line++, voices ? tr("Choose voice packs") : artPackRowLabel(), true)) openPacks(voices);
        if (voices) {
            if (action(line++, tr("Language"))) guide_.go(Step::Language);
        } else {
            ui.toggle(row(line++), tr("Check for updates when Options opens"), s.artPackUpdateCheck);
            if (action(line++, tr("Graphics preset"))) guide_.go(Step::Preset);
        }
        return line * pitch;
    }
    case Step::Models: {
        {
            std::lock_guard lock(folderMutex_);
            acceptPs1Image();
        }
        int n = 0;
        const auto* pick = s.ps1ModelsReady ? tr("Change PS1 disc...") : tr("Import PS1 disc...");
        if (action(n++, pick, true, s.ps1Override.empty())) beginModelImport();
        if (classicPickFailed_ || (!s.ps1ModelsReady && !s.ps1ModelImage().empty()))
            setup_ui::centred(ui, row(n++), tr("Could not read PS1 models. Choose a valid .cue or .bin file."), ts_, theme::kBad);
        if (s.ps1ModelsReady) {
            const auto& file = s.ps1ModelImage();
            const auto name = file.substr(file.find_last_of("/\\") + 1);
            setup_ui::centred(ui, row(n++), uiUtf8(name), ts_, theme::kDim);
            if (Settings::modelPackInstalled()) {
                const bool active = s.activePreset() == Preset::ThreeDClassic;
                if (action(n++, active ? tr("3D Classic") : tr("Use 3D Classic"), false, !active))
                    setupPreset(int(Preset::ThreeDClassic));
                const auto before = s.presetValues();
                int m = int(s.models3d);
                if (ui.choice(row(n++), tr("3D models"), m, {tr("New (art pack)"), tr("PS1")})) {
                    s.models3d = Settings::Models3D(m);
                    if (s.models3d == Settings::Models3D::Ps1) s.graphics = Settings::Graphics::ThreeD;
                    s.noteGraphicsEdit(before);
                }
            }
        }
        if (!Settings::modelPackInstalled() && action(n++, tr("Get the art pack"))) openPacks();
        if (action(n++, tr("Receive files over Wi-Fi"), false, s.ps1Override.empty())) {
            classicImport_ = true;
            open(MenuPage::WifiReceive);
        }
        return n * pitch;
    }
    case Step::Movies: {
        if constexpr (kTVOS) {
            if (action(0, tr("Receive files over Wi-Fi"), true)) open(MenuPage::WifiReceive);
            return pitch;
        }
        auto box = body;
        box.h = welcomeCutscenesPhone(res, body, false);
        welcomeCutscenesPhone(res, box, true);
        const SDL_FRect receive{box.x, box.y + box.h + gap, body.w, rowH};
        if (!import_ && ui.button(receive, tr("Receive files over Wi-Fi"))) open(MenuPage::WifiReceive);
        return box.h + gap + pitch;
    }
    case Step::Count:
        break;
    }
    return 0;
}

MenuResult Menu::pageSetup() {
    MenuResult res;
    backdrop(back_, .6f);
    const bool phone = phoneUi();
    const float unit = phone ? dp() : st_.s;
    const auto safe = phone ? safeArea() : st_.r(6, 5, 628, 390);
    const float pad = (phone ? 6 : 5) * unit;
    const float gap = std::max(1.f, (phone ? 3.5f : 2.f) * unit);
    const float rowH = (phone ? 48 : 23) * unit;
    const float barH = (phone ? 48 : 25) * unit;
    const float footY = safe.y + safe.h - barH - pad;
    const float leftW = safe.w * (phone ? .307f : .30f);
    const SDL_FRect steps{safe.x + pad, safe.y + pad, leftW - pad, footY - safe.y - 2 * pad};
    const SDL_FRect page{steps.x + steps.w + pad, steps.y, safe.w - leftW - 2 * pad, steps.h};
    const float listHeader = (phone ? 35 : 27) * unit;
    const float itemH = (phone ? 51 : 31) * unit;
    const float scrollBar = std::max(4.f, 5 * unit);
    const auto started = guide_.current;

    // Left-hand index. Highlight and progress follow direct jumps as well as Next/Back.
    int n = 0, which = 0;
    for (int i = 0; i < int(Step::Count); ++i)
        if (guide_.visible(Step(i))) {
            if (Step(i) == started) which = n;
            ++n;
        }
    const float listScale = phone ? ts_ * 1.06f : ts_ * 1.44f;
    ui_.panel(steps, {22, 16, 12, 242});
    const SDL_FRect index{steps.x + pad, steps.y + listHeader, steps.w - 2 * pad - scrollBar, steps.h - listHeader - pad};
    {
        Ui::BoldScope bold(ui_);
        setup_ui::centred(ui_, {steps.x + pad, steps.y, steps.w - 2 * pad, listHeader}, tr("Setup guide"), ui_.textScale * 1.14f,
                          theme::kTitle);
    }
    if (guideFollow_) {
        guideStepScroll_ = std::max(0.f, itemH * (which + .5f) - index.h * .5f);
        guideFollow_ = false;
    }
    const bool importing = import_ != nullptr;
    const float listY = ui_.beginScroll(index, guideStepScroll_, itemH * n, scrollBar);
    for (int i = 0, j = 0; i < int(Step::Count); ++i) {
        const Step step = Step(i);
        if (!guide_.visible(step)) continue;
        const auto& topic = topics[i];
        const bool current = step == started;
        const SDL_FRect r{index.x, listY + itemH * j, index.w, itemH - gap};
        if (ui_.button(r, "", current ? ButtonStyle::Primary : ButtonStyle::Subtle, !importing)) {
            if (current && !ui_.clicked()) ui_.resetFocus(n);  // Enter / A moves from the index into the options
            else guide_.go(step);
        }
        const float bullet = std::min(r.w * .148f, r.h * .78f);
        const float sx = r.x + bullet + pad, maxW = r.w - bullet - 2 * pad;
        if (guide_.seen(step))
            checkMark(ui_, r.x + bullet * .25f, r.y + r.h * .5f, bullet * .51f, current ? theme::kTitle : Colour{135, 202, 166, 255});
        else setup_ui::centred(ui_, {r.x, r.y, bullet + pad, r.h}, std::to_string(j + 1), listScale, theme::kDim);
        const float small = listScale * .82f;
        const float sy = r.y + (r.h - ui_.textHeight(listScale) - ui_.textHeight(small)) * .5f;
        {
            Ui::BoldScope bold(ui_);
            ui_.text(ui_.ellipsize(tr(topic.title), maxW, listScale), sx, sy, current ? theme::kTitle : theme::kText, listScale);
        }
        ui_.text(ui_.ellipsize(tr(topic.brief), maxW, small), sx, sy + ui_.textHeight(listScale), current ? theme::kText : theme::kDim,
                 small);
        ++j;
    }
    ui_.endScroll();

    ui_.panel(page, {23, 17, 13, 244});
    const float headH = (phone ? std::clamp(page.h / unit * .355f, 80.f, 115.f) : 102.f) * unit;
    const SDL_FRect hero{page.x + pad, page.y + pad, page.w - 2 * pad, started == Step::Preset ? headH * .73f : headH};
    const SDL_FRect viewport{hero.x, hero.y + hero.h + pad, hero.w - scrollBar - 2 * unit, page.y + page.h - hero.y - hero.h - 2 * pad};
    if (started == guide_.current) {
        const bool selfScroll = started == Step::Mods;
        const float top = selfScroll ? viewport.y : ui_.beginScroll(viewport, guideBodyScroll_, guideHeight_, scrollBar);
        const SDL_FRect body{viewport.x, top, viewport.w, viewport.h};
        ui_.beginInlineHelp();
        guideHeight_ = setupRows(res, body, rowH, gap, unit);
        const auto hint = ui_.endInlineHelp();
        if (!selfScroll) ui_.endScroll();
        if (page_ != MenuPage::Setup || res.kind != MenuResult::None) return res;
        if (hint.text != guideTip_) guideHelpScroll_ = 0;
        guideTip_ = hint.text;
        guideClip_ = hint.clip;
    }
    const auto& topic = topics[std::size_t(started)];
    std::string body = tr(topic.brief);
    std::string label = tr(topic.title);
    std::string clip = topic.clip;
    if (started == Step::Preset) {
        clip.clear();  // the four actual pictures are in the cards
        const int chosen = welcomeWants3d_ ? welcomeWanted3d_ : int(settings_.activePreset());
        if (chosen >= 0 && chosen < 4) {
            label += "   /   " + std::string(tr(presetNames[chosen]));
            body = tr(presetNote(chosen, artPackInstalled(), Settings::modelPackInstalled()));
        } else body = tr("Your custom settings stay in place until you choose a preset.");
    } else if (started == Step::Controls) {
        body = tr(settings_.controls == Settings::Controls::Modern
                      ? "Left click selects, right click gives orders. As in most strategy games today."
                      : "Left click gives orders, right click deselects, right-drag pans the screen. As in the original game.");
    } else if (started == Step::Mods) {
        body = tr("The top mod takes priority. Changes apply when you leave the guide.");
    } else if (started == Step::Models) {
        body = tr("3D Classic uses the models on your disc when available. It needs the 3D art pack. You can tilt and zoom with PS1 models.");
    } else if (started == Step::Voices) {
        body = tr("Open the voice packs, download a language, then select it under Language.");
    } else if (started == Step::Art) {
        body = tr("Use Get all for 3D to install the models and terrain. Downloads start only when you choose them.");
    }
    if (!guideTip_.empty()) {
        body = guideTip_;
        if (!guideClip_.empty()) clip = guideClip_;
    }

    // A fixed illustration and explanation above the controls. Long descriptions can scroll
    // independently. The normal option popover would hide other controls on a small screen.
    ui_.gradient(hero, {58, 39, 24, 244}, {37, 26, 18, 240});
    const auto image = clip.empty() ? OptionClipFrame{} : OptionClips::frame(r_, clip, SDL_GetTicksNS());
    float textW = hero.w - 2 * pad;
    if (started == Step::Preset && (welcomeWants3d_ || (!artPackInstalled() && settings_.enhanced()))) {
        const float h = std::min(hero.h - 2 * pad, barH * 1.25f), w = hero.w * .35f;
        const SDL_FRect packs{hero.x + hero.w - w - pad, hero.y + (hero.h - h) * .5f, w, h};
        if (ui_.button(packs, "", ButtonStyle::Primary)) {
            artPackExtrasScroll_ = 0;
            openArtPackFrom("guide");
            return res;
        }
        setup_ui::centred(ui_, packs, tr("Get the art pack"), ui_.textScale, theme::kText);
        textW -= w + pad;
    } else if (image.texture && image.aspect > 0) {
        const float w = std::min(hero.w * .39f, (hero.h - 2 * pad) * image.aspect);
        const float h = w / image.aspect;
        const SDL_FRect dst{hero.x + hero.w - w - pad, hero.y + (hero.h - h) * .5f, w, h};
        SDL_RenderTexture(r_, image.texture, &image.src, &dst);
        ui_.outline(dst, theme::kEdge);
        textW -= w + pad;
    } else if (started == Step::Movies || started == Step::Language || started == Step::Sound || started == Step::Voices || started == Step::Mods) {
        const float h = std::min(hero.h - 2 * pad, hero.w * .21f);
        const float w = h * 1.6f;
        illustration(ui_, {hero.x + hero.w - w - pad, hero.y + (hero.h - h) * .5f, w, h}, started);
        textW -= w + pad;
    }
    auto titleScale = ui_.textScale * (phone ? 1.06f : 1.28f);
    const float x = hero.x + pad;
    {
        Ui::BoldScope bold(ui_);
        titleScale *= std::clamp(textW / std::max(1.f, ui_.textWidth(label, titleScale)), .76f, 1.f);
        ui_.text(ui_.ellipsize(label, textW, titleScale), x, hero.y + pad, theme::kTitle, titleScale);
    }
    const float introY = hero.y + 1.4f * pad + ui_.textHeight(titleScale);
    const SDL_FRect copy{x, introY, textW - scrollBar - 2 * unit, hero.y + hero.h - introY - pad};
    const float textScale =
        phone ? ui_.fitScale(body, copy, {ts_ * 1.04f, ts_, ts_ * .94f}) : ui_.fitScale(body, copy, {ts_ * 1.50f, ts_ * 1.35f, ts_ * 1.22f});
    const float fullH = ui_.wrapped(body, copy, theme::kText, textScale, 0, false);
    const float origin = ui_.beginScroll(copy, guideHelpScroll_, fullH, scrollBar);
    ui_.wrapped(body, copy, theme::kText, textScale, copy.y - origin);
    ui_.endScroll();

    const bool busy = import_ != nullptr;
    const bool done = guide_.adjacent(1) == Step::Count;
    const float width = page.w * (phone ? .31f : .245f);
    const SDL_FRect next{page.x + page.w - width, footY, width, barH}, back{page.x, footY, width, barH};
    const bool skip = ui_.button({steps.x, footY, steps.w, barH}, tr("Skip"), ButtonStyle::Subtle, !busy);
    auto nav = [&](const SDL_FRect& r, const char* text, ButtonStyle style, bool enabled, int glyph) {
        const float h = .54f * r.h;
        const bool hint = enabled && glyph >= 0 && ui_.padShoulderHints();
        const float extra = hint ? padGlyphWidth(ui_, glyph, ui_.padType(), h) + pad : 0;
        const bool hit = ui_.button(r, "", style, enabled);
        if (hint) drawPadGlyph(ui_, glyph, ui_.padType(), r.x + pad + (extra - pad) / 2, r.y + r.h / 2, h);
        setup_ui::centred(ui_, {r.x + extra, r.y, r.w - extra, r.h}, tr(text), ui_.textScale, enabled ? theme::kText : theme::kDisabled);
        return hit;
    };
    const int pageDelta = ui_.takePage();
    const bool previous = nav(back, "Back", ButtonStyle::Normal, !busy && which > 0, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || pageDelta < 0;
    const SDL_FRect middle{back.x + width + pad, footY, next.x - back.x - width - 2 * pad, barH};
    if (guide_.brief) {
        if (ui_.button(middle, ui_.ellipsize(tr("All steps"), middle.w - 6 * unit, ui_.textScale), ButtonStyle::Normal, !busy)) {
            guide_.showAll();
            guideFollow_ = true;
        }
    } else {
        setup_ui::centred(ui_, middle, std::to_string(which + 1) + " / " + std::to_string(n), ui_.textScale, theme::kDim);
    }
    // The last step requires an explicit Finish, never the auto-repeat of a held key.
    const bool advance =
        nav(next, done ? "Finish" : "Next", ButtonStyle::Primary, !busy, done ? -1 : int(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) ||
        (!busy && !done && pageDelta > 0);
    const bool escape = ui_.takeBack();
    if (!busy && (skip || (advance && done) || (escape && !which))) {
        leaveSetup();
        return res;
    }
    if (!busy && (previous || escape)) guide_.move(-1);
    else if (advance) guide_.move(1);
    if (guide_.current != started) {
        guideBodyScroll_ = guideHeight_ = guideHelpScroll_ = 0;
        // The update card promises the Repair Pad setting. Land on its group at the end of
        // the rules, even on a short phone. Normal Next / Back still start at the top.
        if (started == Step::News && guide_.current == Step::Rules)
            guideBodyScroll_ = guideHeight_ = rulesOptionRowCount(settings_) * (rowH + gap);
        guideTip_.clear();
        guideClip_.clear();
        guideFollow_ = true;
        int id = 0;
        for (int i = 0; i < int(guide_.current); ++i) id += int(guide_.visible(Step(i)));
        ui_.resetFocus(id);
    }
    return res;
}

}  // namespace d2k::platform
