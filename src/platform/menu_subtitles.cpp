#include "platform/menu.hpp"
#include "platform/game_options.hpp"
#include "formats/language.hpp"
#include "platform/movies.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {
using render::tr;
using render::trf;

#ifdef D2K_SUBTITLE_TOOLS
namespace {
std::string outcome(const captions::Progress& p) {
    using namespace captions;
    switch (p.phase) {
    case Phase::Idle:
        return {};
    case Phase::Checking:
        return tr("Checking models");
    case Phase::Fetching:
        return tr("Download");
    case Phase::Decoding:
        return tr("Reading movie audio");
    case Phase::Listening:
        return tr("Transcribing speech");
    case Phase::Translating:
        return tr("Translating subtitles");
    case Phase::Saving:
        return tr("Saving subtitles");
    case Phase::Cancelled:
        return tr("Cancelled");
    case Phase::Done:
        if (!p.saved && !p.existing && p.silent) return tr("No speech detected");
        if (!p.total && !p.existing) return tr("Models ready");
        return tr("Done");
    case Phase::Failed:
        break;
    }
    switch (p.problem) {
    case Problem::Tools:
        return tr("Check the installed tools");
    case Problem::Models:
        return tr("Download the missing models");
    case Problem::Offline:
        return tr("Download failed");
    case Problem::Space:
        return tr("Not enough disk space");
    case Problem::Verify:
        return tr("Check the files in Subtitles/models");
    case Problem::Folder:
        return tr("Cannot write the subtitle file");
    case Problem::Movie:
        return tr("Cannot read the movie");
    case Problem::Speech:
        return tr("Transcription failed");
    case Problem::Translation:
        return tr("Translation failed");
    case Problem::Exists:
        return tr("File already exists");
    case Problem::NoVoice:
        return tr("No speech detected");
    case Problem::None:
        return tr("Unavailable");
    }
    return {};
}
} // namespace
#endif

MenuResult Menu::pageSubtitles(const std::string& movieTitle) {
    Ui::ModernScope modern(ui_);
    const auto safe = safeArea();
    const float k = std::min(safe.w / 640, safe.h / 400);
    if (k <= 0) return {};
    const auto oldScale = ui_.textScale;
    // A phone (GitHub #109): larger text, and the page as wide as the screen so it has room.
    const float big = phoneGrowth(k), wide = big > 1 ? std::clamp(safe.w / (640 * k), 1.f, 1.75f) : 1.f;
    ui_.textScale = 1.16f * big * k;
    const auto r = [&](float x, float y, float w, float h) -> SDL_FRect {
        return {std::round(safe.x + (safe.w - 640 * k * wide) * .5f + x * k * wide), std::round(safe.y + (safe.h - 400 * k) * .5f + y * k),
                std::round(w * k * wide), std::round(h * k)};
    };
    SDL_SetRenderDrawColor(r_, 20, 16, 14, 255);
    SDL_RenderClear(r_);
    ui_.gradient(safe, {44, 34, 22, 255}, {16, 15, 14, 255});
    constexpr Colour paper{246, 234, 217, 255}, dim{208, 186, 159, 255}, gold{255, 192, 103, 255}, green{144, 218, 163, 255},
        warn{255, 161, 123, 255};
    const auto line = [&](SDL_FRect box, const std::string& label, Colour ink, float scale = 1.f, bool right = false) {
        scale *= big;
        const float width = ui_.textWidth(label, k * scale);
        const float size = width > box.w ? std::max(.79f * k, k * scale * box.w / width) : k * scale;
        ui_.text(ui_.ellipsize(label, box.w, size), box.x + (right ? box.w : 0.f), box.y + .5f * (box.h - ui_.textHeight(size)),
                 ink, size, right ? Align::Right : Align::Left);
    };
    const auto button = [&](SDL_FRect box, const std::string& label, bool enabled = true, bool primary = false) {
        const float available = box.w - 14 * k;
        const float scale = std::clamp(available / std::max(1.f, ui_.textWidth(label, ui_.textScale)), .72f, 1.f);
        return ui_.button(box, ui_.ellipsize(label, available, ui_.textScale * scale),
                          primary ? ButtonStyle::Primary : ButtonStyle::Normal, enabled, scale);
    };

    const auto& all = Movies::gallery();
    const auto& selected = all[std::size_t(movieSel_)];
    const auto folder = Movies::subtitleFolder();
    auto sourceFor = [&](const Movies::Entry& e) {
        return movies_ ? captions::Source{movies_->locate(movies_->stemFor(e.name, e.house)), movies_->ps1Image()}
                       : captions::Source{};
    };
    auto& language = settings_.subtitleLanguage;
#ifdef D2K_SUBTITLE_TOOLS
    const auto job = subtitleJob_.status();
    const bool running = job.busy();
    if (!running && subtitleWasBusy_) subtitleRefresh_ = 0;
    subtitleWasBusy_ = running;
#else
    constexpr bool running = false;
#endif
    line(r(20, 10, 395, 32), tr("Subtitles"), paper, 1.9f);
    line(r(422, 11, 198, 30), tr("Movies"), gold, 1.24f, true);
    if (running) {
        const auto choice = formats::lang::fromCode(language);
        const auto name = choice ? formats::lang::nativeName(*choice) : language.c_str();
        line(r(20, 49, 600, 29), tr("Language") + std::string("   ") + name, gold, 1.25f);
    } else if (chooseSubtitles(ui_, r(20, 49, 600, 29), language)) {
        wantSave = true;
        subtitleRefresh_ = 0;
#ifdef D2K_SUBTITLE_TOOLS
        subtitleJobVisible_ = false;
#endif
    }
    // Never open a disc or read an SRT every frame. Recheck manual edits while
    // idle, on changes to the chosen language/movie, and after a job finishes.
    const auto now = SDL_GetTicks();
    if ((!running || !subtitleRefresh_) && now >= subtitleRefresh_) {
        subtitleRefresh_ = now + 2000;
        const auto src = sourceFor(selected);
        if (src.where != subtitleSource_.where || src.image != subtitleSource_.image || subtitleId_.empty()) {
            subtitleSource_ = src;
            subtitleId_ = src.where.empty() ? std::string{} : captions::key(src);
        }
        auto path = captions::trackPath(folder, subtitleId_, language);
        subtitleFile_ = safefs::toUtf8(path.filename());
        subtitleExists_ = !path.empty() && safefs::exists(path);
        subtitleReady_ = subtitleExists_ && !captions::load(folder, subtitleId_, language).empty();
#ifdef D2K_SUBTITLE_TOOLS
        subtitleTools_ = captions::tools(folder);
        subtitleSpeechMissing_ = captions::neededBytes(subtitleTools_, false);
        subtitleAllMissing_ = captions::neededBytes(subtitleTools_, true);
#endif
    }
    const bool playable = !subtitleSource_.where.empty();
    const bool enabled = !language.empty();
    ui_.panel(r(20, 89, 600, 72));
    line(r(34, 98, 352, 25), movieTitle, paper, 1.4f);
    const auto status = !playable         ? tr("not found")
                        : !enabled        ? tr("Off")
                        : subtitleReady_  ? tr("Ready")
                        : subtitleExists_ ? tr("Check the SRT file")
                                          : tr("No subtitles yet");
    line(r(394, 98, 211, 25), status, subtitleReady_ ? green : subtitleExists_ ? warn : dim, 1.12f, true);
    line(r(34, 126, 572, 22),
         enabled ? (subtitleFile_.empty() ? std::string() : "Subtitles/" + subtitleFile_) : tr("Choose a subtitle language"), dim);
    const auto paragraph = [&](SDL_FRect box, const std::string& text, Colour ink) {
        const auto size = ui_.fitScale(text, box, {1.14f * big * k, 1.14f * k, 1.06f * k, k, .92f * k, .85f * k});
        ui_.wrapped(text, box, ink, size);
    };
    ui_.panel(r(20, 171, 600, 168));
#ifdef D2K_SUBTITLE_TOOLS
    const bool translation = enabled && language != "en";
    const auto& tools = subtitleTools_;
    const bool software = !tools.whisper.empty();
    const bool translate = translation && !tools.llama.empty();
    const auto bytes = translate ? subtitleAllMissing_ : subtitleSpeechMissing_;
    const bool canGenerate = enabled && !folder.empty() && !tools.whisper.empty() && !subtitleSpeechMissing_;
    const auto start = [&](bool download, bool batch) {
        // A speech-only install can transcribe a movie already in the
        // selected language. Fetch the translator only if it can be used.
        captions::Request request{folder, tools, download && !translate ? "en" : language, {}, download};
        if (batch) {
            for (const auto& entry : all) {
                auto src = sourceFor(entry);
                if (!src.where.empty()) request.films.push_back(std::move(src));
            }
        } else if (!download)
            request.films.push_back(subtitleSource_);
        subtitleJobVisible_ = subtitleJob_.begin(std::move(request));
        subtitleRefresh_ = 0;
    };
    if (running || subtitleJobVisible_) {
        line(r(34, 181, 395, 24), outcome(job), job.phase == captions::Phase::Failed ? warn : gold, 1.19f);
        if (!running && (job.total || job.existing || job.failed)) {
            line(r(34, 210, 572, 23),
                 trf("Saved %d   Kept %d   Silent %d   Failed %d", job.saved, job.existing, job.silent, job.failed), dim);
        } else if (running) {
            std::string count;
            float fraction = 0;
            if (job.expected && job.phase == captions::Phase::Fetching) {
                count = std::to_string(job.bytes / 1000000) + " / " + std::to_string((job.expected + 999999) / 1000000) + " MB";
                fraction = float(job.bytes) / float(job.expected);
            } else if (job.total && job.index > 0) {
                count = std::to_string(job.index) + " / " + std::to_string(job.total);
                fraction = float(job.index - 1) / job.total;
                if (job.phase == captions::Phase::Translating && job.expected) {
                    count += "     " + std::to_string(job.bytes) + " / " + std::to_string(job.expected);
                    fraction += float(job.bytes) / float(job.expected) / job.total;
                }
            }
            line(r(436, 181, 166, 24), count, paper, 1.14f, true);
            ui_.fill(r(34, 218, 572, 4), {80, 65, 41, 255});
            if (fraction > 0) ui_.fill(r(34, 218, 572 * fraction, 4), gold);
            // The local recognizer does not report a percentage. A moving
            // indicator distinguishes it from a stalled download.
            if (job.phase != captions::Phase::Fetching) {
                const float along = std::abs(float(now % 2800) / 1400.f - 1.f);
                ui_.fill(r(34 + 572 * fraction + along * std::max(0.f, 572 * (1 - fraction) - 54), 218,
                           std::min(54.f, 572 * (1 - fraction)), 4),
                         dim);
            }
        }
    } else {
        paragraph(r(34, 182, 572, 49),
                  tr("Create subtitles on this computer. Movies and dialogue stay here. Existing files are kept."), paper);
    }
    if (running) {
        if (button(r(34, 289, 176, 32), tr("Cancel"))) subtitleJob_.cancel();
    } else {
        if (!enabled) {
            line(r(34, 242, 572, 30), tr("You can also use your own SRT files."), dim, 1.1f);
        } else if (!software) {
            const auto need = translation && !translate ? "whisper-cli + llama-completion" : "whisper-cli";
            line(r(34, 242, 572, 30), trf("Install %s to generate subtitles", need), warn, 1.1f);
        } else if (bytes) {
            line(r(34, 242, 370, 30), "Hugging Face   /   " + std::to_string((bytes + 999999) / 1000000) + " MB", gold, 1.15f);
        } else if (translation && !translate) {
            line(r(34, 242, 572, 30), tr("Install llama-completion for translation"), dim, 1.1f);
        } else
            line(r(34, 242, 572, 30), tr("Models ready"), green, 1.12f);
        if (enabled && software && bytes && button(r(412, 240, 194, 31), tr("Download models"), enabled && !folder.empty()))
            start(true, false);
        if (button(r(34, 289, 277, 32), tr("Create for this movie"), canGenerate && !subtitleExists_ && !subtitleFile_.empty(),
                   true))
            start(false, false);
        if (button(r(321, 289, 285, 32), tr("Create for all movies"), canGenerate && movies_)) start(false, true);
    }
#else
    paragraph(r(34, 185, 572, 114), tr("Create subtitles on a computer. Copy the SRT file to the Subtitles folder on this device."),
              paper);
#endif
    if (button(r(20, 354, 128, 31), tr("Back")) || ui_.takeBack()) open(MenuPage::Movies);
#ifdef D2K_SUBTITLE_TOOLS
    if (button(r(160, 354, 320, 31), tr("Open data folder"), !folder.empty())) openUserDataFolder();
#else
    if (button(r(160, 354, 320, 31), tr("Receive files over Wi-Fi"))) {
        wifiFromSubtitles_ = true;
        open(MenuPage::WifiReceive);
    }
#endif
    if (button(r(492, 354, 128, 31), tr("Play"), playable, !running && subtitleReady_))
        movies_->play(selected.name, selected.house, true);
    ui_.textScale = oldScale;
    return {};
}
} // namespace d2k::platform
