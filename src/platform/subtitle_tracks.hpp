#pragma once
#include "formats/subtitles.hpp"

#include <filesystem>
#include <string>

namespace d2k::platform::captions {
struct Source {
    std::string where; // local VQA file or ps1:<entry>
    std::string image; // local PS1 disc, only for ps1:<entry>
};
std::string key(const Source& source);
std::filesystem::path trackPath(const std::filesystem::path& folder, const std::string& id, const std::string& lang);
formats::subtitles::Track load(const std::filesystem::path& folder, const std::string& id, const std::string& lang);
// A generated track is also an editable local document. Never replace an existing one.
bool store(const std::filesystem::path& folder, const std::string& id, const std::string& lang,
           const formats::subtitles::Track& track);
enum class Import { Added, Kept, Invalid, Failed };
// A manually selected local transfer can only add a valid movie-specific SRT.
Import importTrack(const std::filesystem::path& folder, const std::string& name, const std::filesystem::path& staged);
} // namespace d2k::platform::captions
