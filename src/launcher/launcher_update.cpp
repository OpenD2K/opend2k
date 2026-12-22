#include "launcher/launcher_update.hpp"

#include "formats/sha256.hpp"
#include "formats/tar_reader.hpp"
#include "formats/utf8_bom.hpp"
#include "formats/zip_reader.hpp"
#include "launcher/launcher_place.hpp"
#include "platform/http_client.hpp"
#include "platform/pack_update.hpp"
#include "platform/safe_fs.hpp"
#include "platform/user_dir_choice.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace d2k::launcher {

namespace fs = std::filesystem;
namespace pu = platform::packupdate;
namespace http = platform::http;
namespace safefs = platform::safefs;

namespace {

double nowSec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string iniValue(const fs::path& file, const std::string& key) {
    std::ifstream in(file);
    formats::skipUtf8Bom(in);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == ';' || line[0] == '#') continue;
        if (line.substr(0, eq) == key) return line.substr(eq + 1);
    }
    return {};
}

bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

// Renames `from` over `to` (the old `to` moved aside first and deleted afterwards).
bool swapIn(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code ec;
    const fs::path old = to.parent_path() / (".old-" + to.filename().string());
    fs::remove_all(old, ec);
    const bool had = fs::exists(to, ec);
    if (had) {
        fs::rename(to, old, ec);
        if (ec) {
            error = "cannot move " + safefs::toUtf8(to) + " aside (a file in use?): " + ec.message();
            return false;
        }
    }
    fs::rename(from, to, ec);
    if (ec) {
        error = "cannot rename " + safefs::toUtf8(from) + ": " + ec.message();
        if (had) fs::rename(old, to, ec);
        return false;
    }
    fs::remove_all(old, ec);
    return true;
}

// The one top folder of a zip ("" when the entries are not all in one).
std::string zipTopFolder(const std::string& zipPath) {
    formats::zip::Archive a;
    std::string err;
    if (!a.open(zipPath, err)) return {};
    std::string top;
    for (const auto& e : a.entries()) {
        const std::string safe = formats::zip::safeRelativePath(e.name);
        const auto slash = safe.find('/');
        if (slash == std::string::npos && !e.directory) return {};
        const std::string t = safe.substr(0, slash);
        if (top.empty()) top = t;
        if (t != top) return {};
    }
    return top.empty() ? std::string() : top + "/";
}

}  // namespace

Updater::Updater(Config cfg) : cfg_(std::move(cfg)) {
    st_.installed = installedVersion();
}

Updater::~Updater() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

InstallState Updater::readStateFile() const { return parseState(readText(safefs::u8(cfg_.root) / "state.ini")); }

bool Updater::writeStateFile(const InstallState& s, std::string& error) const {
    const fs::path file = safefs::u8(cfg_.root) / "state.ini", tmp = safefs::u8(cfg_.root) / "state.ini.new";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o || !(o << writeState(s))) {
            error = "cannot write " + safefs::toUtf8(tmp);
            return false;
        }
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if (ec) {
        fs::remove(file, ec);
        fs::rename(tmp, file, ec);
    }
    if (ec) error = "cannot write " + safefs::toUtf8(file) + ": " + ec.message();
    return !ec;
}

std::string Updater::installedVersion() const {
    if (cfg_.inPlace) return buildVersion(cfg_.root, cfg_.platform.os);
    return currentDir().empty() ? std::string() : readStateFile().current;
}

std::string Updater::currentDir() const {
    if (cfg_.inPlace) return holdsGame(cfg_.root, cfg_.platform.os) ? cfg_.root : std::string();
    const InstallState s = readStateFile();
    if (s.current.empty()) return {};
    const fs::path dir = safefs::u8(cfg_.root) / "versions" / s.current;
    std::error_code ec;
    if (!fs::exists(safefs::u8(gameCommand(safefs::toUtf8(dir), cfg_.platform.os).checkPath), ec)) return {};
    return safefs::toUtf8(dir);
}

Updater::Status Updater::status() const {
    std::lock_guard l(m_);
    return st_;
}

void Updater::check() { start(false); }
void Updater::update() { start(true); }

void Updater::cancel() { cancel_ = true; }

void Updater::start(bool doUpdate) {
    if (running_.exchange(true)) return;
    if (worker_.joinable()) worker_.join();
    cancel_ = false;
    worker_ = std::thread([this, doUpdate] {
        try {
            work(doUpdate);
        } catch (const std::exception& e) {
            fail(std::string("unexpected error: ") + e.what());
        } catch (...) {
            fail("unexpected error");
        }
        running_ = false;
    });
}

void Updater::fail(const std::string& error) {
    std::lock_guard l(m_);
    st_.state = cancel_.load() ? State::Cancelled : State::Failed;
    st_.error = cancel_.load() ? std::string() : error;
    st_.phase = Phase::None;
}

void Updater::setPhase(Phase p, std::uint64_t total) {
    std::lock_guard l(m_);
    st_.phase = p;
    st_.done = 0;
    st_.total = total;
    st_.bytesPerSec = 0;
    speedT0_ = nowSec();
}

bool Updater::progress(std::uint64_t done, std::uint64_t total) {
    const double t = nowSec();
    std::lock_guard l(m_);
    st_.done = done;
    st_.total = total;
    if (st_.phase == Phase::Download && t - speedT0_ > 0.5) st_.bytesPerSec = double(done) / (t - speedT0_);
    return !cancel_.load();
}

bool Updater::fetchRelease() {
    {
        std::lock_guard l(m_);
        st_.state = State::Checking;
        st_.error.clear();
    }
    std::string why;
    if (!http::available(&why)) {
        std::lock_guard l(m_);
        st_.state = State::Offline;
        st_.error = why;
        return false;
    }
    std::string body;
    const http::Response r = http::getText(cfg_.releaseUrl, body, 2u << 20, cancel_);
    formats::ReleaseInfo info;
    std::string err;
    if (!r.ok) err = r.status == 403 || r.status == 429 ? "request limit reached, try again later" : r.status == 404 ? "no release published yet" : r.error;
    else if (!formats::parseReleaseInfo(body, cfg_.releaseUrl, info, err)) err = "bad release info: " + err;
    std::lock_guard l(m_);
    if (!err.empty()) {
        st_.state = cancel_.load() ? State::Cancelled : State::Offline;
        st_.error = err;
        return false;
    }
    st_.haveRelease = true;
    st_.release = info;
    st_.latest = info.version;
    st_.choice = chooseAssets(info, cfg_.platform);
    st_.installed = installedVersion();
    st_.action = decide(st_.installed, st_.latest);
    st_.notes = notesLines(info.notes);
    st_.state = State::Checked;
    return true;
}

void Updater::work(bool doUpdate) {
    bool have = false;
    {
        std::lock_guard l(m_);
        have = st_.haveRelease;
    }
    if ((!doUpdate || !have) && !fetchRelease()) return;
    if (!doUpdate) return;
    Status s = status();
    {
        std::lock_guard l(m_);
        st_.state = State::Working;
        st_.error.clear();
        st_.packsUpdated = 0;
    }
    if (s.action != Action::None) {
        if (s.choice.build < 0) {
            fail("the latest release has no build for this system");
            return;
        }
        if (!updateBuild(s)) return;
    }
    s = status();
    if (!updatePacks(s)) return;
    std::lock_guard l(m_);
    st_.state = State::Done;
    st_.phase = Phase::None;
    st_.installed = installedVersion();
    st_.action = decide(st_.installed, st_.latest);
}

bool Updater::downloadWhole(const std::string& url, const std::string& part, std::uint64_t size, const std::string& sha256) {
    std::error_code ec;
    const fs::path partPath = safefs::u8(part);
    safefs::ensureDir(partPath.parent_path());
    std::uint64_t have = fs::exists(partPath, ec) ? fs::file_size(partPath, ec) : 0;
    if (ec || (size && have > size)) {
        fs::remove(partPath, ec);
        have = 0;
    }
    setPhase(Phase::Download, size);
    if (!size || have < size) {
        std::string lastError;
        bool ok = false;
        for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
            if (attempt == 1) {  // second round: from the start (a server without ranges / a bad part)
                fs::remove(partPath, ec);
                have = 0;
            }
            std::ofstream out;
            std::uint64_t written = have;
            http::Callbacks cb;
            cb.onStart = [&](int, bool partial, std::int64_t len) {
                if (have > 0 && !partial) written = 0;
                if (size && len >= 0 && written + std::uint64_t(len) > size) return false;
                out.open(partPath, std::ios::binary | (written > 0 ? std::ios::app : std::ios::trunc));
                return bool(out);
            };
            cb.onData = [&](const void* p, std::size_t n) {
                if (size && written + n > size) return false;
                if (!out.write(static_cast<const char*>(p), std::streamsize(n))) return false;
                written += n;
                return progress(written, size);
            };
            http::Request req;
            req.url = url;
            req.resumeFrom = std::int64_t(have);
            const http::Response r = http::get(req, cb, cancel_);
            out.close();
            if (cancel_.load() || r.cancelled) {
                fail("cancelled");
                return false;
            }
            ok = r.ok && (!size || written == size);
            if (!ok) {
                lastError = r.ok ? "download incomplete" : (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
                have = fs::exists(partPath, ec) ? fs::file_size(partPath, ec) : 0;
            }
        }
        if (!ok) {
            fail(lastError);
            return false;
        }
    }
    setPhase(Phase::Verify, size);
    std::uint64_t done = 0;
    const std::string got = pu::hashFile(part, [&](std::size_t n) {
        done += n;
        return progress(done, size);
    });
    if (cancel_.load()) {
        fail("cancelled");
        return false;
    }
    if (got != sha256) {
        fs::remove(partPath, ec);
        fail("checksum mismatch - the download was damaged, please retry");
        return false;
    }
    return true;
}

bool Updater::updateBuild(const Status& s) {
    const std::string v = s.latest;
    if (!isSafeVersion(v)) {
        fail("bad release version " + v);
        return false;
    }
    const formats::ReleaseAsset& asset = s.release.assets[std::size_t(s.choice.build)];
    const fs::path root = safefs::u8(cfg_.root);
    const fs::path work = cfg_.inPlace ? root / kUpdateDir : root;
    const fs::path dl = work / ".download", newDir = cfg_.inPlace ? work / "new" : root / "versions" / (".new-" + v),
                   finalDir = root / "versions" / v;
    std::error_code ec;
    if (!platform::user_data_detail::writableDir(root) || !safefs::ensureDir(dl) || !safefs::ensureDir(newDir.parent_path())) {
        fail("cannot write to " + safefs::toUtf8(root));
        return false;
    }
    if (cfg_.inPlace && safefs::isDir(root / "OpenD2K.app" / "Contents" / "Resources" / "portable")) {
        fail("this OpenD2K.app carries its own game data, so the launcher leaves it as it is");
        return false;
    }
    setPhase(Phase::Plan);
    // The per-file list (optional) and the archive's checksum (required).
    formats::FileList list;
    bool haveList = false;
    std::string expectSha;
    if (s.choice.fileList >= 0) {
        std::string body, err;
        const http::Response r = http::getText(s.release.assets[std::size_t(s.choice.fileList)].url, body, 64u << 20, cancel_);
        haveList = r.ok && formats::parseFileList(body, list, err) && list.archive == asset.name &&
                   (!asset.size || !list.archiveSize || list.archiveSize == asset.size) && formats::isSha256Hex(list.archiveSha256);
        if (haveList) expectSha = list.archiveSha256;
    }
    if (expectSha.empty() && s.choice.checksum >= 0) {
        std::string body;
        if (http::getText(s.release.assets[std::size_t(s.choice.checksum)].url, body, 4096, cancel_).ok && body.size() >= 64) {
            std::string h = body.substr(0, 64);
            std::transform(h.begin(), h.end(), h.begin(), [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); });
            if (formats::isSha256Hex(h)) expectSha = h;
        }
    }
    if (cancel_.load()) {
        fail("cancelled");
        return false;
    }
    if (expectSha.empty()) {
        fail("the release has no checksum for " + asset.name);
        return false;
    }
    if (const fs::space_info sp = fs::space(root, ec); !ec && sp.available < asset.size * 4 + (128ull << 20)) {
        fail("not enough free disk space");
        return false;
    }
    fs::remove_all(newDir, ec);
    bool built = false;
    const std::string cur = currentDir();
    // 1. Only the changed files, beside a complete copy of the current build.
    if (haveList && !cur.empty()) {
        formats::FileList cached;
        const bool haveCached = pu::readInstalledList(cur, cached);
        formats::LocalFiles have;
        std::string err;
        setPhase(Phase::Plan);
        auto scan = [&] {
            if (!cfg_.inPlace)
                return pu::scanTree(cur, haveCached ? &cached : nullptr, {pu::kInstalledList}, have,
                                    [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err);
            // A portable folder also holds the player's files: only the build's own files are looked at.
            std::uint64_t n = 0;
            for (const auto& f : list.files) {
                if (!progress(n++, list.files.size())) return false;
                const fs::path p = safefs::u8(cur) / safefs::u8(f.path);
                std::uintmax_t size = 0;
                if (!safefs::isFile(p) || !safefs::fileSize(p, size) || size != f.size) continue;
                have[f.path] = {size, pu::hashFile(safefs::toUtf8(p))};
            }
            return true;
        };
        if (scan()) {
            const formats::UpdatePlan plan = formats::planUpdate(list, have, {pu::kInstalledList});
            const auto ranges = formats::coalesceRanges(list, plan.fetch);
            if (formats::deltaWorthwhile(plan, ranges, list.archiveSize)) {
                {
                    std::lock_guard l(m_);
                    st_.delta = true;
                }
                const std::string staging = safefs::toUtf8(dl / ("build-" + v + "-files"));
                setPhase(Phase::Download, pu::pendingBytes(list, plan.fetch, staging));
                const pu::FetchStatus f = pu::fetchFiles(list, plan.fetch, pu::httpFetcher(asset.url, cancel_), staging,
                                                         [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err);
                if (f == pu::FetchStatus::Cancelled || cancel_.load()) {
                    fail("cancelled");
                    return false;
                }
                if (f == pu::FetchStatus::Failed) {
                    fail(err);
                    return false;
                }
                if (f == pu::FetchStatus::Ok) {
                    setPhase(Phase::Install, plan.keep.size() + plan.fetch.size());
                    if (!pu::buildTree(safefs::toUtf8(newDir), cur, list, plan, staging,
                                       [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err)) {
                        fs::remove_all(newDir, ec);
                        fail(err);
                        return false;
                    }
                    fs::remove_all(safefs::u8(staging), ec);
                    built = true;
                }
                // NoRanges: the whole archive below.
                std::lock_guard l(m_);
                st_.delta = built;
            }
        } else if (cancel_.load()) {
            fail("cancelled");
            return false;
        }
    }
    // 2. The whole archive.
    const std::string part = safefs::toUtf8(dl / (asset.name + ".part"));
    if (!built) {
        if (!downloadWhole(asset.url, part, asset.size, expectSha)) return false;
        setPhase(Phase::Install, asset.size);
        auto prog = [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); };
        formats::zip::ExtractResult x;
        const std::string lowerName = [&] {
            std::string n = asset.name;
            std::transform(n.begin(), n.end(), n.begin(), [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); });
            return n;
        }();
        if (endsWith(lowerName, ".tar.gz") || endsWith(lowerName, ".tgz"))
            x = formats::tar::extractTarGz(part, safefs::toUtf8(newDir), haveList ? list.prefix : "auto", prog);
        else if (endsWith(lowerName, ".zip"))
            x = formats::zip::extractAll(part, safefs::toUtf8(newDir), haveList ? list.prefix : zipTopFolder(part), prog);
        else
            x.error = "the launcher cannot unpack " + asset.name;
        if (!x.ok) {
            fs::remove_all(newDir, ec);
            fail(x.cancelled ? "cancelled" : "unpacking failed: " + x.error);
            return false;
        }
    }
    // Every file checked before the build is made current.
    if (haveList) {
        setPhase(Phase::Verify, list.totalSize());
        std::string err;
        if (!pu::verifyTree(safefs::toUtf8(newDir), list, [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err)) {
            fs::remove_all(newDir, ec);
            fail(cancel_.load() ? "cancelled" : "the new build is incomplete: " + err);
            return false;
        }
        if (!cfg_.inPlace) pu::writeInstalledList(safefs::toUtf8(newDir), list);
    }
    if (!fs::exists(safefs::u8(gameCommand(safefs::toUtf8(newDir), cfg_.platform.os).checkPath), ec)) {
        fs::remove_all(newDir, ec);
        fail("the downloaded build has no game program for this system");
        return false;
    }
    std::string err;
    if (cfg_.inPlace) {
        setPhase(Phase::Install);
        const bool ok = installOver(safefs::toUtf8(newDir), cfg_.root, safefs::toUtf8(work / "previous"), err,
                                    [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); });
        fs::remove_all(newDir, ec);
        if (!ok) {
            fail(err);
            return false;
        }
        fs::remove(safefs::u8(part), ec);
        std::lock_guard l(m_);
        st_.installed = v;
        return true;
    }
    if (!swapIn(newDir, finalDir, err)) {
        fs::remove_all(newDir, ec);
        fail(err);
        return false;
    }
    // Switch: only now does Play start the new build.
    InstallState st = readStateFile();
    if (st.current != v) st.previous = st.current;
    st.current = v;
    if (!writeStateFile(st, err)) {
        fail(err);
        return false;
    }
    fs::remove(safefs::u8(part), ec);
    // Older builds (all but current + previous) and leftovers of failed runs.
    std::vector<std::string> installed;
    for (const auto& e : fs::directory_iterator(root / "versions", ec)) {
        const std::string n = safefs::toUtf8(e.path().filename());
        if (n.rfind(".new-", 0) == 0 || n.rfind(".old-", 0) == 0) fs::remove_all(e.path(), ec);
        else if (e.is_directory(ec)) installed.push_back(n);
    }
    for (const std::string& old : prunable(installed, st)) fs::remove_all(root / "versions" / old, ec);
    std::lock_guard l(m_);
    st_.installed = v;
    return true;
}

bool Updater::updatePacks(const Status& s) {
    if (cfg_.prefDir.empty() || s.choice.artManifest < 0) return true;
    const std::string murl = s.release.assets[std::size_t(s.choice.artManifest)].url;
    std::string body, err;
    formats::ArtPackManifest m;
    if (!http::getText(murl, body, 256 * 1024, cancel_).ok || !formats::parseArtPackManifest(body, murl, m, err)) return true;  // optional
    std::vector<const formats::ArtPackManifest*> items{&m};
    for (const auto& e : m.extras) items.push_back(&e);
    const std::string engine = installedVersion();
    for (const formats::ArtPackManifest* it : items) {
        const char* set = formats::aiVoicesSet(it->install);
        const fs::path dest = set ? safefs::u8(cfg_.prefDir) / "Voices" / set : safefs::u8(cfg_.prefDir) / "artpacks" / it->name;
        const fs::path ini = dest / "installed.ini";
        std::error_code ec;
        if (!fs::exists(ini, ec)) continue;  // not installed by a download (or not at all): the game offers it
        const std::string iv = iniValue(ini, "version"), isha = iniValue(ini, "sha256");
        const int c = formats::compareVersions(it->version, iv);
        const bool newer = c > 0 || (c == 0 && !isha.empty() && isha != it->sha256);
        if (!newer || iv.empty()) continue;
        if (!it->minEngine.empty() && !engine.empty() && formats::compareVersions(engine, it->minEngine) < 0) continue;
        {
            std::lock_guard l(m_);
            st_.item = it->title.empty() ? it->name : it->title;
        }
        if (!updatePack(*it, safefs::toUtf8(dest))) return false;
        // installed.ini + the manifest, as the game writes them.
        {
            std::ofstream o(ini);
            o << "; written by the OpenD2K Launcher (launcher/launcher_update.cpp)\nname=" << it->name << "\nversion=" << it->version
              << "\nsha256=" << it->sha256 << "\nlicence=" << it->licence << "\n";
        }
        std::ofstream(dest / "artpack-manifest.json", std::ios::binary) << body;
        std::lock_guard l(m_);
        ++st_.packsUpdated;
        st_.item.clear();
    }
    return true;
}

bool Updater::updatePack(const formats::ArtPackManifest& item, const std::string& destStr) {
    const fs::path dest = safefs::u8(destStr);
    const fs::path dl = safefs::u8(cfg_.prefDir) / "artpacks" / ".download";
    std::error_code ec;
    safefs::ensureDir(dl);
    setPhase(Phase::Packs);
    formats::FileList list;
    bool haveList = false;
    if (!item.fileListUrl.empty()) {
        std::string body, err;
        haveList = http::getText(item.fileListUrl, body, 64u << 20, cancel_).ok &&
                   (item.fileListSha256.empty() || formats::Sha256::hex(body.data(), body.size()) == item.fileListSha256) &&
                   formats::parseFileList(body, list, err) && list.archiveSha256 == item.sha256;
    }
    const std::vector<std::string> keepNames{"installed.ini", "artpack-manifest.json", pu::kInstalledList};
    if (haveList) {
        formats::FileList cached;
        const bool haveCached = pu::readInstalledList(destStr, cached);
        formats::LocalFiles have;
        std::string err;
        setPhase(Phase::Plan);
        if (!pu::scanTree(destStr, haveCached ? &cached : nullptr, keepNames, have,
                          [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err)) {
            fail(cancel_.load() ? "cancelled" : err);
            return false;
        }
        const formats::UpdatePlan plan = formats::planUpdate(list, have, keepNames);
        const auto ranges = formats::coalesceRanges(list, plan.fetch);
        if (plan.upToDate() || formats::deltaWorthwhile(plan, ranges, item.size)) {
            const std::string staging = safefs::toUtf8(dl / (item.name + "-delta-" + item.sha256.substr(0, 16)));
            pu::FetchStatus f = pu::FetchStatus::Ok;
            if (!plan.fetch.empty()) {
                setPhase(Phase::Download, pu::pendingBytes(list, plan.fetch, staging));
                for (const std::string& url : item.urls) {
                    f = pu::fetchFiles(list, plan.fetch, pu::httpFetcher(url, cancel_), staging,
                                       [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); }, err);
                    if (f == pu::FetchStatus::Ok || f == pu::FetchStatus::Cancelled || f == pu::FetchStatus::NoRanges) break;
                }
            }
            if (f == pu::FetchStatus::Cancelled || cancel_.load()) {
                fail("cancelled");
                return false;
            }
            if (f == pu::FetchStatus::Failed) {
                fail(item.name + ": " + err);
                return false;
            }
            if (f == pu::FetchStatus::Ok) {
                setPhase(Phase::Install);
                if (!pu::applyInPlace(destStr, list, plan, staging, err)) {
                    fail(item.name + ": " + err);
                    return false;
                }
                pu::writeInstalledList(destStr, list);
                fs::remove_all(safefs::u8(staging), ec);
                fs::remove(dl, ec);  // only when empty
                return true;
            }
        }
    }
    // The whole zip (same .part name as the game's download: either resumes the other's).
    if (item.urls.empty()) {
        fail(item.name + ": no download URL");
        return false;
    }
    const std::string part = safefs::toUtf8(dl / (item.name + "-" + item.sha256.substr(0, 16) + ".zip.part"));
    if (!downloadWhole(item.urls[0], part, item.size, item.sha256)) return false;
    std::string prefix = haveList ? list.prefix : std::string();
    if (!haveList) {
        formats::zip::Archive a;
        std::string err;
        if (a.open(part, err))
            for (const auto& e : a.entries()) {
                const std::string safe = formats::zip::safeRelativePath(e.name);
                for (const std::string& dir : {item.name + "/", "artpacks/" + item.name + "/"})
                    if (safe.compare(0, dir.size(), dir) == 0) prefix = dir;
                if (!prefix.empty()) break;
            }
    }
    if (prefix.empty()) {
        fail(item.name + ": the zip has no " + item.name + "/ folder");
        return false;
    }
    setPhase(Phase::Install, item.size);
    const fs::path tmp = dest.parent_path() / (".install-" + item.name);
    fs::remove_all(tmp, ec);
    const auto x = formats::zip::extractAll(part, safefs::toUtf8(tmp), prefix,
                                            [this](std::uint64_t d, std::uint64_t t) { return progress(d, t); });
    std::string err;
    if (!x.ok || !swapIn(tmp, dest, err)) {
        fs::remove_all(tmp, ec);
        fail(x.ok ? err : (x.cancelled ? "cancelled" : "unpacking failed: " + x.error));
        return false;
    }
    if (haveList) pu::writeInstalledList(destStr, list);
    fs::remove(safefs::u8(part), ec);
    fs::remove(dl, ec);
    return true;
}

int Updater::runBlocking(bool doUpdate, const std::function<void(const std::string&)>& log) {
    log("Release info: " + cfg_.releaseUrl + " (HTTP backend " + http::backendName() + ")");
    log((cfg_.inPlace ? "Portable game folder: " : "Launcher folder: ") + cfg_.root + (cfg_.prefDir.empty() ? std::string() : ", game data folder: " + cfg_.prefDir));
    start(doUpdate);
    Phase last = Phase::None;
    int lastPct = -1;
    while (busy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const Status s = status();
        const int pct = s.total ? int(s.done * 100 / s.total) : 0;
        if (s.phase != last || pct / 10 != lastPct / 10) {
            static const char* const kPhase[] = {"", "comparing files", "downloading", "verifying", "installing", "art packs"};
            if (s.phase != Phase::None) log(std::string("  ") + kPhase[int(s.phase)] + (s.item.empty() ? "" : " (" + s.item + ")") + " " + std::to_string(pct) + "%");
            last = s.phase;
            lastPct = pct;
        }
    }
    if (worker_.joinable()) worker_.join();
    const Status s = status();
    if (s.haveRelease) {
        log("Latest release: " + s.latest + ", installed: " + (s.installed.empty() ? std::string("none") : s.installed));
        log("  build asset: " + (s.choice.build >= 0 ? s.release.assets[std::size_t(s.choice.build)].name : std::string("none for this system")) +
            (s.choice.fileList >= 0 ? " (+ per-file list)" : "") + (s.choice.artManifest >= 0 ? ", art pack manifest" : ""));
    }
    if (s.state == State::Offline || s.state == State::Failed || s.state == State::Cancelled) {
        log("Failed: " + s.error);
        return 1;
    }
    if (doUpdate)
        log(std::string("Done: ") + (s.delta ? "changed files only, " : "") + "current build " + (s.installed.empty() ? "none" : s.installed) + ", " +
            std::to_string(s.packsUpdated) + " art pack(s) updated; Play starts " + currentDir());
    return 0;
}

}  // namespace d2k::launcher
