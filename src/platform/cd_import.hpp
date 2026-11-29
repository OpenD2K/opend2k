#pragma once
// Building the game data folder from the original 1998 Dune 2000 PC CD (docs/formats.md "ISO 9660",
// "InstallShield 3 .Z"): the CD as an image (.iso, or a raw .bin / its .cue), a mounted CD or a
// copied CD folder. Its SETUP/SETUP.Z (InstallShield 3, formats/is3.*) holds the installed game;
// the files of a full install are unpacked, the disc's MISSIONS, MUSIC and MOVIES folders copied:
//   <GameData root>/Dune 2000 CD (<volume>)/Dune 2000/            DUNE2000.EXE, .DAT, ...  (SETUP.Z "DUNE")
//                                           Dune 2000/data/       R16/R8, bin, UI_DATA, GAMESFX, maps (.. "DUNE\Data")
//                                           Dune 2000/data/Missions, data/Music   (the disc's MISSIONS, MUSIC)
//                                           Dune 2000/movies      (the disc's MOVIES: the cutscenes)
// the same place and marker (".d2k-extracted") as the Gruntmods installer import
// (platform/installer_import.hpp), which runs this through InstallerImportTask for CD sources.
// The Westwood online API files (SETUP.Z "API") are left out (Windows-only WOLAPI).

#include "formats/nsis.hpp"  // Progress / ProgressFn (shared with the installer import)
#include "platform/installer_import.hpp"

#include <string>

namespace d2k::platform {

// True when `path` should go to importCd: a disc image by extension (.iso, .cue, .bin, .img), or a
// folder / file on a CD (or a copy of one) whose SETUP/SETUP.Z exists: the CD root, its SETUP folder,
// SETUP.EXE / AUTORUN.EXE / SETUP.Z there.
bool isCdSource(const std::string& path);

// Synchronous import (or reuse of an earlier complete copy of the same CD). `rootOverride`: the
// GameData root (tests, --game-data-root).
ImportResult importCd(const std::string& source, const std::string& rootOverride = {},
                      const formats::nsis::ProgressFn& progress = {});

}  // namespace d2k::platform
