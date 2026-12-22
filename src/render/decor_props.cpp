#include "render/decor_props.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <tuple>

namespace d2k::render::decor {

namespace {

const Member kTable[] = {
#include "render/decor_table.inc"
};

std::string upperStem(std::string_view s) {
    std::string r;
    for (char c : s) {
        if (c == '.') break;
        r.push_back(char(std::toupper(static_cast<unsigned char>(c))));
    }
    // a path: the file name only
    if (const auto p = r.find_last_of("/\\"); p != std::string::npos) r.erase(0, p + 1);
    return r;
}

constexpr int kSand[] = {48, 49, 50, 51, 52, 68, 69, 70, 71, 72};
constexpr int kRock[] = {552, 553, 554, 555, 556, 572, 573, 574, 575, 576, 592, 593, 594, 595, 596};

}  // namespace

const std::vector<Member>& members() {
    static const std::vector<Member> all(std::begin(kTable), std::end(kTable));
    return all;
}

std::vector<int> membersOf(std::string_view tileset) {
    const std::string ts = upperStem(tileset);
    std::vector<int> out;
    const auto& m = members();
    for (int i = 0; i < int(m.size()); ++i)
        if (ts == m[std::size_t(i)].tileset) out.push_back(i);
    return out;
}

std::vector<std::string> propIds() {
    std::vector<std::string> out;
    for (const Member& m : members())
        if (std::find(out.begin(), out.end(), m.prop) == out.end()) out.emplace_back(m.prop);
    return out;
}

int cleanSandTile(int variant) { return kSand[unsigned(variant) % std::size(kSand)]; }
int cleanRockTile(int variant) { return kRock[unsigned(variant) % std::size(kRock)]; }

const Member& Instance::def() const { return members()[std::size_t(member)]; }

int Instance::matched() const {
    int n = 0;
    for (std::uint32_t c = cells; c; c &= c - 1) ++n;
    return n;
}

float Instance::centreX() const { return (float(x) + 0.5f * float(def().w)) * 32.0f; }
float Instance::centreY() const { return (float(y) + 0.5f * float(def().h)) * 32.0f; }
float Instance::yawRad() const { return float(def().yaw) * 3.14159265f / 180.0f; }
float Instance::scale() const { return def().scale; }

std::vector<Instance> detect(std::string_view tileset, int w, int h, const TileFn& tileAt) {
    std::vector<Instance> out;
    const std::vector<int> ms = membersOf(tileset);
    if (ms.empty() || w <= 0 || h <= 0) return out;
    // tile -> (member, cell index) for this tileset (a tile belongs to one member at most; the first wins)
    std::map<int, std::pair<int, int>> owner;
    for (int mi : ms) {
        const Member& m = members()[std::size_t(mi)];
        for (int k = 0; k < m.w * m.h; ++k)
            if (m.tiles[k] >= 0) owner.emplace(m.tiles[k], std::make_pair(mi, k));
    }
    // (member, anchor x, anchor y) -> instance index; cells in row-major order
    std::map<std::tuple<int, int, int>, int> at;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto it = owner.find(tileAt(x, y));
            if (it == owner.end()) continue;
            const auto [mi, k] = it->second;
            const Member& m = members()[std::size_t(mi)];
            const int ax = x - k % m.w, ay = y - k / m.w;
            auto [slot, fresh] = at.emplace(std::make_tuple(mi, ax, ay), int(out.size()));
            if (fresh) out.push_back(Instance{mi, ax, ay, 0});
            out[std::size_t(slot->second)].cells |= 1u << k;
        }
    return out;
}

void Layer::clear() {
    w_ = h_ = 0;
    all_.clear();
    active_.clear();
    remap_.clear();
    mask_.clear();
}

void Layer::build(std::string_view tileset, int w, int h, const TileFn& tileAt,
                  const std::function<bool(const std::string&)>& hasModel) {
    clear();
    w_ = w, h_ = h;
    all_ = detect(tileset, w, h, tileAt);
    mask_.assign(std::size_t(std::max(0, w * h)), 0);
    std::map<std::string, bool> known;
    auto has = [&](const char* id) {
        // Keep the map generator's paint groups and existing maps intact. The rubble
        // belongs to the cliff face and the low outpost spans both sand and rock.
        // Replacing either with a level pad cuts an obvious square in the terrain.
        if (std::string_view(id) == "wreck_in_rubble" || std::string_view(id) == "ruin_outpost") return false;
        auto [it, fresh] = known.emplace(id, true);
        if (fresh && hasModel) it->second = hasModel(id);
        return it->second;
    };
    // Every member of a prop that has a model is remapped (its tiles then never show their painted art), so every
    // cell holding such a tile must get its instance: detect() already gives one per voted block.
    for (int mi : membersOf(tileset)) {
        const Member& m = members()[std::size_t(mi)];
        if (!has(m.prop)) continue;
        for (int k = 0; k < m.w * m.h; ++k) {
            const int t = m.tiles[k];
            if (t < 0) continue;
            if (int(remap_.size()) <= t) remap_.resize(std::size_t(t) + 1, -1);
            remap_[std::size_t(t)] = m.ground[k] == 'r' ? cleanRockTile(t * 7 + k) : cleanSandTile(t * 7 + k);
        }
    }
    for (const Instance& in : all_) {
        if (!has(in.def().prop)) continue;
        active_.push_back(in);
        const Member& m = in.def();
        for (int k = 0; k < m.w * m.h; ++k) {
            if (!(in.cells >> k & 1u)) continue;
            const int cx = in.x + k % m.w, cy = in.y + k / m.w;
            if (cx >= 0 && cy >= 0 && cx < w && cy < h) mask_[std::size_t(cy) * w + cx] = 1;
        }
    }
}

std::vector<int> Layer::tileRemap(int tileCount) const {
    std::vector<int> r(std::size_t(std::max(0, tileCount)), -1);
    for (std::size_t i = 0; i < remap_.size() && i < r.size(); ++i)
        if (remap_[i] >= 0 && remap_[i] < tileCount) r[i] = remap_[i];
    return r;
}

bool Layer::propCell(int x, int y) const {
    if (x < 0 || y < 0 || x >= w_ || y >= h_ || mask_.empty()) return false;
    return mask_[std::size_t(y) * w_ + x] != 0;
}

bool Layer::standing(const Instance& in, const TileFn& tileAt) const {
    const Member& m = in.def();
    for (int k = 0; k < m.w * m.h; ++k) {
        if (!(in.cells >> k & 1u)) continue;
        const int cx = in.x + k % m.w, cy = in.y + k / m.w;
        if (cx >= 0 && cy >= 0 && cx < w_ && cy < h_ && tileAt(cx, cy) == m.tiles[k]) return true;
    }
    return false;
}

std::vector<TileWrite> tilesFor(int member, int x, int y, int mapW, int mapH) {
    std::vector<TileWrite> out;
    if (member < 0 || member >= int(members().size())) return out;
    const Member& m = members()[std::size_t(member)];
    for (int k = 0; k < m.w * m.h; ++k) {
        if (m.tiles[k] < 0) continue;
        const int cx = x + k % m.w, cy = y + k / m.w;
        if (cx >= 0 && cy >= 0 && cx < mapW && cy < mapH) out.push_back({cx, cy, m.tiles[k]});
    }
    return out;
}

int memberFor(std::string_view tileset, std::string_view prop) {
    for (int mi : membersOf(tileset))
        if (prop == members()[std::size_t(mi)].prop) return mi;
    return -1;
}

}  // namespace d2k::render::decor
