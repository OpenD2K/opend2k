// "Receive files over Wi-Fi" (not original; docs/wifi-receive.md, ROADMAP 0.0.6, owner 2026-12-06): the data page's
// Wi-Fi page. While it is open, platform/wifi_receive.* serves a small upload page on the local network; the screen
// shows its address as a QR code (the phone's camera app opens it) and as text, and the files that arrive go to the
// importers the data page uses (installer / CD / PS1 disc / VQA / save). Apple TV and Android TV open it by themselves
// on the data page while no game data is set up (they have no file manager).

#include "platform/cd_import.hpp"
#include "platform/data_dir.hpp"
#include "platform/language.hpp"
#include "platform/menu.hpp"
#include "platform/movies.hpp"
#include "platform/platform_info.hpp"
#include "platform/pointer.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "platform/wifi_receive.hpp"
#include "render/ui_text.hpp"

#include "qrcodegen.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace d2k::platform {

using render::tr;
using render::trf;

namespace {

namespace fs = std::filesystem;
const Colour kGood{150, 220, 120, 255};

// "<pattern with one %s>" filled with a string of any length.
std::string trs1(const char* english, const std::string& arg) {
    const std::string pat = tr(english);
    const auto at = pat.find("%s");
    return at == std::string::npos ? pat + " " + arg : pat.substr(0, at) + arg + pat.substr(at + 2);
}

bool tvLike() { return kTVOS || SDL_IsTV(); }

// The files a .cue sheet names (FILE "name" BINARY).
std::vector<std::string> cueFiles(const std::string& cue) {
    std::vector<std::string> out;
    std::ifstream in(safefs::u8(cue));
    std::string line;
    while (std::getline(in, line)) {
        std::size_t p = line.find_first_not_of(" \t");
        if (p == std::string::npos || line.compare(p, 5, "FILE ") != 0) continue;
        p += 5;
        std::string name;
        if (p < line.size() && line[p] == '"') {
            const std::size_t q = line.find('"', p + 1);
            if (q == std::string::npos) continue;
            name = line.substr(p + 1, q - p - 1);
        } else {
            const std::size_t q = line.find(' ', p);
            name = line.substr(p, q == std::string::npos ? std::string::npos : q - p);
        }
        if (const std::size_t sl = name.find_last_of("/\\"); sl != std::string::npos) name = name.substr(sl + 1);
        if (!name.empty()) out.push_back(name);
    }
    return out;
}

// A file of `dir` by name, any case ("" = none).
std::string findNoCase(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = safefs::toUtf8(it->path().filename());
        if (n.size() == name.size() && std::equal(n.begin(), n.end(), name.begin(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            }))
            return safefs::toUtf8(it->path());
    }
    return {};
}

// The cue's files are all in its folder? Names the server changed while sanitising are written back into the cue.
// `missing` = the first absent one.
bool cueComplete(const std::string& cue, std::string& missing) {
    const fs::path dir = safefs::u8(cue).parent_path();
    std::vector<std::string> files = cueFiles(cue);
    if (files.empty()) {
        missing = "(.bin)";
        return false;
    }
    bool rewrite = false;
    std::ifstream in(safefs::u8(cue));
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    for (const std::string& f : files) {
        if (!findNoCase(dir, f).empty()) continue;
        const std::string safe = wifi::sanitizeFileName(f);
        if (!safe.empty() && safe != f && !findNoCase(dir, safe).empty()) {
            for (std::size_t at = text.find(f); at != std::string::npos; at = text.find(f, at + safe.size())) text.replace(at, f.size(), safe);
            rewrite = true;
            continue;
        }
        missing = f;
        return false;
    }
    if (rewrite) std::ofstream(safefs::u8(cue), std::ios::binary | std::ios::trunc) << text;
    return true;
}

void removeFile(const std::string& p) {
    std::error_code ec;
    fs::remove(safefs::u8(p), ec);
}

}  // namespace

std::string Menu::wifiReceivedDir() const {
    const std::string pref = prefPath();
    return pref.empty() ? std::string() : pref + "Received";
}

void Menu::wifiRefreshSaves() {
    if (!wifi_) return;
    std::vector<wifi::SaveFile> files;
    for (const SaveSlot& s : listSaveSlots(true)) {
        if (!s.used) continue;
        const std::string detail = slotDetail(s);
        files.push_back({safefs::toUtf8(safefs::u8(slotPath(s.index)).filename()),
                         slotTitle(s, true) + (detail.empty() ? std::string() : "   " + detail)});
    }
    wifi_->setSaves(files);
}

void Menu::startWifiReceive() {
    if (wifi_ && wifi_->running()) return;
    wifiError_.clear();
    wifiMessage_.clear();
    wifiAddressAt_ = 0;
    wifiCutscenes_ = 0;
    const std::string received = wifiReceivedDir();
    if (received.empty()) {
        wifiError_ = "No folder for application data";
        return;
    }
    wifi_ = std::make_unique<wifi::Server>();
    wifi::Server::Config cfg;
    cfg.receivedDir = received;
    cfg.preserveDiscs = classicImport_;
    wifiPendingCue_.clear();
    cfg.savesDir = savesDir();
    // Data folder files from another OpenD2K ("Send to another device"): staged here, used on data-done (wifiHandle).
    if (const std::string root = d2k::platform::gameDataRoot(gameDataRoot); !root.empty())
        cfg.dataStageDir = safefs::toUtf8(safefs::u8(root) / "Wi-Fi.partial");
    cfg.log = [](const std::string& m) { SDL_Log("%s", m.c_str()); };
    if (wifiPreview_) cfg.token = "k7m2p9qx4d";  // screenshots: the same code every time
    // The page in the player's language.
    wifi::PageText t;
    static const char* const kLang[] = {"en", "fr", "de", "es", "ru", "uk", "zh-CN", "nl"};
    t.lang = kLang[std::clamp(render::uiLanguage(), 0, 7)];
    t.title = tr("Send files to OpenD2K");
    t.intro = tvLike() ? tr("Choose files from your own copy of Dune 2000. They go straight to OpenD2K on your TV over your Wi-Fi.")
                       : tr("Choose files from your own copy of Dune 2000. They go straight to OpenD2K on your device over your Wi-Fi.");
    t.accepted = tr("Accepted: game or cutscene installer (.exe), original CD image (.iso), PS1 disc (.cue + .bin), cutscenes (.vqa), saved games (.sav).");
    t.accepted += std::string(" ") + tr("Subtitles") + " (.srt).";
    t.choose = tr("Choose files");
    t.send = tr("Send");
    t.sending = tr("Sending %s");
    t.waitingDevice = tvLike() ? tr("Unpacking on your TV...") : tr("Unpacking on your device...");
    t.done = tr("Done");
    t.notAccepted = tr("Not accepted: %s");
    t.tooLarge = tr("File too large");
    t.noSpace = tr("Not enough free space on the device");
    t.busy = tr("The device is busy, try again in a moment");
    t.expired = tr("This page has expired: scan the code on the device again");
    t.lost = tr("Connection lost");
    t.saves = tr("Your saved games");
    t.noSaves = tr("No saved games yet.");
    t.savesNote = kTVOS ? tr("Download a copy to keep them safe: the Apple TV may delete local files when its storage runs low.")
                        : tr("Download a copy to keep them safe.");
    t.keepOpen = tr("Keep the Wi-Fi page open on the device while sending.");
    t.dataInvalid = tr("The sent files are not a complete Dune 2000 data folder");
    wifi_->setPageText(t);
    std::string err;
    if (!wifi_->start(cfg, err)) {
        SDL_Log("Wi-Fi receive: %s", err.c_str());
        wifiError_ = err;
        wifi_.reset();
        return;
    }
    wifiRefreshSaves();
}

void Menu::stopWifiReceive() {
    if (!wifi_) return;
    wifi_.reset();  // stops and joins
    wifiQrFor_.clear();
}

// A finished import of a received installer / CD (import_ started by wifiHandle).
void Menu::wifiPollImport(MenuResult& res) {
    if (!import_ || wifiImportId_ == 0) return;
    if (wifi_) wifi_->setUnpacking(wifiImportId_, import_->fraction());
    if (!import_->finished()) return;
    const ImportResult r = import_->result();
    import_.reset();
    importCancelled_ = false;
    cutscenesAt_ = 0;
    for (const std::string& p : wifiDeleteAfter_) removeFile(p);  // the installer / image: unpacked (or unusable)
    wifiDeleteAfter_.clear();
    const int id = wifiImportId_;
    wifiImportId_ = 0;
    if (!r.ok) {
        showImportError(r);
        wifiFinish(id, false, dataDirErrorText());
    } else if (r.moviesOnly) {
        wifiFinish(id, true, trf("%d cutscenes added", int(r.files)));
    } else {
        SDL_Log("Game data %s: %s", r.reused ? "reused" : "unpacked", r.dataDir.c_str());
        dataDirError.clear();
        wifiFinish(id, true, tr("Game data installed"));
        res.kind = MenuResult::DataDirChosen;  // the App loads it and comes back to this page
        res.dataDir = r.dataDir;
    }
}

void Menu::wifiFinish(int id, bool ok, const std::string& message) {
    SDL_Log("Wi-Fi receive: %s %s", ok ? "done:" : "failed:", message.c_str());
    wifiMessage_ = message;
    wifiMessageOk_ = ok;
    if (wifi_) wifi_->setResult(id, ok, message);
}

// A received file (main thread): hand it to the importer the data page uses for that kind.
void Menu::wifiHandle(const wifi::Received& f, MenuResult& res) {
    using K = wifi::FileKind;
    const fs::path dir = safefs::u8(f.path).parent_path();
    auto startImport = [&](const std::string& source, bool cd, std::vector<std::string> remove) {
        dataDirError.clear();
        importInfo_ = {};
        import_ = std::make_unique<InstallerImportTask>(source, dataDir_, gameDataRoot, cd);
        wifiImportId_ = f.id;
        wifiDeleteAfter_ = std::move(remove);
        if (wifi_) wifi_->setUnpacking(f.id, 0);
    };
    // A disc image (.cue + its files, or a lone .bin): the PS1 disc when it is one, else the original PC CD.
    auto disc = [&](const std::string& image, std::vector<std::string> parts) {
        if (classicImport_) {
            const bool ok = settings_.setPs1Image(image, true);
            if (ok) {
                wantSave = true;
                cutscenesAt_ = 0;
            } else {
                // Only discard the file just received. A CUE can refer to an earlier, valid BIN.
                removeFile(f.path);
                std::error_code ec;
                fs::remove(dir, ec);  // only succeeds on an empty folder
            }
            wifiFinish(f.id, ok, ok ? tr("PS1 models use a fixed camera.")
                                    : tr("Could not read PS1 models. Choose a valid .cue or .bin file."));
            return;
        }
        if (Movies::checkPs1Image(image).empty()) {
            settings_.setPs1Image(image);
            wantSave = true;
            cutscenesAt_ = 0;
            wifiFinish(f.id, true, ps1DiscIsRussian(image) ? tr("Russian PS1 disc image set: voices and cutscenes for \"Russian (PS1)\"")
                                                           : tr("PS1 disc image set: its movies fill in for missing PC cutscenes"));
            return;
        }
        startImport(image, true, std::move(parts));
    };
    switch (f.kind) {
    case K::Installer: startImport(f.path, false, {f.path}); return;
    case K::CdImage: startImport(f.path, true, {f.path}); return;
    case K::CueSheet: {
        std::string missing;
        if (!cueComplete(f.path, missing)) {
            wifiPendingCue_ = f.path;
            wifiFinish(f.id, true, trs1("Waiting for %s", missing));
            return;
        }
        std::vector<std::string> parts{f.path};
        for (const std::string& b : cueFiles(f.path)) parts.push_back(findNoCase(dir, b));
        wifiPendingCue_.clear();
        disc(f.path, parts);
        return;
    }
    case K::DiscBin: {
        if (classicImport_ && safefs::u8(wifiPendingCue_).parent_path() != dir) wifiPendingCue_.clear();
        std::string missing;
        if (!wifiPendingCue_.empty() && cueComplete(wifiPendingCue_, missing)) {
            const std::string cue = wifiPendingCue_;
            wifiPendingCue_.clear();
            std::vector<std::string> parts{cue};
            for (const std::string& b : cueFiles(cue)) parts.push_back(findNoCase(dir, b));
            disc(cue, parts);
            return;
        }
        if (!wifiPendingCue_.empty()) {  // still not all of the cue's files (a multi-track disc)
            wifiFinish(f.id, true, trs1("Waiting for %s", missing));
            return;
        }
        disc(f.path, {f.path});
        return;
    }
    case K::Subtitle: {
        const auto status=captions::importTrack(Movies::subtitleFolder(),f.fileName,safefs::u8(f.path));
        removeFile(f.path);
        using captions::Import;
        const bool ok=status==Import::Added || status==Import::Kept;
        const auto message=status==Import::Added ? tr("Ready") : status==Import::Kept ? tr("File already exists") :
            status==Import::Failed?tr("Cannot write the subtitle file"):tr("Check the SRT file");
        wifiFinish(f.id,ok,std::string(tr("Subtitles"))+"   "+message);
        return;
    }
    case K::Movie: {
        const std::string moviesDir = appMoviesDir(gameDataRoot);
        std::error_code ec;
        fs::create_directories(safefs::u8(moviesDir), ec);
        const fs::path dest = safefs::u8(moviesDir) / safefs::u8(f.fileName);
        fs::remove(dest, ec);
        std::string why;
        if (moviesDir.empty() || !safefs::movePath(safefs::u8(f.path), dest, why)) {
            removeFile(f.path);
            wifiFinish(f.id, false, trs1("Could not store the cutscene: %s", why));
            return;
        }
        ++wifiCutscenes_;
        cutscenesAt_ = 0;
        if (hasData()) {
            const auto [found, total] = cutsceneCount();
            wifiFinish(f.id, true, trf("Cutscene added (%d of %d cutscenes found)", found, total));
        } else {
            wifiFinish(f.id, true, trf("%d cutscenes added", wifiCutscenes_));
        }
        return;
    }
    case K::Save: {
        std::vector<std::uint8_t> bytes;
        safefs::readAll(safefs::u8(f.path), bytes, nullptr);
        removeFile(f.path);
        try {
            (void)game::readSaveMeta(bytes);
        } catch (const std::exception& e) {
            SDL_Log("Wi-Fi receive: %s is not a save game: %s", f.fileName.c_str(), e.what());
            wifiFinish(f.id, false, tr("Not an OpenD2K saved game"));
            return;
        }
        // The slot of the same name when it is empty, else the first empty one; never over an existing save.
        const std::vector<SaveSlot> slots = listSaveSlots(true);
        int target = -1;
        std::string up = f.fileName;
        for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (const SaveSlot& s : slots) {
            std::string n = safefs::toUtf8(safefs::u8(slotPath(s.index)).filename());
            for (char& c : n) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (n == up && !s.used) target = s.index;
        }
        for (int i = 0; target < 0 && i < kSaveSlots; ++i)
            if (!slots[std::size_t(i)].used) target = i;
        if (target < 0) {
            wifiFinish(f.id, false, tr("All save slots are in use: delete a saved game first"));
            return;
        }
        std::string err;
        if (!writeSaveSlot(target, bytes, err)) {
            wifiFinish(f.id, false, err);
            return;
        }
        wifiRefreshSaves();
        SaveSlot shown;
        for (const SaveSlot& s : listSaveSlots(true))
            if (s.index == target) shown = s;
        wifiFinish(f.id, true, trs1("Saved game added: %s", slotTitle(shown, true)));
        return;
    }
    case K::DataFolder: {
        // Another OpenD2K sent its unpacked data folder (platform/wifi_send.hpp): <stage>/Dune 2000/data. Checked, then moved
        // to <GameData>/Wi-Fi (an earlier received copy is replaced) and used like an unpacked installer.
        std::error_code ec;
        const fs::path stage = safefs::u8(f.path);
        if (normalizeDataDir(safefs::toUtf8(stage / "Dune 2000")).empty()) {
            fs::remove_all(stage, ec);
            wifiFinish(f.id, false, tr("The sent files are not a complete Dune 2000 data folder"));
            return;
        }
        const fs::path root = stage.parent_path();
        fs::path dest = root / "Wi-Fi";
        const fs::path old = root / "Wi-Fi.old";
        if (fs::exists(dest, ec)) {
            fs::remove_all(old, ec);
            fs::rename(dest, old, ec);  // it may be the folder in use: moved aside, removed after the switch
            for (int n = 2; ec && n < 10; ++n) {  // could not move it (open files on Windows): another name
                dest = root / ("Wi-Fi " + std::to_string(n));
                ec.clear();
                if (fs::exists(dest, ec)) ec = std::make_error_code(std::errc::file_exists);
            }
        }
        std::string why;
        if (ec || !safefs::movePath(stage, dest, why)) {
            const std::string reason = why.empty() ? ec.message() : why;
            fs::remove_all(stage, ec);
            if (dest == root / "Wi-Fi" && fs::exists(old, ec) && !fs::exists(dest, ec)) fs::rename(old, dest, ec);  // the earlier copy back
            why = reason;
            wifiFinish(f.id, false, trs1("Could not store the game data: %s", why));
            return;
        }
        fs::remove_all(old, ec);
        std::ofstream(dest / ".d2k-extracted", std::ios::binary) << "wifi\nfiles=" << wifi_->status().dataFiles << "\n";
        const std::string dir = normalizeDataDir(safefs::toUtf8(dest / "Dune 2000"));
        SDL_Log("Wi-Fi receive: game data folder received: %s", dir.c_str());
        dataDirError.clear();
        wifiFinish(f.id, true, tr("Game data installed"));
        res.kind = MenuResult::DataDirChosen;  // the App loads it and comes back to this page
        res.dataDir = dir;
        return;
    }
    case K::None: break;
    }
    removeFile(f.path);
    wifiFinish(f.id, false, trs1("Not accepted: %s", f.fileName));
}

// The QR code of `url` (modules, row-major) for drawing.
void Menu::wifiBuildQr(const std::string& url) {
    if (url == wifiQrFor_) return;
    wifiQrFor_ = url;
    wifiQr_.clear();
    wifiQrSize_ = 0;
    try {
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(url.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        wifiQrSize_ = qr.getSize();
        wifiQr_.resize(std::size_t(wifiQrSize_) * std::size_t(wifiQrSize_));
        for (int y = 0; y < wifiQrSize_; ++y)
            for (int x = 0; x < wifiQrSize_; ++x) wifiQr_[std::size_t(y * wifiQrSize_ + x)] = qr.getModule(x, y) ? 1 : 0;
    } catch (const std::exception& e) {
        SDL_Log("QR code: %s", e.what());
    }
}

bool Menu::openWifiPreview(const std::string& name) {
    static const char* const kNames[] = {"wifi", "wifi-receiving", "wifi-unpacking", "wifi-done", "wifi-error", "wifi-noaddress",
                                         "wifi-data"};
    for (int i = 0; i < 7; ++i)
        if (name == kNames[i]) {
            // "wifi": the real page (address, server); the others a fixed address and code with a status.
            wifiPreview_ = i;
            open(MenuPage::WifiReceive);
            return true;
        }
    return false;
}

MenuResult Menu::pageWifiReceive() {
    MenuResult res;
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    backdrop(render::Texture{}, 0);
    float s = std::max(1.0f, std::floor(std::min(w / 640.0f, h / 400.0f)));
    if (phoneUi()) s = std::max(s, std::round(13 * dp() / 12.5f * 2) / 2);
    ui_.textScale = s;
    const bool phone = phoneUi();
    const float cx = w / 2.0f;
    if (!wifi_ && wifiError_.empty()) startWifiReceive();

    // Received files -> the importers (one at a time: the page sends the next file after this one's result).
    if (wifi_ && !import_) {
        wifi::Received f;
        if (wifi_->takeReceived(f)) wifiHandle(f, res);
    }
    wifiPollImport(res);

    // The address (rechecked every 3 s: the Wi-Fi may connect while the page is open).
    const Uint64 now = SDL_GetTicks();
    if (wifiAddressAt_ == 0 || now - wifiAddressAt_ > 3000) {
        wifiAddressAt_ = now;
        const std::string ip = wifiPreview_ == 5 ? std::string() : wifiPreview_ ? std::string("192.168.1.23") : wifi::pickLanAddress(wifi::localAddresses());
        if (ip != wifiAddress_) {
            wifiAddress_ = ip;
            if (wifi_ && !ip.empty()) SDL_Log("Wi-Fi receive: %s", wifi_->url(ip).c_str());
            if (ip.empty()) SDL_Log("Wi-Fi receive: no local network address");
        }
    }
    const std::string url = wifi_ && !wifiAddress_.empty() ? wifi_->url(wifiAddress_) : std::string();
    if (!url.empty()) wifiBuildQr(url);

    // Title.
    float y = std::round(h * 0.05f);
    const float titleS = phone ? 2.0f * s : 3 * s;
    ui_.text(tr("Receive files over Wi-Fi"), cx, y, theme::kTitle, titleS, Align::Centre);
    y += ui_.textHeight(titleS) + (phone ? 10 : 16) * s;

    float bw = 220 * s, bh = 18 * s + 8;
    if (phone) {
        bh = std::max(bh, std::round(48 * dp()));
        bw = std::min(float(w) * 0.6f, std::max(bw, std::round(320 * dp())));
    }
    const float bottom = h - bh - 18 * s;  // the Back button's row
    const bool portrait = h > w || phone;
    // The QR code's square (white with the quiet zone) and the text column.
    float q = portrait ? std::min(w * 0.72f, (bottom - y) * 0.48f) : std::min(w * 0.40f, bottom - y - 8 * s);
    q = std::max(q, 60.f);
    SDL_FRect qr, col;
    if (portrait) {
        qr = {std::round(cx - q / 2), y, q, q};
        col = {24.f * s, y + q + 12 * s, w - 48.f * s, bottom - (y + q + 12 * s)};
    } else {
        const float gap = 28 * s, colW = std::min(w * 0.46f, 420.f * s);
        const float x0 = std::round((w - (q + gap + colW)) / 2);
        qr = {x0, y, q, q};
        col = {x0 + q + gap, y, colW, bottom - y};
    }

    if (!wifiError_.empty()) {
        ui_.panel(qr);
        ui_.wrapped(trs1("Could not start the receiver: %s", wifiError_), {qr.x + 10 * s, qr.y + 10 * s, qr.w - 20 * s, qr.h - 20 * s},
                    theme::kBad, s);
    } else if (url.empty() || wifiQrSize_ == 0) {
        ui_.panel(qr);
        ui_.wrapped(tr("Connect this device to your Wi-Fi or network"), {qr.x + 12 * s, qr.y + qr.h / 2 - 20 * s, qr.w - 24 * s, qr.h / 2},
                    theme::kAccent, std::max(s, std::floor(1.5f * s)));
    } else {
        // White square, 4 modules of quiet zone, black modules (runs along each row).
        const int total = wifiQrSize_ + 8;
        const float px = std::floor(q / float(total));
        const float side = px * float(total);
        const float ox = std::round(qr.x + (q - side) / 2), oy = std::round(qr.y + (q - side) / 2);
        ui_.fill({ox, oy, side, side}, Colour{255, 255, 255, 255});
        for (int my = 0; my < wifiQrSize_; ++my)
            for (int mx = 0; mx < wifiQrSize_;) {
                if (!wifiQr_[std::size_t(my * wifiQrSize_ + mx)]) {
                    ++mx;
                    continue;
                }
                int run = 1;
                while (mx + run < wifiQrSize_ && wifiQr_[std::size_t(my * wifiQrSize_ + mx + run)]) ++run;
                ui_.fill({ox + (mx + 4) * px, oy + (my + 4) * px, run * px, px}, Colour{0, 0, 0, 255});
                mx += run;
            }
    }

    // The text column.
    float ty = col.y;
    const float lineGap = 6 * s;
    auto para = [&](const std::string& text, Colour c, float scale) {
        ty += ui_.wrapped(text, {col.x, ty, col.w, std::max(0.f, bottom - ty)}, c, scale) + lineGap;
    };
    if (!url.empty()) {
        para(tr("Scan the code with your phone's camera,"), theme::kText, s);
        para(tr("or type this address in a browser on your phone or computer, on the same Wi-Fi:"), theme::kDim, s);
        float as = s;  // the largest size at which the address fits on one line
        for (float k : {2.5f, 2.f, 1.75f, 1.5f, 1.25f})
            if (ui_.textWidth(url, k * s) <= col.w) {
                as = k * s;
                break;
            }
        ui_.text(url, col.x + (portrait ? col.w / 2 : 0), ty, theme::kAccent, as, portrait ? Align::Centre : Align::Left);
        ty += ui_.textHeight(as) + 14 * s;
    } else if (wifiError_.empty()) {
        para(tr("This device has no local network address yet. Connect it to the same Wi-Fi or network as your phone or computer."),
             theme::kText, s);
    }

    // Status: waiting / receiving / unpacking / the last result.
    wifi::Status st = wifi_ ? wifi_->status() : wifi::Status{};
    if (wifiPreview_ == 6) {
        st.state = wifi::Status::Receiving;
        st.file = "GAMESFX/S06V1-07.AUD";
        st.got = 10, st.total = 20;
    } else if (wifiPreview_ == 1) {
        st.state = wifi::Status::Receiving;
        st.file = "Dune 2000 Gruntmods Edition 1.6.7.exe";
        st.got = 141, st.total = 312;
    } else if (wifiPreview_ == 2) {
        st.state = wifi::Status::Unpacking;
        st.file = "Dune 2000 Gruntmods Edition 1.6.7.exe";
        st.fraction = 0.58f;
    } else if (wifiPreview_ == 3) {
        st.state = wifi::Status::Done;
        st.message = tr("Game data installed");
    } else if (wifiPreview_ == 4) {
        st.state = wifi::Status::Error;
        st.message = tr("The installer file looks damaged or incomplete. Please download it again.");
    }
    const float barW = std::min(col.w, 360.f * s);
    const float barX = portrait ? cx - barW / 2 : col.x;
    auto progress = [&](float frac) {
        const SDL_FRect bar{barX, ty, barW, 10 * s};
        ui_.fill(bar, Colour{0, 0, 0, 160});
        ui_.fill({bar.x, bar.y, bar.w * std::clamp(frac, 0.f, 1.f), bar.h}, theme::kAccent);
        ui_.outline(bar, theme::kEdge);
        ty += bar.h + lineGap;
    };
    const float ss = std::max(s, std::floor(1.25f * s));
    switch (st.state) {
    case wifi::Status::Receiving: {
        const float frac = st.total ? float(double(st.got) / double(st.total)) : 0.f;
        if (st.dataFiles > 0 || wifiPreview_ == 6) {  // a data folder from another OpenD2K: many small files
            para(trf("Receiving game data: %d files", wifiPreview_ == 6 ? 4321 : st.dataFiles), theme::kAccent, ss);
            para(st.file, theme::kDim, s);
        } else
            para(trs1("Receiving %s", st.file) + "  " + std::to_string(int(frac * 100)) + "%", theme::kAccent, ss);
        progress(frac);
        break;
    }
    case wifi::Status::Received:
    case wifi::Status::Unpacking:
        para(trs1("Unpacking %s", st.file) + "  " + std::to_string(int(st.fraction * 100 + 0.5f)) + "%", theme::kAccent, ss);
        progress(st.fraction);
        break;
    case wifi::Status::Done: para(st.message, kGood, ss); break;
    case wifi::Status::Error: para(st.message, theme::kBad, ss); break;
    case wifi::Status::Waiting: {
        if (!url.empty()) {
            static const char* const kDots[] = {"", ".", "..", "..."};
            para(std::string(tr("Waiting for files")) + kDots[(now / 500) % 4], theme::kText, ss);
        }
        break;
    }
    }
    ty += 4 * s;
    para(std::string(tr("Only files of your own copy of Dune 2000: installers (.exe), CD image (.iso), PS1 disc (.cue + .bin), cutscenes (.vqa), saved games (.sav).")) +
             " " + tr("Subtitles") + " (.srt).", theme::kDim, s);
    para(tr("Receiving stops when you leave this page."), theme::kDim, s);

    // Back (Cancel while an import runs: the import stops first).
    const bool importing = import_ != nullptr && wifiImportId_ != 0;
    const bool cancelling = importing && importCancelled_;
    const std::string label = importing ? (cancelling ? tr("Cancelling...") : tr("Cancel")) : tr("Back");
    if (ui_.button({cx - bw / 2, bottom, bw, bh}, label, ButtonStyle::Primary, !cancelling) || ui_.takeBack()) {
        if (importing) {
            import_->cancel();
            importCancelled_ = true;
        } else {
            open(wifiFromSubtitles_ ? MenuPage::Subtitles : classicImport_ ? MenuPage::Graphics : MenuPage::DataDir);
        }
    }
    return res;
}

}  // namespace d2k::platform
