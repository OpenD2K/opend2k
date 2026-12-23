#pragma once
// Shared synthetic data for the codec and headless menu tests.
#include "editor/workshop.hpp"
#include "formats/map.hpp"
#include "formats/mis_image.hpp"

#include <cstdio>
#include <cstdlib>

namespace d2k::editor::fixture {
namespace ws = d2k::editor::workshop;
inline ClassicFiles sample(bool mission, int side = 20) {
    ClassicFiles f;
    formats::MapFile m;
    m.width = m.height = side;
    m.cells.resize(side * side, formats::MapCell{48, 0});
    // Two starts, each in the middle of 3 x 3 cells of plain rock.
    for (const int at : {5 * side + 4, (side - 6) * side + side - 6}) {
        for (int i = 0; i < 9; ++i) m.cells[std::size_t(at + (i / 3 - 1) * side + i % 3 - 1)].tile = 256;
        m.cells[std::size_t(at)].special = 23;
    }
    m.cells[25].special = 2;
    f.map = formats::writeMap(m);
    f.mis = formats::MisImage::blank("BLOXBGBS", "TILEATR3").bytes();
    f.ini = "[Basic]\nName=Crosswind\nSideId=2\nAuthor=Lin\nBriefing=Save_the outpost\n"
            "[Text]\n14=North!\n[OpenD2K]\nDescription=Two bases\nPlayers=2\nPlayable=Yes\nKind=";
    f.ini += mission ? "Mission\n" : "Skirmish\n";
    f.overlays[4] = "[Basic]\nName=Ветер\nBriefing=Спасите базу\n[Text]\n14=На север!\n";
    f.hasIni = true;
    return f;
}

inline ws::Package make(bool mission) {
    ws::Package pkg;
    std::string err;
    if (!ws::fromEditor(sample(mission), pkg, err)) {
        std::fprintf(stderr, "Fixture error: %s\n", err.c_str());
        std::exit(1);
    }
    return pkg;
}

}  // namespace d2k::editor::fixture
