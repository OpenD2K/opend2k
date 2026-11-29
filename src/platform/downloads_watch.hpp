#pragma once
// Finding the Gruntmods Edition installer the player downloaded himself (ROADMAP 0.0.4 "easier game data setup
// within Gruntmods' rules"). The data-folder page opens Gruntmods' own download page in the browser
// (kGruntmodsEditionPage); this only LOOKS in the usual Downloads folder for the finished file so the page can
// offer "Found: <name> - Unpack". No downloading here, ever: Gruntmods asked for links to their pages only, no
// in-app download, no mirrors (ROADMAP "Gruntmods answer (2026-11-14)").

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace d2k::platform {

// Gruntmods' page for the free Gruntmods Edition (the player downloads the installer there himself).
inline constexpr const char* kGruntmodsEditionPage = "https://gruntmods.com/dune_2000_gruntmods_edition/";

// The player's usual Downloads folder: macOS ~/Downloads; Windows the Downloads known folder (else
// %USERPROFILE%\Downloads); Linux XDG_DOWNLOAD_DIR (environment, else ~/.config/user-dirs.dirs), else ~/Downloads.
// "" on iOS / Android (they keep the system picker / the Documents folder). D2K_DOWNLOADS_DIR overrides it
// (tests; "-" = none).
std::string downloadsDir();

// "Dune 2000 Gruntmods Edition*.exe" (case-insensitive; '_' counts as a space, as some browsers save it).
bool isGruntmodsEditionInstallerName(const std::string& fileName);

// Re-checks the Downloads folder at most every kIntervalMs (one directory listing) and reports the newest
// COMPLETE installer: a regular file with no partial-download sibling (<name>.crdownload / .part / .download),
// not written to for 2 s, and with the same size as at the previous check when it was seen before.
class GruntmodsDownloadWatch {
public:
    static constexpr std::uint64_t kIntervalMs = 2000;
    // `nowMs`: SDL_GetTicks(). Returns the full path of the installer found, "" when none (yet).
    const std::string& poll(std::uint64_t nowMs);
    const std::string& found() const { return found_; }
    const std::string& dir() const { return dir_; }
    void reset() { *this = GruntmodsDownloadWatch{}; }

private:
    bool started_ = false;
    std::uint64_t lastMs_ = 0;
    std::string dir_;
    std::string found_;
    std::map<std::string, std::uintmax_t> sizes_;  // path -> size at the previous check
};

}  // namespace d2k::platform
