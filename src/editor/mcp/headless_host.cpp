#include "editor/mcp/headless_host.hpp"
#include "formats/mod_layer.hpp"

#include "formats/ini_doc.hpp"
#include "formats/io.hpp"
#include "formats/mis_image.hpp"
#include "formats/mission_ini.hpp"
#include "formats/tileatr.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <random>
#include <set>

namespace fs = std::filesystem;

namespace d2k::editor::mcp {

namespace {
const char* const kTilesets[][2] = {{"BLOXBGBS", "TILEATR3"}, {"BLOXBASE", "TILEATR2"}, {"BLOXBAT", "TILEATR6"}, {"BLOXICE", "TILEATR5"},
                                    {"BLOXTREE", "TILEATR1"}, {"BLOXWAST", "TILEATR4"}, {"BLOXXMAS", "TILEATR7"}};
std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string randomId() {
    std::random_device rd;
    static const char* const h = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; ++i) s.push_back(h[rd() & 15]);
    return s;
}
}  // namespace

std::string attributeTableOf(const std::string& tileset) {
    const std::string t = upper(tileset);
    for (const auto& p : kTilesets)
        if (t == p[0]) return p[1];
    return {};
}

std::vector<std::string> tilesetsIn(const std::string& dataDir) {
    std::vector<std::string> out;
    for (const auto& t : kTilesets) {
        const bool have = !dataDir.empty() && (!formats::findGameFile(dataDir, std::string(t[0]) + ".R16").empty() ||
                                               (std::string(t[0]) == "BLOXXMAS" && !formats::findGameFile(dataDir, "BLOXXMAS.R8").empty()));
        if (have) out.push_back(std::string(t[0]) + ":" + t[1]);
    }
    return out;
}

HeadlessHost::HeadlessHost(std::string dataDir, std::string userMaps, int maxSide)
    : dataDir_(std::move(dataDir)), gate_(std::move(userMaps)), maxSide_(maxSide) {
    if (gate_.enabled()) {
        std::error_code ec;
        fs::create_directories(gate_.root(), ec);
        repairPackages(gate_);
    }
}

HeadlessHost::~HeadlessHost() {
    // The generator's background job reads attributes_, which is destroyed before core_ (the backend's owner).
    if (mapgen_) mapgen_->stop();
}

void HeadlessHost::setTestServices(const TilesetKit* kit, const SpecialTable* specials, const formats::Templates* templates,
                                   const formats::TileAtr* attributes) {
    test_ = true;
    testKit_ = kit, testSpecials_ = specials, testTemplates_ = templates, testAtr_ = attributes;
}

const formats::TileAtr* HeadlessHost::attributesFor(const std::string& tilesetFile) {
    if (test_) return testAtr_;
    const std::string ts = upper(tilesetFile);
    if (auto it = attributes_.find(ts); it != attributes_.end()) return &it->second;
    const std::string atr = attributeTableOf(ts);
    if (atr.empty()) return nullptr;
    const std::string path = formats::findOverlayFile("", dataDir_, "bin", atr + ".BIN");
    if (path.empty()) return nullptr;
    try {
        return &attributes_.emplace(ts, formats::loadTileAtr(path)).first->second;
    } catch (const std::exception&) {
        return nullptr;
    }
}

bool HeadlessHost::prepare(const std::string& tileset, const std::string& atrName, std::string& err) {
    if (test_) {
        installServices();
        return true;
    }
    if (dataDir_.empty()) {
        err = "No game data folder: OpenD2K needs the player's Dune 2000 data (start the game once, or pass --data DIR).";
        return false;
    }
    try {
        if (!baseLoaded_) {
            const std::string tp = formats::findOverlayFile("", dataDir_, "bin", "Templates.bin");
            const std::string td = formats::findOverlayFile("", dataDir_, "bin", "TILEDATA.BIN");
            if (tp.empty() || td.empty()) throw std::runtime_error("bin/Templates.bin or bin/TILEDATA.BIN not found in " + dataDir_);
            templates_ = formats::loadTemplates(tp);
            tileData_ = formats::loadTileData(td);
            if (const std::string p = formats::findOverlayFile("", dataDir_, "bin", "TECHPOS.BIN"); !p.empty()) {
                techPos_ = formats::loadTechPos(p);
                haveTechPos_ = true;
            }
            specials_ = SpecialTable::from(tileData_, &templates_);
            baseLoaded_ = true;
        }
        const std::string atrFile = atrName.empty() ? attributeTableOf(tileset.empty() ? "BLOXBGBS" : tileset) : upper(atrName);
        const std::string key = upper(tileset) + "|" + atrFile;
        if (key != kitFor_ || !kit_) {
            const std::string path = formats::findOverlayFile("", dataDir_, "bin", atrFile + ".BIN");
            if (path.empty()) throw std::runtime_error(atrFile + ".BIN not found");
            const formats::TileAtr* a = &attributes_.insert_or_assign(upper(tileset) + "#doc", formats::loadTileAtr(path)).first->second;
            currentAtr_ = a;
            kit_ = std::make_unique<TilesetKit>(*a, 800);
            kitFor_ = key;
        }
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
    installServices();
    return true;
}

void HeadlessHost::installServices() {
    EditorServices s;
    if (test_) {
        s.kit = testKit_, s.specials = testSpecials_, s.templates = testTemplates_, s.attributes = testAtr_;
        s.tilesets = {"BLOXBGBS:TILEATR3"};
    } else {
        s.kit = kit_.get();
        s.specials = &specials_;
        s.templates = &templates_;
        s.techPos = haveTechPos_ ? &techPos_ : nullptr;
        s.attributes = currentAtr_;
        s.tilesets = tilesetsIn(dataDir_);
    }
    s.maxSide = maxSide_;
    core_.setServices(std::move(s));
    if (!mapgen_ && core_.services().specials) {
        auto b = std::make_unique<MapgenBackend>([this](const std::string& ts) { return attributesFor(ts); }, core_.services().specials, maxSide_);
        mapgen_ = b.get();
        core_.generator.setBackend(std::move(b));
    }
}

void HeadlessHost::finishGenerator() {
    if (mapgen_) mapgen_->finish();
}

bool HeadlessHost::originalStem(const std::string& stemIn) const {
    if (dataDir_.empty()) return false;
    const std::string stem = upper(stemIn);
    if (!formats::findGameFile(formats::dataSubdir(dataDir_, "maps"), stem + ".MAP").empty()) return true;
    if (!formats::findGameFile(formats::missionsDir(dataDir_), stem + ".MAP").empty()) return true;
    return false;
}

std::vector<MapEntry> HeadlessHost::listMaps() {
    std::vector<MapEntry> out;
    if (gate_.enabled())
        for (const PackageInfo& p : listPackages(gate_.root())) {
            MapEntry m;
            m.name = p.stem, m.title = p.name.empty() ? p.stem : p.name, m.source = "user map";
            m.width = p.width, m.height = p.height, m.players = p.players, m.mission = p.mission, m.playable = p.playable;
            out.push_back(std::move(m));
        }
    if (!dataDir_.empty()) {
        std::set<std::string> seen;
        for (const std::string& dir : {formats::dataSubdir(dataDir_, "maps"), formats::missionsDir(dataDir_)}) {
            std::vector<std::string> stems;
            formats::forEachGameEntry(dir, [&](const fs::directory_entry& f) {
                if (upper(f.path().extension().string()) == ".MAP") stems.push_back(upper(f.path().stem().string()));
            });
            std::sort(stems.begin(), stems.end());
            for (const std::string& s : stems) {
                if (!seen.insert(s).second) continue;
                MapEntry m;
                m.name = m.title = s;
                m.source = "original game data";
                m.original = true;
                m.mission = dir != formats::dataSubdir(dataDir_, "maps");
                out.push_back(std::move(m));
            }
        }
    }
    return out;
}

bool HeadlessHost::openUserMap(const std::string& name, std::string& err) {
    const std::string stem = upper(fs::path(name).stem().string());
    if (!validStem(stem)) {
        err = "Not a user map name: \"" + name + "\" (list_maps shows them).";
        return false;
    }
    if (originalStem(stem)) {
        err = "\"" + stem + "\" is original game data and cannot be opened here.";
        return false;
    }
    std::error_code ec;
    const fs::path dir = fs::path(gate_.root()) / stem;
    if (!gate_.enabled() || !fs::is_directory(dir, ec)) {
        err = "No user map \"" + stem + "\" (list_maps shows them).";
        return false;
    }
    try {
        const ClassicFiles f = readPackage(dir.string(), stem);
        const formats::MisImage mis(f.mis.empty() ? formats::MisImage::blank("BLOXBGBS", "TILEATR3").bytes() : f.mis);
        if (!prepare(mis.tileset(), mis.tileAttributes(), err)) return false;
        MapDocument doc = importClassic(f, *core_.services().specials);
        Provenance p;
        p.kind = Provenance::UserPackage;
        p.sourceStem = stem;
        p.sourceWhere = "usermaps";
        p.sourceHash = fnv1a64(f.map);
        doc.setProvenance(p);
        core_.setDocument(std::move(doc));
        core_.markSaved();
        stem_ = stem;
        return true;
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
}

bool HeadlessHost::newMap(int w, int h, const std::string& tilesetIn, bool mission, std::string& err) {
    const std::string ts = upper(tilesetIn.empty() ? std::string("BLOXBGBS") : tilesetIn);
    const std::string atr = attributeTableOf(ts);
    if (atr.empty()) {
        err = "Unknown tileset " + ts + " (BLOXBGBS, BLOXBASE, BLOXBAT, BLOXICE, BLOXTREE, BLOXWAST, BLOXXMAS).";
        return false;
    }
    if (!test_ && !dataDir_.empty()) {
        bool have = false;
        for (const std::string& t : tilesetsIn(dataDir_)) have |= t.rfind(ts + ":", 0) == 0;
        if (!have) {
            err = "The player's game has no tileset " + ts + ".";
            return false;
        }
    }
    if (!prepare(ts, atr, err)) return false;
    MapDocument d = MapDocument::blank(w, h, 48, ts, atr);
    Provenance p;
    p.kind = Provenance::New;
    d.setProvenance(p);
    if (mission) MapDocument::Writer{d}.setKind(MapKind::Mission);
    stem_.clear();
    core_.setDocument(std::move(d));
    return true;
}

bool HeadlessHost::save(const std::string& title, bool copy, std::string& stemOut, std::string& err) {
    MapDocument& d = core_.documentForTests();
    if (!gate_.enabled()) {
        err = "No user maps folder to save into.";
        return false;
    }
    const bool newPackage = copy || d.provenance().kind != Provenance::UserPackage || stem_.empty() || !title.empty();
    auto taken = [&](const std::string& s) {
        std::error_code ec;
        return fs::exists(fs::path(gate_.root()) / s, ec) || originalStem(s);
    };
    const std::string want = title.empty() ? (d.name().empty() ? std::string("MAP") : d.name()) : title;
    const std::string stem = newPackage ? uniqueStem(want, taken) : stem_;
    core_.revalidate(true);
    // The package keys, as one step (the same as the game's editor: platform/editor_screen.cpp save()).
    DocumentMeta meta = metaOf(d);
    meta.hadIni = true;
    if (newPackage && !title.empty()) meta.ini.set("Basic", "Name", title);
    if (meta.ini.get("Basic", "Name").empty()) meta.ini.set("Basic", "Name", stem);
    meta.ini.set("OpenD2K", "Kind", d.kind() == MapKind::Mission ? "Mission" : "Skirmish");
    if (d.kind() == MapKind::Skirmish && meta.ini.get("OpenD2K", "Players").empty())
        meta.ini.set("OpenD2K", "Players", std::to_string(std::max(2, d.players())));
    if (newPackage || meta.ini.get("OpenD2K", "Id").empty()) meta.ini.set("OpenD2K", "Id", randomId());
    meta.ini.set("OpenD2K", "Playable", core_.validation().playable() ? "Yes" : "No");
    if (meta.ini.text() != d.ini().text() || !d.hasIni()) core_.changeMeta("Save", std::move(meta));
    const ClassicFiles files = exportClassic(d, *core_.services().specials);
    if (!savePackage(gate_, "", stem, files, err)) return false;
    Provenance p = d.provenance();
    p.kind = Provenance::UserPackage;
    p.sourceStem = stem;
    p.sourceWhere = "usermaps";
    d.setProvenance(p);
    stem_ = stem;
    core_.markSaved();
    stemOut = stem;
    return true;
}

}  // namespace d2k::editor::mcp
