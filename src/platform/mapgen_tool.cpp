#include "platform/mapgen_tool.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "formats/map.hpp"
#include "formats/tileatr.hpp"
#include "mapgen/mapgen.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>

namespace d2k::platform {

namespace {

bool loadAtr(const std::string& dataDir, mapgen::Tileset ts, formats::TileAtr& out) {
    if (dataDir.empty()) return false;
    const std::string p = formats::findGameFile(formats::dataSubdir(dataDir, "bin"), std::string(mapgen::tilesetAttributes(ts)) + ".BIN");
    if (p.empty()) return false;
    out = formats::loadTileAtr(p);
    return true;
}

void printReport(const mapgen::Report& r) {
    std::printf("map %dx%d rules=%s buildable=%d.%d%% blocked=%d.%d%% dunes=%d.%d%% spice=%d.%d%% thick=%d.%d%% of spice\n", r.width,
                r.height, r.ruleSet.c_str(), r.buildablePct10 / 10, r.buildablePct10 % 10, r.blockedPct10 / 10, r.blockedPct10 % 10,
                r.dunePct10 / 10, r.dunePct10 % 10, r.spicePct10 / 10, r.spicePct10 % 10, r.thickPct10 / 10, r.thickPct10 % 10);
    std::printf("landforms=%d cliff runs=%d (dropped %d) ridges=%d decorations=%d blooms=%d worm spots=%d flags=%d\n", r.landforms,
                r.cliffRuns, r.cliffRunsDropped, r.ridges, r.decorations, r.blooms, r.wormSpots, r.flags);
    std::printf("one land=%s pockets=%d cells, longest detour=%d%%, bad joins=%d, works in the original game=%s\n", r.oneLand ? "yes" : "NO",
                r.pocketCells, r.maxDetourPct, r.badJoins, r.worksInOriginal ? "yes" : "no");
    for (std::size_t i = 0; i < r.sites.size(); ++i) {
        const auto& s = r.sites[i];
        std::printf("  start %zu at %d,%d: flags %zu, buildable %d, 6x6 %s, spice 30/60 steps %d/%d, nearest spice %d, nearest start %d\n",
                    i + 1, s.x, s.y, s.flags.size(), s.buildable, s.block6 ? "yes" : "NO", s.spice30, s.spice60, s.nearestSpice,
                    s.toNearestSite);
    }
    for (const auto& s : r.repairs) std::printf("  repair: %s\n", s.c_str());
    for (const auto& s : r.notes) std::printf("  note: %s\n", s.c_str());
    for (const auto& s : r.problems) std::printf("  PROBLEM: %s\n", s.c_str());
    std::printf("hash %016llx\n", static_cast<unsigned long long>(r.hash));
}

bool writeFile(const std::string& path, const void* data, std::size_t n) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(data, 1, n, f) == n;
    return std::fclose(f) == 0 && ok;
}

}  // namespace

int runMapgenTool(const Options& o, const std::string& dataDir) {
    if (!o.mapgenCheck.empty()) {
        mapgen::Tileset ts = mapgen::Tileset::Bgbs;
        if (!o.tileset.empty()) mapgen::tilesetByName(o.tileset, ts);
        formats::TileAtr atr;
        if (!loadAtr(dataDir, ts, atr)) {
            std::fprintf(stderr, "--mapgen-check: no tile attributes (use --data DIR)\n");
            return 1;
        }
        const mapgen::Report r = mapgen::check(formats::loadMap(o.mapgenCheck), atr, ts);
        printReport(r);
        return r.problems.empty() ? 0 : 2;
    }
    if (o.mapgenBench) {
        const int sizes[] = {128, 255, 512, 1024};
        formats::TileAtr atr;
        if (!loadAtr(dataDir, mapgen::Tileset::Bgbs, atr)) {
            std::fprintf(stderr, "--mapgen-bench: no tile attributes (use --data DIR)\n");
            return 1;
        }
        for (int s : sizes) {
            if (o.tileMapW > 0 && s != o.tileMapW) continue;
            mapgen::Recipe r;
            r.width = r.height = std::uint16_t(s);
            r.options.players = std::uint8_t(s <= 128 ? 4 : 8);
            for (std::uint32_t seed = 1; seed <= 3; ++seed) {
                r.seed = seed;
                const auto t0 = std::chrono::steady_clock::now();
                const mapgen::GeneratedMap g = mapgen::generate(r, atr);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                std::printf("MAPGEN-BENCH size=%d seed=%u ms=%.1f hash=%016llx problems=%zu\n", s, seed, ms,
                            static_cast<unsigned long long>(g.report.hash), g.report.problems.size());
            }
        }
        return 0;
    }
    mapgen::Recipe r;
    std::string why;
    if (!mapgen::parseRecipe(o.generateMap, r, &why)) {
        std::fprintf(stderr, "--generate-map: %s\n", why.c_str());
        return 1;
    }
    formats::TileAtr atr;
    if (!loadAtr(dataDir, r.tileset, atr)) {
        std::fprintf(stderr, "--generate-map: no %s.BIN (use --data DIR)\n", mapgen::tilesetAttributes(r.tileset));
        return 1;
    }
    const auto t0 = std::chrono::steady_clock::now();
    mapgen::GeneratedMap g = mapgen::generate(r, atr);
    g.report.micros = int(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
    std::printf("recipe %s\ncode %s\ntime %.1f ms\n", mapgen::describeRecipe(g.recipe).c_str(), mapgen::mapCode(g.recipe).c_str(),
                g.report.micros / 1000.0);
    printReport(g.report);
    if (!o.tileMapOut.empty()) {
        const std::vector<std::uint8_t> bytes = formats::writeMap(g.map);
        const std::string ini = mapgen::sidecarIni(g);
        std::string iniPath = o.tileMapOut;
        const std::size_t dot = iniPath.find_last_of('.');
        iniPath = (dot != std::string::npos && dot > iniPath.find_last_of('/') + 1 ? iniPath.substr(0, dot) : iniPath) + ".ini";
        if (!writeFile(o.tileMapOut, bytes.data(), bytes.size()) || !writeFile(iniPath, ini.data(), ini.size())) {
            std::fprintf(stderr, "--generate-map: cannot write %s\n", o.tileMapOut.c_str());
            return 1;
        }
        std::printf("wrote %s and %s\n", o.tileMapOut.c_str(), iniPath.c_str());
    }
    return 0;
}

}  // namespace d2k::platform
