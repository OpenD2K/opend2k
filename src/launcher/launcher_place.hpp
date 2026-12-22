#pragma once
// Where the launcher keeps the game (docs/launcher.md "Where things live"): its own folder with versions/, or a
// portable game folder that is updated in place. No SDL, no network, so game_test runs it on throwaway folders.
//
// In place means that the folder holds the game itself, so the player's own files can be anywhere around it (UserData/, art packs,
// notes). Nothing in there is ever deleted: a program file that changes is moved to kUpdateDir/previous and stays
// there until the next update.

#include <filesystem>
#include <functional>
#include <string>

namespace d2k::launcher {

struct Place {
    std::string root;      // the folder shown to the player
    bool inPlace = false;  // the game sits directly in `root` (else root/versions/<version>/)
    std::string prefDir;   // the settings / saves / art packs of a portable game; "" = the per-user folder
};

// The folder's game program is there (gameCommand's checkPath).
bool holdsGame(const std::string& dir, const std::string& os);

// What a folder is, in this order: a build of a launcher folder (-> that launcher folder); a game or a portable
// marker (-> in place); a launcher folder, an empty or a new one (-> versions/ in it); a folder with other files
// (-> its subfolder "OpenD2K", so nothing is mixed with them). Reads only.
Place placeOf(const std::string& folder, const std::string& os);

// launcher.ini in `dir`: the folder the player chose ("" = none). A folder inside `dir` is stored relative to it, so a
// portable launcher works on a USB stick under any drive letter.
std::string readChosenFolder(const std::string& dir);
bool writeChosenFolder(const std::string& dir, const std::string& folder, std::string& error);

// The version of a game folder, from the first "## x.y.z" heading of its CHANGELOG.md (every release has it), else
// from the launcher's installed-files.txt; "?" when it holds a game without either.
std::string buildVersion(const std::string& dir, const std::string& os);

// In-place update: work files in <folder>/.opend2k-update/ (new/, previous/, downloads).
inline constexpr const char* kUpdateDir = ".opend2k-update";

// Puts every file of `newDir` into `folder`. A file with the same content stays; one that changes goes to
// `previousDir` first (emptied before), and on macOS so do files of OpenD2K.app that the new app no longer has. Any
// error puts everything back. CHANGELOG.md comes last: it tells the version, so an interrupted update is done again.
bool installOver(const std::string& newDir, const std::string& folder, const std::string& previousDir, std::string& error,
                 const std::function<bool(std::uint64_t, std::uint64_t)>& progress = {});

}  // namespace d2k::launcher
