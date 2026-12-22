// The OpenD2K Launcher (docs/launcher.md): a small window with the installed and the latest version, what's new,
// Update and Play. The work happens in launcher_update.* on a worker thread; this file only draws and starts the game.
//
//   opend2k-launcher [--root DIR | --folder DIR] [--release-url URL] [--pref-dir DIR] [--lang CODE]
//                    [--check | --update | --play]   (no window: one check / a whole update, log on stdout /
//                                                     start the current build, offline too: a desktop shortcut)
//                    [--screenshot FILE.bmp [--preview checking|checked|uptodate|offline|downloading|delta|done|failed|none]]
//
// Unsigned like the game: Windows SmartScreen / macOS Gatekeeper ask once for the launcher itself. The builds it
// downloads are written by the launcher (no "downloaded from the internet" mark), so they start without asking.

#include "launcher/launcher_core.hpp"
#include "launcher/launcher_layout.hpp"
#include "launcher/launcher_place.hpp"
#include "launcher/launcher_update.hpp"

#include "formats/language.hpp"
#include "formats/utf8_bom.hpp"
#include "platform/app_update.hpp"  // kAppReleaseInfoUrl
#include "platform/artpack_download.hpp"  // formatBytes (declared there; defined below: artpack_download.cpp is not linked)
#include "platform/http_client.hpp"
#include "platform/user_data.hpp"
#include "render/ttf_font.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bit>
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifndef D2K_VERSION
#define D2K_VERSION "0.0.0"
#endif

namespace d2k::platform {
// (artpack_download.cpp is not part of the launcher; the same "612 MB" format.)
std::string formatBytes(std::uint64_t b) {
    char buf[32];
    if (b >= 1000ull * 1000 * 1000) std::snprintf(buf, sizeof buf, "%.1f GB", double(b) / 1e9);
    else if (b >= 1000ull * 1000) std::snprintf(buf, sizeof buf, "%.0f MB", double(b) / 1e6);
    else std::snprintf(buf, sizeof buf, "%.0f KB", double(b) / 1e3);
    return buf;
}
}  // namespace d2k::platform

namespace {

using namespace d2k;
using launcher::Updater;
using render::Colour;
using render::tr;
using render::trf;

const Colour kBg{23, 19, 15, 255}, kPanel{36, 30, 24, 255}, kLine{70, 58, 44, 255}, kText{234, 220, 198, 255},
    kDim{168, 151, 127, 255}, kAccent{215, 154, 58, 255}, kAccentText{30, 22, 12, 255}, kButton{58, 49, 39, 255},
    kButtonHover{78, 66, 52, 255}, kDisabled{48, 42, 36, 255}, kError{230, 110, 90, 255}, kOk{150, 200, 120, 255};

std::string defaultRoot() {
#ifdef _WIN32
    // Local, not roaming: game builds are big and per machine.
    if (const char* l = SDL_getenv("LOCALAPPDATA"); l && *l) return std::string(l) + "\\OpenD2K\\Launcher\\";
#endif
    std::string d;
    if (char* p = SDL_GetPrefPath("OpenD2K", "Launcher")) {
        d = p;
        SDL_free(p);
    }
    return d;
}

// The game's text language (settings.ini languageText, else language), so the launcher speaks it too.
std::string gameLanguage(const std::string& prefDir) {
    std::ifstream in(std::filesystem::path(prefDir) / "settings.ini");
    formats::skipUtf8Bom(in);
    std::string line, language, text;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "language") language = v;
        else if (k == "languageText") text = v;
    }
    return !text.empty() ? text : language;
}

bool startGame(const std::string& dir, std::string& error);

// Which folder this launcher works in and where the game that runs there keeps its files (launcher_place.hpp).
struct Setup {
    std::string iniDir;  // launcher.ini: beside a portable launcher, else the per-user launcher folder
    launcher::Place place;
    bool missing = false;  // the chosen folder is gone (a stick or a drive that isn't connected)
};

void usePlace(launcher::Config& cfg, const launcher::Place& p, bool prefGiven) {
    cfg.root = p.root;
    cfg.inPlace = p.inPlace;
    if (prefGiven) return;
    // The game goes back to the normal folder when it can't write beside itself (platform/user_data.hpp prefPath).
    const bool own = !p.prefDir.empty() && platform::user_data_detail::writableDir(platform::safefs::u8(p.prefDir));
    cfg.prefDir = own ? p.prefDir : platform::prefPath();
}

// The folder chosen before; else the folder with the portable marker that the launcher is in; else its own folder.
Setup findPlace(const std::string& os) {
    Setup s;
    const auto beside = platform::user_data_detail::appContainerDir();
    const bool portable = platform::portableMarkerPresent(beside);
    s.iniDir = portable ? platform::safefs::toUtf8(beside) : defaultRoot();
    if (const std::string chosen = launcher::readChosenFolder(s.iniDir); !chosen.empty()) {
        s.missing = !platform::safefs::isDir(platform::safefs::u8(chosen));
        s.place = launcher::placeOf(chosen, os);
    } else if (portable) {
        s.place = launcher::placeOf(s.iniDir, os);
    } else {
        s.place.root = s.iniDir;
    }
    return s;
}

struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

launcher::WindowSize fitWindow(SDL_DisplayID display, float width = 760, float height = 540) {
    SDL_Rect usable{};
    if (display) SDL_GetDisplayUsableBounds(display, &usable);
    return launcher::windowSize(usable.w, usable.h, display ? SDL_GetDisplayContentScale(display) : 1.f, width, height);
}

bool windowArranged(SDL_Window* window) {
#ifdef _WIN32
    // IsWindowArranged covers Snap, which reports neither minimised nor
    // maximised. Resolve it at run time for Windows before 10 version 1903.
    using Arranged = BOOL(WINAPI*)(HWND);
    static const auto arranged = []() -> Arranged {
        const auto user32 = GetModuleHandleW(L"user32.dll");
        return user32 ? std::bit_cast<Arranged>(GetProcAddress(user32, "IsWindowArranged")) : nullptr;
    }();
    if (!arranged) return false;
    const auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    return hwnd && arranged(hwnd);
#else
    (void)window;
    return false;
#endif
}

class LauncherUi {
public:
    LauncherUi(SDL_Window* w, SDL_Renderer* r, std::unique_ptr<Updater>& up, Setup setup, bool prefGiven)
        : win_(w), r_(r), upPtr_(up), font_(render::TtfFont::makeRegular(r)), setup_(std::move(setup)), prefGiven_(prefGiven) {
        if (setup_.missing) folderError_ = trf("The game folder is not there: %s", up->config().root.c_str());
    }

    // One frame; false = quit.
    bool frame(const Updater::Status& s) {
        takePickedFolder();
        Updater& up_ = *upPtr_;
        const auto flags = SDL_GetWindowFlags(win_);
        const bool managed = (flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) || windowArranged(win_);
        if (normal_.takeRefit(managed)) {
            const auto size = fitWindow(SDL_GetDisplayForWindow(win_), normal_.width, normal_.height);
            SDL_SetWindowMinimumSize(win_, size.minW, size.minH);
            SDL_SetWindowSize(win_, size.w, size.h);
        }
        int pw = 0, ph = 0, ww = 0, wh = 0;
        SDL_GetCurrentRenderOutputSize(r_, &pw, &ph);
        SDL_GetWindowSize(win_, &ww, &wh);
        if (pw <= 0 || ph <= 0 || ww <= 0 || wh <= 0) return !quit_;
        const auto layout = launcher::layout(pw, ph, ww, wh, SDL_GetWindowDisplayScale(win_));
        normal_.remember(layout, managed);
        if (k_ != layout.scale) wrappedKey_.clear();
        k_ = layout.scale;
        W_ = layout.width;
        H_ = layout.height;
        // A motion event can follow a press in the same frame.
        mx_ = (clicked_ ? pressX_ : mouseX_) * layout.mouseScaleX;
        my_ = (clicked_ ? pressY_ : mouseY_) * layout.mouseScaleY;
        const float extraRow = layout.twoRows() ? 52.f : 0.f;
        SDL_SetRenderDrawColor(r_, kBg.r, kBg.g, kBg.b, 255);
        SDL_RenderClear(r_);
        clickedThisFrame_ = clicked_;
        clicked_ = false;

        const bool busy = s.state == Updater::State::Checking || s.state == Updater::State::Working;
        // Header.
        const float tw = text(tr("OpenD2K Launcher"), 24, 18, 28, kText);
        text(std::string("v") + D2K_VERSION, 24 + tw + 10, 30, 15, kDim);
        text(s.installed.empty() ? std::string(tr("Not installed yet")) : trf("Installed: %s", s.installed.c_str()), 24, 62, 18, kText);
        std::string latest;
        Colour lc = kDim;
        if (s.state == Updater::State::Checking) latest = tr("Checking for updates...");
        else if (s.state == Updater::State::Offline) {
            latest = trf("Could not check for updates: %s", s.error.c_str());
            lc = kError;
        } else if (s.haveRelease) {
            latest = trf("Latest: %s", s.latest.c_str());
            if (s.action == launcher::Action::None && !s.installed.empty()) latest += "  -  " + std::string(tr("Up to date"));
            lc = s.action == launcher::Action::None ? kOk : kAccent;
        }
        clipText(latest, 24, 88, 18, lc, W_ - 48);

        // Where the game is.
        const float pick = 150;
        const std::string where = up_.config().inPlace ? trf("Folder: %s (portable)", shownPath(up_.config().root).c_str())
                                                       : trf("Folder: %s", shownPath(up_.config().root).c_str());
        clipText(where, 24, 116, 16, kDim, W_ - 48 - pick - 12);
        if (button({W_ - 24 - pick, 110, pick, 30}, tr("Choose folder..."), !busy && !picking(), false)) pickFolder();

        // What's new.
        text(tr("What's new"), 24, 148, 16, kDim);
        const Rect box{24, 172, W_ - 48, std::max(50.f, H_ - extraRow - 172 - 140)};
        fill(box, kPanel);
        outline(box, kLine);
        notes(s, box);

        // Status + progress.
        const float sy = H_ - extraRow - 126;
        std::string st;
        Colour sc = kText;
        float frac = -1;
        if (s.state == Updater::State::Working) {
            using P = Updater::Phase;
            if (s.phase == P::Download && s.total) {
                st = trf(s.delta ? "Downloading changed files: %s of %s" : "Downloading: %s of %s", platform::formatBytes(s.done).c_str(),
                         platform::formatBytes(s.total).c_str());
                if (s.bytesPerSec > 0) st += "  (" + platform::formatBytes(std::uint64_t(s.bytesPerSec)) + "/s)";
            } else if (s.phase == P::Install) st = tr("Installing...");
            else st = tr("Checking files...");
            if (!s.item.empty()) st = trf("Updating %s...", s.item.c_str()) + "  " + st;
            frac = s.total ? float(double(s.done) / double(s.total)) : 0.f;
        } else if (s.state == Updater::State::Done) {
            st = tr("Update complete");
            sc = kOk;
        } else if (s.state == Updater::State::Failed) {
            st = trf("Update failed: %s", s.error.c_str());
            sc = kError;
        } else if (s.state == Updater::State::Cancelled) {
            st = tr("Cancelled");
            sc = kDim;
        } else if (!folderError_.empty()) {
            st = folderError_;
            sc = kError;
        } else if (!launchError_.empty()) {
            st = trf("Could not start the game: %s", launchError_.c_str());
            sc = kError;
        } else if (starting_) {
            st = tr("Starting the game...");
        } else if (s.action != launcher::Action::None && s.haveRelease) {
            st = tr("Settings, saves and art packs are kept.");
            sc = kDim;
        }
        clipText(st, 24, sy, 16, sc, W_ - 48);
        if (frac >= 0) {
            const Rect bar{24, sy + 26, W_ - 48, 10};
            fill(bar, kPanel);
            fill({bar.x, bar.y, bar.w * std::clamp(frac, 0.f, 1.f), bar.h}, kAccent);
        }

        // Buttons.
        const float by = H_ - 66, bh = 42;
        float x = 24;
        if (button({x, by - extraRow, 150, bh}, tr("Release page"), !s.release.page.empty(), false)) SDL_OpenURL(s.release.page.c_str());
        x += 160;
        if (button({x, by - extraRow, 150, bh}, tr("Check again"), !busy, false)) up_.check();
        float rx = W_ - 24;
        const bool canPlay = !busy && !up_.currentDir().empty();
        rx -= 150;
        if (button({rx, by, 150, bh}, tr("Start game"), canPlay && !starting_, s.action == launcher::Action::None || busy)) play();
        rx -= 160;
        if (busy) {
            if (s.state == Updater::State::Working && button({rx, by, 150, bh}, tr("Cancel"), true, false)) up_.cancel();
        } else if (s.haveRelease && s.action != launcher::Action::None && s.choice.build >= 0) {
            if (button({rx, by, 150, bh}, tr(s.action == launcher::Action::Install ? "Install" : "Update"), !setup_.missing, true)) {
                launchError_.clear();
                if (writable(up_.config().root)) up_.update();
            }
        }
        SDL_RenderPresent(r_);
        return !quit_;
    }

    void event(const SDL_Event& e) {
        if (e.type == SDL_EVENT_QUIT) quit_ = true;
        else if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED)
            normal_.refit = true;
        else if (e.type == SDL_EVENT_MOUSE_MOTION) {
            mouseX_ = e.motion.x;
            mouseY_ = e.motion.y;
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            mouseX_ = pressX_ = e.button.x;
            mouseY_ = pressY_ = e.button.y;
            clicked_ = true;
        } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            scroll_ = std::max(0.f, scroll_ - e.wheel.y * 40);
        } else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
            quit_ = true;
        }
    }

    bool started() const { return startedAt_ != 0; }
    std::uint64_t startedAt() const { return startedAt_; }

private:
    float text(const std::string& s, float x, float y, float px, Colour c) {
        if (!font_ || s.empty()) return 0;
        return font_->draw(s, x * k_, y * k_, px * k_, c) / k_;
    }
    float width(const std::string& s, float px) { return font_ ? font_->width(s, px * k_) / k_ : 0; }
    void clipText(std::string s, float x, float y, float px, Colour c, float maxW) {
        if (width(s, px) > maxW) {
            while (!s.empty() && width(s + "...", px) > maxW) {
                std::size_t end = s.size() - 1;
                while (end && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) --end;
                s.resize(end);
            }
            s += "...";
        }
        text(s, x, y, px, c);
    }
    void fill(const Rect& rc, Colour c) {
        SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
        const SDL_FRect f{rc.x * k_, rc.y * k_, rc.w * k_, rc.h * k_};
        SDL_RenderFillRect(r_, &f);
    }
    void outline(const Rect& rc, Colour c) {
        SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
        const SDL_FRect f{rc.x * k_, rc.y * k_, rc.w * k_, rc.h * k_};
        SDL_RenderRect(r_, &f);
    }
    bool button(const Rect& rc, const std::string& label, bool enabled, bool primary) {
        const bool hover = enabled && rc.contains(mx_, my_);
        fill(rc, !enabled ? kDisabled : primary ? (hover ? Colour{235, 175, 80, 255} : kAccent) : (hover ? kButtonHover : kButton));
        const Colour tc = !enabled ? kDim : primary ? kAccentText : kText;
        float px = 18;
        while (px > 13 && width(label, px) > rc.w - 14) --px;
        const float w = std::min(rc.w - 14, width(label, px));
        clipText(label, rc.x + (rc.w - w) / 2, rc.y + (rc.h - px) / 2 - 1, px, tc, rc.w - 14);
        return hover && clickedThisFrame_;
    }
    void notes(const Updater::Status& s, const Rect& box) {
        const float px = 16, lh = 22, pad = 12;
        std::vector<std::string> lines;
        if (!s.notes.empty()) {
            const std::string key = s.latest + "|" + std::to_string(int(box.w));
            if (key != wrappedKey_) {
                wrapped_.clear();
                for (const std::string& l : s.notes)
                    for (std::string& w : launcher::wrapText(l, box.w - 2 * pad, [&](const std::string& t) { return width(t, px); }))
                        wrapped_.push_back(std::move(w));
                wrappedKey_ = key;
            }
            lines = wrapped_;
        } else if (s.haveRelease) {
            lines.push_back(tr("No release notes."));
        }
        const float visible = box.h - 2 * pad;
        const float maxScroll = std::max(0.f, float(lines.size()) * lh - visible);
        scroll_ = std::min(scroll_, maxScroll);
        const SDL_Rect clip{int(box.x * k_), int(box.y * k_), int(box.w * k_), int(box.h * k_)};
        SDL_SetRenderClipRect(r_, &clip);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const float y = box.y + pad + float(i) * lh - scroll_;
            if (y + lh < box.y || y > box.y + box.h) continue;
            text(lines[i], box.x + pad, y, px, kText);
        }
        SDL_SetRenderClipRect(r_, nullptr);
    }
    // The folder dialog answers on another thread on some systems: only the path is handed over.
    struct Picked {
        std::mutex m;
        bool open = false, ready = false;
        std::string folder, error;
    };
    bool picking() {
        std::lock_guard l(picked_->m);
        return picked_->open;
    }
    void pickFolder() {
        {
            std::lock_guard l(picked_->m);
            picked_->open = true;
        }
        // (the answer may come after the launcher closed: it owns its part)
        auto* mine = new std::shared_ptr<Picked>(picked_);
        const std::string start = upPtr_->config().root;
        SDL_ShowOpenFolderDialog([](void* user, const char* const* list, int) {
            auto* p = static_cast<std::shared_ptr<Picked>*>(user);
            {
                std::lock_guard l((*p)->m);
                (*p)->open = false;
                if (list && list[0]) {
                    (*p)->folder = list[0];
                    (*p)->ready = true;
                } else if (!list) {
                    (*p)->error = SDL_GetError();
                }
            }
            delete p;
        }, mine, win_, start.c_str(), false);
    }
    void takePickedFolder() {
        if (upPtr_->busy()) return;  // (kept until the check that runs is done)
        std::string folder, error;
        {
            std::lock_guard l(picked_->m);
            error.swap(picked_->error);
            if (picked_->ready) folder.swap(picked_->folder);
            picked_->ready = false;
        }
        if (!error.empty()) {
            SDL_Log("Launcher: folder dialog failed: %s", error.c_str());
            folderError_ = trf("Could not open the folder dialog: %s", error.c_str());
        }
        if (!folder.empty()) useFolder(folder);
    }
    // Says so when nothing can be written there (Program Files, a read-only stick).
    bool writable(const std::string& folder) {
        folderError_.clear();
        if (platform::user_data_detail::writableDir(platform::safefs::u8(folder))) return true;
        folderError_ = trf("OpenD2K can't write to %s. Choose another folder.", shownPath(folder).c_str());
        return false;
    }
    void useFolder(const std::string& folder) {
        const launcher::Place place = launcher::placeOf(folder, upPtr_->config().platform.os);
        // The picked folder is probed, not the subfolder it may get: refusing must not leave an empty folder behind.
        const bool there = platform::safefs::isDir(platform::safefs::u8(place.root));
        if (!writable(there ? place.root : folder)) return;
        std::string error;
        if (!launcher::writeChosenFolder(setup_.iniDir, place.root, error)) {
            folderError_ = error;
            return;
        }
        launcher::Config cfg = upPtr_->config();
        usePlace(cfg, place, prefGiven_);
        setup_.missing = false;
        SDL_Log("Launcher: folder %s%s, game files in %s", cfg.root.c_str(), cfg.inPlace ? " (portable)" : "", cfg.prefDir.c_str());
        launchError_.clear();
        wrappedKey_.clear();
        upPtr_ = std::make_unique<Updater>(cfg);
        upPtr_->check();
    }
    static std::string shownPath(std::string p) {
        while (p.size() > 3 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
        return p;
    }

    void play() {
        launchError_.clear();
        folderError_.clear();
        if (!startGame(upPtr_->currentDir(), launchError_)) return;
        starting_ = true;
        startedAt_ = SDL_GetTicks();
    }

    SDL_Window* win_;
    SDL_Renderer* r_;
    std::unique_ptr<Updater>& upPtr_;  // replaced when another folder is chosen
    std::unique_ptr<render::TtfFont> font_;
    Setup setup_;
    bool prefGiven_ = false;
    std::shared_ptr<Picked> picked_ = std::make_shared<Picked>();
    std::string folderError_;
    float k_ = 1, W_ = 760, H_ = 540, mx_ = -1, my_ = -1, scroll_ = 0;
    float mouseX_ = -1, mouseY_ = -1, pressX_ = -1, pressY_ = -1;
    launcher::NormalWindow normal_;
    bool clicked_ = false, clickedThisFrame_ = false, quit_ = false, starting_ = false;
    std::uint64_t startedAt_ = 0;
    std::string launchError_, wrappedKey_;
    std::vector<std::string> wrapped_;
};

// Starts the build in `dir` (detached: the game keeps running when the launcher exits). "" + error when it fails.
bool startGame(const std::string& dir, std::string& error) {
    const launcher::Command c = launcher::gameCommand(dir, formats::currentPlatform().os);
    std::vector<const char*> argv{c.program.c_str()};
    for (const std::string& a : c.args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, dir.c_str());
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* proc = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (!proc) {
        error = SDL_GetError();
        SDL_Log("Launcher: cannot start %s: %s", c.program.c_str(), error.c_str());
        return false;
    }
    SDL_DestroyProcess(proc);  // (frees the handle only; the game keeps running)
    SDL_Log("Launcher: started %s", c.program.c_str());
    return true;
}

// --preview: a made-up state for screenshots (no network).
Updater::Status previewStatus(const std::string& name) {
    Updater::Status s;
    s.installed = "0.0.6";
    if (name == "none") return s;
    if (name == "checking") {
        s.state = Updater::State::Checking;
        return s;
    }
    if (name == "offline") {
        s.state = Updater::State::Offline;
        s.error = "no connection";
        return s;
    }
    s.haveRelease = true;
    s.latest = "0.0.7";
    s.release.version = "0.0.7";
    s.release.page = "https://github.com/OpenD2K/opend2k/releases/tag/v0.0.7";
    s.choice.build = 0;
    s.release.assets.push_back({"OpenD2K-0.0.7-macos-universal.zip", "https://example.invalid/x.zip", 99541094});
    s.notes = launcher::notesLines(
        "## What's new in 0.0.7\n\n- **Art pack updates** download only the files that changed (Options \u2192 Art pack).\n- The OpenD2K Launcher: Update and Play "
        "in one place.\n- Shift-queued orders and target lines (Modern controls).\n\nSee the [release page](https://example.invalid) for "
        "everything.");
    s.state = Updater::State::Checked;
    s.action = launcher::Action::Update;
    if (name == "uptodate") {
        s.installed = "0.0.7";
        s.action = launcher::Action::None;
    } else if (name == "downloading" || name == "delta") {
        s.state = Updater::State::Working;
        s.phase = Updater::Phase::Download;
        s.delta = name == "delta";
        s.done = name == "delta" ? 21'000'000 : 41'000'000;
        s.total = name == "delta" ? 34'000'000 : 99'541'094;
        s.bytesPerSec = 6.2e6;
    } else if (name == "done") {
        s.state = Updater::State::Done;
        s.installed = "0.0.7";
        s.action = launcher::Action::None;
    } else if (name == "failed") {
        s.state = Updater::State::Failed;
        s.error = "checksum mismatch - the download was damaged, please retry";
    }
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    launcher::Config cfg;
    cfg.platform = formats::currentPlatform();
    cfg.releaseUrl = platform::kAppReleaseInfoUrl;
    std::string mode, screenshot, preview, lang, folder;
    bool prefGiven = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--root") cfg.root = next();
        else if (a == "--folder") folder = next();
        else if (a == "--release-url") cfg.releaseUrl = next();
        else if (a == "--pref-dir") {
            cfg.prefDir = next();
            prefGiven = true;
        } else if (a == "--check" || a == "--update" || a == "--play") mode = a;
        else if (a == "--screenshot") screenshot = next();
        else if (a == "--preview") preview = next();
        else if (a == "--lang") lang = next();
        else if (a == "--help" || a == "-h") {
            std::puts("opend2k-launcher [--root DIR | --folder DIR] [--release-url URL] [--pref-dir DIR] [--lang CODE] [--check | --update | --play]\n"
                      "                 [--screenshot FILE.bmp [--preview checking|checked|uptodate|offline|downloading|delta|done|failed|none]]");
            return 0;
        }
    }
    if (const char* e = SDL_getenv("D2K_UPDATE_URL"); e && *e && cfg.releaseUrl == platform::kAppReleaseInfoUrl) cfg.releaseUrl = e;
    // --root DIR: a launcher folder as it is. --folder DIR: any folder, as picked with "Choose folder..." (this run only).
    Setup setup;
    if (!cfg.root.empty()) {
        setup.iniDir = setup.place.root = cfg.root;
    } else {
        setup = findPlace(cfg.platform.os);
        if (!folder.empty()) {
            setup.place = launcher::placeOf(folder, cfg.platform.os);
            setup.missing = false;
        }
    }
    if (setup.place.root.empty()) {
        std::fprintf(stderr, "no folder for the launcher's files (use --root DIR)\n");
        return 1;
    }
    if (setup.missing && mode == "--update") {
        std::fprintf(stderr, "the game folder is not there: %s (choose another one in the launcher)\n", setup.place.root.c_str());
        return 1;
    }
    // The game's settings folder (a portable game's own, else the per-user one; D2K_PREF_DIR honoured): its art packs
    // are updated too, and its language is used.
    if (mode == "--play") prefGiven = true;
    usePlace(cfg, setup.place, prefGiven);

    if (mode == "--play") {
        if (!SDL_Init(0)) return 1;
        Updater up(cfg);
        std::string err;
        const std::string dir = up.currentDir();
        const bool ok = !dir.empty() && startGame(dir, err);
        if (!ok) std::fprintf(stderr, "%s\n", dir.empty() ? "no game build installed yet (run --update)" : err.c_str());
        SDL_Quit();
        return ok ? 0 : 1;
    }
    if (!mode.empty()) {
        if (!SDL_Init(0)) return 1;
        Updater up(cfg);
        const int rc = up.runBlocking(mode == "--update", [](const std::string& l) { std::printf("%s\n", l.c_str()); });
        SDL_Quit();
        return rc;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (lang.empty()) lang = gameLanguage(cfg.prefDir);
    // Chinese needs the bundled Noto Sans SC next to the game; the launcher falls back to English without it.
    if (formats::lang::fromCode(lang) == formats::lang::Id::ChineseSimplified && !render::TtfFont::hasChineseFont()) lang = "en";
    render::setUiLanguage(lang);
    const bool shot = !screenshot.empty();
    const auto size = fitWindow(SDL_GetPrimaryDisplay());
    SDL_Window* win = SDL_CreateWindow("OpenD2K Launcher", size.w, size.h,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (shot ? SDL_WINDOW_HIDDEN : 0));
    if (!win) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(win, size.minW, size.minH);
    SDL_Renderer* r = SDL_CreateRenderer(win, nullptr);
    if (!r) {
        std::fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(r, 1);
    int rc = 0;
    {
        auto up = std::make_unique<Updater>(cfg);
        LauncherUi ui(win, r, up, setup, prefGiven);
        if (shot) {
            const Updater::Status s = preview.empty() ? up->status() : previewStatus(preview);
            for (int i = 0; i < 2; ++i) ui.frame(s);  // (the second frame has the wrapped notes cached)
            if (SDL_Surface* px = SDL_RenderReadPixels(r, nullptr)) {
                rc = SDL_SaveBMP(px, screenshot.c_str()) ? 0 : 1;
                SDL_DestroySurface(px);
            } else {
                rc = 1;
            }
        } else {
            up->check();  // Play works without it (offline: the check just fails)
            bool running = true;
            while (running) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) ui.event(e);
                running = ui.frame(up->status());
                // The game started: the launcher closes after a moment (the game window takes over).
                if (ui.started() && SDL_GetTicks() - ui.startedAt() > 1500) running = false;
            }
            up->cancel();
        }
    }
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return rc;
}
