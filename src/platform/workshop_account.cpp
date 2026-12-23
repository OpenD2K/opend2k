#include "platform/workshop_account.hpp"

#include "editor/workshop_text.hpp"
#include "platform/http_client.hpp"
#include "platform/safe_fs.hpp"

#include <algorithm>
#include <fstream>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif
#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace d2k::platform::workshop {
namespace fs = std::filesystem;

std::string serverAddress(const std::string& setting) {
    if (setting.empty()) return kDefaultServer;
    std::string s = setting;
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (s.ends_with('/')) s.pop_back();
    const auto start = s.find("://");
    if (start == std::string::npos || !http::urlAllowed(s)) return {};
    // A host and perhaps a port. No path, no credentials, no query.
    std::string host = s.substr(start + 3), port;
    const auto colon = host.starts_with('[') ? host.find(':', host.find(']')) : host.find(':');
    if (colon != std::string::npos) {
        port = host.substr(colon + 1);
        host.resize(colon);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos) return {};
        if (const int n = std::stoi(port); n < 1 || n > 65535) return {};
    }
    if (host == "[::1]") return s;
    return host.empty() || host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos ? std::string{} : s;
}

bool validKey(const std::string& k) {
    return k.size() == 68 && k.starts_with("d2k_") && k.find_first_not_of("0123456789abcdef", 4) == std::string::npos;
}

std::optional<Login> KeyFile::load() const {
    if (path_.empty() || server_.empty()) return {};
    std::ifstream in(safefs::u8(path_), std::ios::binary);
    std::string server, line;
    Login l;
    while (std::getline(in, line) && line.size() < 512) {
        if (line.starts_with("server=")) server = line.substr(7);
        else if (line.starts_with("name=")) l.name = line.substr(5);
        else if (line.starts_with("key=")) l.key = line.substr(4);
    }
    if (server != server_ || !validKey(l.key)) return {};
    if (!editor::workshop::plainText(l.name, 200)) l.name.clear();
    return l;
}

bool KeyFile::save(const Login& l) const {
    if (path_.empty() || server_.empty() || !validKey(l.key)) return false;
    const std::string text = "# The key of your OpenD2K workshop account. Never give this file to anybody. To end it: Sign out.\nserver=" + server_ +
                             "\nname=" + l.name + "\nkey=" + l.key + "\n";
    const std::string part = path_ + ".part";
    std::error_code ec;
    fs::remove(safefs::u8(part), ec);
#if defined(_WIN32)
    {
        std::ofstream out(safefs::u8(part), std::ios::binary);
        out << text;
        if (!out.flush()) return false;
    }
#else
    // Readable for this user only, from the first byte on.
    const int f = ::open(part.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (f < 0) return false;
    const bool written = ::write(f, text.data(), text.size()) == ssize_t(text.size());
    if (::close(f) != 0 || !written) {
        fs::remove(safefs::u8(part), ec);
        return false;
    }
#endif
    fs::rename(safefs::u8(part), safefs::u8(path_), ec);
    if (const auto back = load(); !back || back->key != l.key) {
        fs::remove(safefs::u8(part), ec);
        return false;
    }
#if defined(__APPLE__)
    // Not in iCloud or computer backups of the device (Android: res/xml/backup_rules.xml).
    if (CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8*>(path_.data()), CFIndex(path_.size()), false)) {
        CFURLSetResourcePropertyForKey(url, kCFURLIsExcludedFromBackupKey, kCFBooleanTrue, nullptr);
        CFRelease(url);
    }
#endif
    return true;
}

void KeyFile::forget(const std::string& key) const {
    std::error_code ec;
    if (const auto now = load(); now && now->key == key) fs::remove(safefs::u8(path_), ec);
}

}  // namespace d2k::platform::workshop
