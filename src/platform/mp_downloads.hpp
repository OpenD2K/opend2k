#pragma once
// Community content received in a multiplayer lobby (docs/multiplayer.md section 14): one folder per content
// fingerprint in the user data folder, never in the game install:
//   <prefPath>/mp-downloads/<fingerprint>/        laid out like a game folder (data/maps, data/Missions,
//                                                 CustomCampaignData/..., campaigns/): the overlay the content
//                                                 lookups (formats/content_manifest.hpp) and loadGameData use
//   <prefPath>/mp-downloads/<fingerprint>.part/   while a transfer runs (renamed once every file and the whole set
//                                                 passed the checks; removed on failure)
// A folder that exists is complete and verified, so the next lobby with the same fingerprint needs no transfer.

#include <cstdint>
#include <string>

namespace d2k::platform {

std::string mpDownloadsRoot();                     // --mp-downloads / D2K_MP_DOWNLOADS, else <prefPath>/mp-downloads
void setMpDownloadsRoot(const std::string& dir);   // (--mp-downloads, tests)
std::string mpDownloadDir(std::uint64_t fingerprint);    // the complete folder, "" when there is none
std::string mpDownloadPath(std::uint64_t fingerprint);   // where it goes (exists or not)
std::string mpDownloadStage(std::uint64_t fingerprint);  // the staging folder of a running transfer

}  // namespace d2k::platform
