#pragma once
// The two Options screens share the same ordering and conflict rules. Scanning is explicit.
// Keep the row positions stable on toggle so a second click hits the same mod.

#include "formats/mod_layer.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace d2k::platform {

struct ModOrder {
    struct Row {
        formats::ModInfo info;
        bool on = false;
        bool missing = false;
        std::map<int, int> conflicts;  // other row -> files whose effective owner is the earlier of the two
    };
    std::vector<Row> rows;

    void reset(std::vector<formats::ModInfo> mods, const std::vector<std::string>& selected) {
        rows.clear();
        std::set<std::string> seen;
        auto key = [](std::string s) {
            for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
            return s;
        };
        std::map<std::string, std::size_t> index;
        for (std::size_t i = 0; i < mods.size(); ++i) index.emplace(key(mods[i].folder), i);
        for (const auto& name : selected) {
            const auto id = key(name);
            if (!seen.insert(id).second) continue;
            if (const auto it = index.find(id); it != index.end()) {
                rows.push_back({std::move(mods[it->second]), true, false, {}});
            } else {
                // A disconnected drive should not lose its saved selection. Show an entry the player can remove.
                formats::ModInfo offline;
                offline.name = offline.folder = name;
                rows.push_back({std::move(offline), true, true, {}});
            }
        }
        for (auto& m : mods)
            if (!m.folder.empty() && seen.insert(key(m.folder)).second) rows.push_back({std::move(m), false, false, {}});
        recount();
    }

    std::vector<std::string> enabled() const {
        std::vector<std::string> out;
        for (const Row& row : rows) if (row.on) out.push_back(row.info.folder);
        return out;
    }

    bool move(int i, int direction) {
        if (i < 0 || i >= int(rows.size()) || (direction != 1 && direction != -1)) return false;
        const int to = i + direction;
        if (to < 0 || to >= int(rows.size())) return false;
        std::swap(rows[i], rows[to]);
        recount();
        return true;
    }

    bool toggle(int i) {
        if (i < 0 || i >= int(rows.size())) return false;
        auto& row = rows[i];
        if (!row.on && (row.missing || row.info.files.empty())) return false;
        row.on = !row.on;
        recount();
        return true;
    }

    void disableAll() {
        for (auto& row : rows) row.on = false;
        recount();
    }

private:
    // Count each losing file against the mod that actually supplies it. With three or more
    // replacements, a lower mod cannot override another file already claimed by a higher mod.
    void recount() {
        std::map<std::string_view, int> owners;
        for (int i = 0; i < int(rows.size()); ++i) {
            auto& row = rows[i];
            row.conflicts.clear();
            if (!row.on) continue;
            for (const auto& file : row.info.files) {
                const auto [it, first] = owners.emplace(file.first, i);
                if (first) continue;
                ++row.conflicts[it->second];
                ++rows[it->second].conflicts[i];
            }
        }
    }
};

}  // namespace d2k::platform
