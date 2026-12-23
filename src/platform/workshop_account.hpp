#pragma once
// Which website the workshop talks to, and the key of a signed-in game. The key is worth an account: it stays in one
// file of the user's data folder (not in settings.ini, saves or logs, not in device backups), belongs to one address,
// and is only ever sent there.

#include <optional>
#include <string>

namespace d2k::platform::workshop {

inline constexpr const char* kDefaultServer = "https://opend2k.com";
// "https://host[:port]", or "http://" for this computer only (tests). Anything else gives "". Empty = the default.
std::string serverAddress(const std::string& setting);

struct Login {
    std::string key, name;
};
bool validKey(const std::string& key);  // "d2k_" and 64 hex digits

class KeyFile {
public:
    KeyFile(std::string folder, std::string server) : path_(folder.empty() ? std::string{} : folder + "workshop.key"), server_(std::move(server)) {}
    std::optional<Login> load() const;  // nothing for another server's key
    bool save(const Login& login) const;
    void forget(const std::string& key) const;  // only when it still holds this key

private:
    std::string path_, server_;
};

}  // namespace d2k::platform::workshop
