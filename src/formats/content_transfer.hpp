#pragma once
// The files side of the in-lobby transfer of community content (docs/multiplayer.md section 14; the wire protocol is
// net/file_transfer.hpp). Pure: files and bytes, no SDL, no network.
//
// Host: transferManifestOf turns the content manifest of the lobby's choice into the list a joiner gets: every file
// with its download place, size and FNV-1a hash, and whether the host sends it (Send) or the joiner must already
// have it in its own game data (Local). Only community content is ever sent (the provenance rule): a file must have
// ContentOrigin::Community (found in a community place: a custom map, a community mission, a mods folder, colours /
// players files, OpenD2K's campaigns/ folder), its name must not be one of the original game's files, its download
// path must pass sanitizeTransferPath, and a mods-folder file that is byte-for-byte the original data file it
// replaces is not sent either (Local: the joiner copies its own). When in doubt a file is Local.
//
// Joiner: planTransfer compares the offer with its own files: identical ones are copied into the staging folder,
// the rest is requested; a Local file this machine does not have (with the same size and hash) refuses the whole
// transfer ("Missing original game data"). storeTransferFile verifies each received file against the offer and
// writes it below the staging folder (never anywhere else).

#include "formats/content_manifest.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace d2k::formats {

// Limits of one transfer (one lobby choice).
inline constexpr std::uint64_t kTransferMaxFile = 32ull << 20;   // one file
inline constexpr std::uint64_t kTransferMaxTotal = 50ull << 20;  // everything sent for one choice
inline constexpr std::size_t kTransferMaxFiles = 4096;           // entries in one offer

// `rel` ("data/Missions/My Map.MAP") as a safe download path, or "" when refused: relative ('/' separators), no empty
// / "." / ".." parts, no drive letters, colons, backslashes, control characters or Windows device names, at most 240
// characters, one of the download places (data/maps/<file>, data/Missions/<file>, campaigns/<file>,
// CustomCampaignData/<campaign>/<mods>/data/..., CustomCampaignData/<campaign>/Colours|Players/<file>) and an allowed
// file type (transferExtensionAllowed).
std::string sanitizeTransferPath(const std::string& rel);
// The file types a transfer may carry: game data only (.map .mis .ini .txt .pal .r8 .r16 .bin .uib .uil .aud .rs),
// never programs or scripts.
bool transferExtensionAllowed(const std::string& name);

enum class TransferKind : std::uint8_t { Send = 0, Local = 1 };

struct TransferEntry {
    std::string role;  // the manifest name ("map", "mods/bin/templates.bin", "rules.ini", ...)
    std::string dest;  // the download place ("" = the file stays in the data folder: never copied)
    std::uint64_t size = 0, hash = 0;
    TransferKind kind = TransferKind::Local;
    std::string localRel;  // Local mods-folder copies of original files: the data-folder file it equals ("bin/X.BIN")
    std::string hostPath;  // host only, never sent: the file to read
};

struct TransferManifest {
    std::uint64_t fingerprint = 0;  // the lobby's content hash this offer is for
    std::vector<TransferEntry> entries;
    std::string refusal;  // host: why nothing can be sent ("" = it can)
    bool nothingToSend = false;  // the refusal is: no community file at all (the original game's own content)
    std::uint64_t sendBytes() const;
    int sendCount() const;
};

// Host: the offer for `m` (the host's manifest of the choice; `dataDir` finds the original data files a mods folder
// copies). refusal set: no community file to send, a file too large, the total over kTransferMaxTotal, or a
// community file the rules refuse (path, type).
TransferManifest transferManifestOf(const ContentManifest& m, const std::string& dataDir, std::uint64_t fingerprint);

struct TransferPlan {
    std::vector<bool> want;  // per entry: request it from the host
    std::uint64_t wantBytes = 0;
    std::string refusal;     // "" = the plan works
    bool missingOriginal = false;  // refusal because this machine lacks an original file of the choice
};
// Joiner: what to fetch, copying the files this machine already has (same size and hash) into `stageDir`. `local` is
// this machine's own manifest of the same choice (without the overlay).
TransferPlan planTransfer(const TransferManifest& offer, const ContentManifest& local, const std::string& dataDir,
                          const std::string& stageDir);
// Joiner: a received file - checks the entry is one that was wanted, the size and the hash, then writes it below
// `stageDir`. False + `error` on any mismatch (nothing is written).
bool storeTransferFile(const TransferManifest& offer, int index, const std::vector<std::uint8_t>& bytes, const std::string& stageDir,
                       std::string& error);

// FNV-1a of bytes (the manifest's file hash).
std::uint64_t contentHashBytes(const std::uint8_t* p, std::size_t n);

}  // namespace d2k::formats
