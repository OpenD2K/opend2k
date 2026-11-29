// The files side of the in-lobby community content transfer (formats/content_transfer.hpp).

#include "formats/content_transfer.hpp"
#include "platform/safe_fs.hpp"

#include "formats/io.hpp"
#include "formats/mission_ini.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

namespace d2k::formats {

namespace {

namespace fs = std::filesystem;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> splitPath(const std::string& p) {
    std::vector<std::string> parts;
    std::size_t a = 0;
    while (a <= p.size()) {
        const std::size_t b = std::min(p.find('/', a), p.size());
        parts.push_back(p.substr(a, b - a));
        a = b + 1;
    }
    return parts;
}

bool safeComponent(const std::string& c) {
    if (c.empty() || c == "." || c == ".." || c.size() > 120) return false;
    for (unsigned char ch : c)
        if (ch < 0x20 || ch == 0x7f || ch == ':' || ch == '\\' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
            return false;
    if (c.back() == ' ' || c.back() == '.') return false;  // Windows drops them: two names, one file
    // Windows device names (CON, NUL, COM1, ...), with or without an extension.
    std::string base = lower(c.substr(0, c.find('.')));
    static const char* const kDev[] = {"con", "prn", "aux", "nul"};
    for (const char* d : kDev)
        if (base == d) return false;
    if (base.size() == 4 && (base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0) && std::isdigit(static_cast<unsigned char>(base[3])))
        return false;
    return true;
}

bool writeFile(const fs::path& path, const std::vector<std::uint8_t>& bytes, std::string& error) {
    std::string why;
    if (platform::safefs::writeFileVerified(path, bytes, why)) return true;
    error = "cannot write " + path.filename().string() + " (" + why + ")";
    return false;
}

bool fileMatches(const std::string& path, std::uint64_t size, std::uint64_t hash, std::vector<std::uint8_t>* bytes = nullptr) {
    if (path.empty()) return false;
    std::error_code ec;
    if (fs::file_size(path, ec) != size || ec) return false;
    std::vector<std::uint8_t> b;
    try {
        b = readFile(path);
    } catch (const std::exception&) {
        return false;
    }
    if (b.size() != size || contentHashBytes(b.data(), b.size()) != hash) return false;
    if (bytes) *bytes = std::move(b);
    return true;
}

// A data-folder file by its relative path ("bin/ARMOUR.BIN", "DATA.R16"), case-insensitive.
std::string dataFile(const std::string& dataDir, const std::string& rel) {
    const fs::path p(rel);
    return findOverlayFile(std::string(), dataDir, p.parent_path().generic_string(), p.filename().string());
}

// The part of a mods-folder download path below its data/ folder ("CustomCampaignData/C/M/data/bin/X.BIN" -> "bin/X.BIN").
std::string modsRel(const std::string& dest) {
    const auto parts = splitPath(dest);
    if (parts.size() < 5 || lower(parts[0]) != "customcampaigndata" || lower(parts[3]) != "data") return {};
    std::string r;
    for (std::size_t i = 4; i < parts.size(); ++i) r += (r.empty() ? "" : "/") + parts[i];
    return r;
}

}  // namespace

std::uint64_t contentHashBytes(const std::uint8_t* p, std::size_t n) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

bool transferExtensionAllowed(const std::string& name) {
    static const std::set<std::string> kExt = {".map", ".mis", ".ini", ".txt", ".pal", ".r8", ".r16", ".bin", ".uib", ".uil", ".aud", ".rs"};
    return kExt.count(lower(fs::path(name).extension().string())) > 0;
}

std::string sanitizeTransferPath(const std::string& rel) {
    if (rel.empty() || rel.size() > 240 || rel.front() == '/') return {};
    const auto parts = splitPath(rel);
    for (const std::string& c : parts)
        if (!safeComponent(c)) return {};
    if (!transferExtensionAllowed(parts.back())) return {};
    const std::string top = lower(parts[0]);
    const std::size_t n = parts.size();
    bool placeOk = false;
    if (top == "data" && n == 3) placeOk = lower(parts[1]) == "maps" || lower(parts[1]) == "missions";
    else if (top == "campaigns" && n == 2) placeOk = true;
    else if (top == "customcampaigndata" && n >= 4) {
        const std::string third = lower(parts[2]);
        if (n == 4) placeOk = third == "colours" || third == "players";
        if (n >= 5 && n <= 10 && lower(parts[3]) == "data") placeOk = true;  // <campaign>/<mods>/data/...
    }
    if (!placeOk) return {};
    std::string out;
    for (const std::string& c : parts) out += (out.empty() ? "" : "/") + c;
    return out;
}

std::uint64_t TransferManifest::sendBytes() const {
    std::uint64_t n = 0;
    for (const TransferEntry& e : entries)
        if (e.kind == TransferKind::Send) n += e.size;
    return n;
}

int TransferManifest::sendCount() const {
    int n = 0;
    for (const TransferEntry& e : entries) n += e.kind == TransferKind::Send;
    return n;
}

TransferManifest transferManifestOf(const ContentManifest& m, const std::string& dataDir, std::uint64_t fingerprint) {
    TransferManifest out;
    out.fingerprint = fingerprint;
    if (!m.complete) {
        out.refusal = "the host cannot load this map / mission itself";
        return out;
    }
    std::set<std::string> dests;
    for (const ContentFile& f : m.files) {
        if (f.origin == ContentOrigin::Value || !f.present) continue;  // values are in the fingerprint; an absent file stays absent
        TransferEntry e;
        e.role = f.name;
        e.size = f.size;
        e.hash = f.hash;
        e.hostPath = f.path;
        e.kind = TransferKind::Local;
        if (f.origin == ContentOrigin::Community) {
            e.dest = sanitizeTransferPath(f.dest);
            const bool originalName = isOriginalGameFileName(fs::path(f.path).filename().string()) || isOriginalGameFileName(f.dest);
            if (e.dest.empty()) {
                out.refusal = "the file " + fs::path(f.path).filename().string() + " cannot be sent (its type or place is not allowed)";
                out.entries.clear();
                return out;
            }
            if (!dests.insert(lower(e.dest)).second) {
                out.refusal = "two files would go to " + e.dest;
                out.entries.clear();
                return out;
            }
            if (!originalName) {
                e.kind = TransferKind::Send;
                // A mods-folder file identical to the original data file it replaces is the original file: not sent.
                if (const std::string rel = modsRel(e.dest); !rel.empty() && fileMatches(dataFile(dataDir, rel), f.size, f.hash)) {
                    e.kind = TransferKind::Local;
                    e.localRel = rel;
                }
            }
            if (e.kind == TransferKind::Send && e.size > kTransferMaxFile) {
                out.refusal = "the file " + fs::path(f.path).filename().string() + " is too large to send";
                out.entries.clear();
                return out;
            }
        }
        out.entries.push_back(std::move(e));
    }
    if (out.entries.size() > kTransferMaxFiles) out.refusal = "too many files to send";
    else if (out.sendCount() == 0) {
        out.refusal = "nothing to send: this map / mission is part of the original game data";
        out.nothingToSend = true;
    }
    else if (out.sendBytes() > kTransferMaxTotal) out.refusal = "too large to send (more than 50 MB)";
    if (!out.refusal.empty()) out.entries.clear();
    return out;
}

TransferPlan planTransfer(const TransferManifest& offer, const ContentManifest& local, const std::string& dataDir, const std::string& stageDir) {
    TransferPlan plan;
    plan.want.assign(offer.entries.size(), false);
    auto refuse = [&](const std::string& why, bool original = false) {
        plan.refusal = why;
        plan.missingOriginal = original;
        plan.want.assign(offer.entries.size(), false);
        plan.wantBytes = 0;
        return plan;
    };
    if (offer.entries.empty() || offer.entries.size() > kTransferMaxFiles) return refuse("the host's offer is empty or too long");
    std::set<std::string> dests;
    std::uint64_t total = 0;
    for (const TransferEntry& e : offer.entries) {
        // Everything from the host is checked again here: places, types, sizes, original names.
        if (!e.dest.empty()) {
            if (sanitizeTransferPath(e.dest) != e.dest) return refuse("the host offered an unsafe file name: " + e.dest);
            if (!dests.insert(lower(e.dest)).second) return refuse("the host offered " + e.dest + " twice");
        }
        if (e.kind == TransferKind::Send) {
            if (e.dest.empty() || isOriginalGameFileName(e.dest)) return refuse("the host offered an original game file: " + e.dest);
            if (e.size > kTransferMaxFile) return refuse("the host offered a file over the size limit");
            total += e.size;
        }
        if (!e.localRel.empty() && (e.localRel.find("..") != std::string::npos || e.localRel.front() == '/')) return refuse("the host's offer is malformed");
    }
    if (total > kTransferMaxTotal) return refuse("the host offered more than 50 MB");
    std::error_code ec;
    for (std::size_t i = 0; i < offer.entries.size(); ++i) {
        const TransferEntry& e = offer.entries[i];
        // This machine's copy: the data-folder file an original mods copy equals, else the same role in its own manifest.
        std::string src;
        if (!e.localRel.empty()) src = dataFile(dataDir, e.localRel);
        else
            for (const ContentFile& f : local.files)
                if (f.name == e.role && f.present) src = f.path;
        std::vector<std::uint8_t> bytes;
        const bool have = fileMatches(src, e.size, e.hash, e.dest.empty() ? nullptr : &bytes);
        if (e.kind == TransferKind::Local && !have) {
            const std::string what = e.dest.empty() ? e.role : fs::path(e.dest).filename().string();
            return refuse("Missing original game data: install the game data (" + what + ")", true);
        }
        if (!have) {
            plan.want[i] = true;
            plan.wantBytes += e.size;
            continue;
        }
        if (e.dest.empty()) continue;  // an original file that stays in the data folder
        std::string err;
        if (!writeFile(fs::path(stageDir) / fs::path(e.dest), bytes, err)) return refuse(err);
    }
    (void)ec;
    return plan;
}

bool storeTransferFile(const TransferManifest& offer, int index, const std::vector<std::uint8_t>& bytes, const std::string& stageDir,
                       std::string& error) {
    if (index < 0 || index >= static_cast<int>(offer.entries.size())) {
        error = "the host sent an unknown file";
        return false;
    }
    const TransferEntry& e = offer.entries[static_cast<std::size_t>(index)];
    const std::string dest = sanitizeTransferPath(e.dest);
    if (e.kind != TransferKind::Send || dest.empty() || dest != e.dest) {
        error = "the host sent a file it may not send";
        return false;
    }
    if (bytes.size() != e.size || contentHashBytes(bytes.data(), bytes.size()) != e.hash) {
        error = fs::path(e.dest).filename().string() + " failed its check (size or hash)";
        return false;
    }
    return writeFile(fs::path(stageDir) / fs::path(dest), bytes, error);
}

}  // namespace d2k::formats
