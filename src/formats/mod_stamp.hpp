#pragma once
// The part of a mod recorded in a save. No local paths, file contents or cosmetic packs.
#include <string>

namespace d2k::formats {

enum class ModKind { Cosmetic, Content, Rules };

struct ModStamp {
    ModKind kind = ModKind::Cosmetic;
    std::string folder, version, hash;
    bool operator==(const ModStamp&) const = default;
};

}  // namespace d2k::formats
