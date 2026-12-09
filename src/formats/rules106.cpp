#include "formats/rules106.hpp"

#include <cstring>

namespace d2k::formats::rules106 {

namespace {
template <std::size_t N> void setName(char (&dst)[N], const char* s) {
    std::memset(dst, 0, N);
    std::strncpy(dst, s, N - 1);
}
}  // namespace

std::uint64_t fnv1a(std::span<const std::uint8_t> bytes) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::uint8_t c : bytes) {
        h ^= c;
        h *= 0x100000001b3ull;
    }
    return h;
}

bool isCdTemplates(std::span<const std::uint8_t> file) { return file.size() == sizeof(TemplatesBin) && fnv1a(file) == kCdTemplates; }

bool isCdTemplates(const TemplatesBin& b) {
    return fnv1a({reinterpret_cast<const std::uint8_t*>(&b), sizeof b}) == kCdTemplates;
}

void applyTemplates(Templates& t) {
    TemplatesBin& b = t.bin;
#define D2K_RULES106_TEMPLATES
#include "formats/rules106_table.inc"
#undef D2K_RULES106_TEMPLATES
    recomputeDerived(t);
}

void applyTechPos(TechPos& t) {
    struct Slot {
        int level, slot;
        std::int8_t group[3];
        std::int8_t dx, dy;
    };
    static constexpr Slot kSlots[] = {
#define D2K_RULES106_TECHPOS
#include "formats/rules106_table.inc"
#undef D2K_RULES106_TECHPOS
    };
    for (const Slot& s : kSlots) {
        TechPosEntry& e = t.entries[std::size_t(s.level)][std::size_t(s.slot)];
        e.unitGroup = {s.group[0], s.group[1], s.group[2]};
        e.dx = s.dx;
        e.dy = s.dy;
    }
}

void applyTileData(TileData& t) {
    struct Entry {
        int i;
        std::uint16_t index;
        std::uint8_t side, type;
    };
    static constexpr Entry kEntries[] = {
#define D2K_RULES106_TILEDATA
#include "formats/rules106_table.inc"
#undef D2K_RULES106_TILEDATA
    };
    for (const Entry& e : kEntries) {
        TileDataEntry& d = t[std::size_t(e.i)];
        d.index = e.index;
        d.side = e.side;
        d.type = static_cast<SpecialType>(e.type);
    }
}

std::vector<std::uint8_t> spawnMisFromPrac(std::span<const std::uint8_t> prac) {
    if (fnv1a(prac) != kPracMis) return {};
    struct Byte {
        std::uint32_t offset;
        std::uint8_t value;
    };
    static constexpr Byte kBytes[] = {
#define D2K_RULES106_SPAWNMIS
#include "formats/rules106_table.inc"
#undef D2K_RULES106_SPAWNMIS
    };
    std::vector<std::uint8_t> out(prac.begin(), prac.end());
    for (const Byte& b : kBytes)
        if (b.offset < out.size()) out[b.offset] = b.value;
    return fnv1a(out) == kSpawnMis ? out : std::vector<std::uint8_t>{};
}

std::vector<std::uint8_t> templatesBytes(const Templates& t) {
    const auto* p = reinterpret_cast<const std::uint8_t*>(&t.bin);
    return {p, p + sizeof t.bin};
}

std::vector<std::uint8_t> techPosBytes(const TechPos& t) {
    std::vector<std::uint8_t> out;
    out.reserve(500);
    for (const auto& level : t.entries)
        for (const TechPosEntry& e : level) {
            for (std::int8_t g : e.unitGroup) out.push_back(static_cast<std::uint8_t>(g));
            out.push_back(static_cast<std::uint8_t>(e.dx));
            out.push_back(static_cast<std::uint8_t>(e.dy));
        }
    return out;
}

std::vector<std::uint8_t> tileDataBytes(const TileData& t) {
    std::vector<std::uint8_t> out;
    out.reserve(kTileDataEntries * 4);
    for (const TileDataEntry& e : t) {
        out.push_back(static_cast<std::uint8_t>(e.index & 0xFF));
        out.push_back(static_cast<std::uint8_t>(e.index >> 8));
        out.push_back(e.side);
        out.push_back(static_cast<std::uint8_t>(e.type));
    }
    return out;
}

}  // namespace d2k::formats::rules106
