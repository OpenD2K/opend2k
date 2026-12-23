#include "platform/editor_screen.hpp"
#include "formats/mod_layer.hpp"
#include "platform/editor_symbols.hpp"
#include "platform/workshop_screen.hpp"
#include "platform/editor_link.hpp"
#include "platform/mcp_main.hpp"

#include "formats/content_manifest.hpp"
#include "formats/io.hpp"
#include "formats/mission_ini.hpp"
#include "formats/tileatr.hpp"
#include "game/map_policy.hpp"
#include "mapgen/mapgen.hpp"
#include "platform/catalog.hpp"
#include "editor/share_rule.hpp"
#include "platform/app_update.hpp"
#include "platform/data_dir.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "render/ui_skin.hpp"
#include "render/ui_text.hpp"

#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>

namespace fs = std::filesystem;

namespace d2k::platform {

namespace {

float flagRadius(const editor::RectF& view) { return std::clamp(std::round(view.h * .018f), 11.f, 28.f); }

// The original tilesets and their attribute tables (Mission__LoadObjectives; re/notes/map-and-spawn.md).
const char* const kTilesets[][2] = {{"BLOXBGBS", "TILEATR3"}, {"BLOXBASE", "TILEATR2"}, {"BLOXBAT", "TILEATR6"}, {"BLOXICE", "TILEATR5"},
                                    {"BLOXTREE", "TILEATR1"}, {"BLOXWAST", "TILEATR4"}, {"BLOXXMAS", "TILEATR7"}};
std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper((unsigned char)c));
    return s;
}
std::string randomId() {
    std::random_device rd;
    char buf[17];
    SDL_snprintf(buf, sizeof buf, "%08x%08x", rd(), rd());
    return buf;
}
editor::ClassicFiles readLoose(const std::string& mapPath, const std::string& misPath, const std::string& iniPath) {
    editor::ClassicFiles f;
    f.map = formats::readFile(mapPath);
    if (!misPath.empty()) f.mis = formats::readFile(misPath);
    if (!iniPath.empty()) {
        const auto b = formats::readFile(iniPath);
        f.ini.assign(b.begin(), b.end());
        f.hasIni = true;
    }
    return f;
}
}  // namespace

std::string userMapsDir(const std::string& cliDir, bool persist) {
    if (!cliDir.empty()) return cliDir;
    if (!persist) return {};
    const std::string p = prefPath();
    return p.empty() ? std::string() : p + "usermaps";
}

EditorScreen::EditorScreen(SDL_Renderer* r, Ui& ui, Settings& settings, std::string dataDir, std::string userMaps)
    : r_(r), ui_(ui), settings_(settings), dataDir_(std::move(dataDir)), gate_(std::move(userMaps)), view_(r, dataDir_, settings.enhanced()),
      chrome_(ui) {
    if (gate_.enabled()) {
        std::error_code ec;
        fs::create_directories(gate_.root(), ec);
        editor::repairPackages(gate_);
        // A recovery snapshot from a session that did not end cleanly.
        if (fs::is_directory(fs::path(gate_.root()) / ".recovery", ec) && !editor::listPackages((fs::path(gate_.root()) / ".recovery").string()).empty())
            core_.setRecoveryAvailable(true);
        loadStamps();
    }
    lastFrameNs_ = SDL_GetTicksNS();
    // The AI assistant live link (docs/editor-mcp.md): only in normal runs with a user maps folder, off by default.
    link_ = std::make_unique<EditorLink>(makeGameToolHost(*this, assistantLast_), editorLinkFile(), appVersion());
    link_->onPaired = [this] { core_.setMessage(render::tr("AI assistant connected.")); };
    core_.aiAssistantButton = gate_.enabled();
    if (gate_.enabled() && settings_.editorAiAssistant) {
        std::string err;
        if (!link_->setEnabled(true, err)) SDL_Log("Editor AI assistant link: %s", err.c_str());
    }
}

const formats::TileAtr* EditorScreen::attributesFor(const std::string& tilesetFile) {
    static const std::map<std::string, std::string> kAtr = {{"BLOXBGBS", "TILEATR3"}, {"BLOXBASE", "TILEATR2"}, {"BLOXBAT", "TILEATR6"},
                                                            {"BLOXICE", "TILEATR5"},  {"BLOXTREE", "TILEATR1"}, {"BLOXWAST", "TILEATR4"},
                                                            {"BLOXXMAS", "TILEATR7"}};
    const std::string ts = upper(tilesetFile);
    if (auto it = attributes_.find(ts); it != attributes_.end()) return &it->second;
    const auto a = kAtr.find(ts);
    if (a == kAtr.end()) return nullptr;
    const std::string path = formats::findOverlayFile("", dataDir_, "bin", a->second + ".BIN");
    if (path.empty()) return nullptr;
    try {
        return &attributes_.emplace(ts, formats::loadTileAtr(path)).first->second;
    } catch (const std::exception&) {
        return nullptr;
    }
}

void EditorScreen::loadStamps() {
    std::vector<editor::Clip> stamps;
    std::error_code ec;
    const fs::path dir = fs::path(gate_.root()) / ".stamps";
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file() && e.path().extension() == ".d2kstamp") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& f : files)
        if (auto c = editor::decodeStamp(formats::readFile(f.string()))) stamps.push_back(std::move(*c));
    core_.setStamps(std::move(stamps));
}

void EditorScreen::writeStamps() {
    if (!gate_.enabled()) return;
    std::string err;
    gate_.removeTree(".stamps", err);
    int n = 0;
    for (const editor::Clip& c : core_.stamps()) {
        char name[32];
        SDL_snprintf(name, sizeof name, ".stamps/%03d.d2kstamp", ++n);
        if (!gate_.write(name, editor::encodeStamp(c), err)) core_.setMessage(err);
    }
}

EditorScreen::~EditorScreen() {
    // The generator's background job reads attributes_, which is destroyed before core_ (the backend's owner).
    if (mapgen_) mapgen_->stop();
}

bool EditorScreen::stemTaken(const std::string& stem) const {
    std::error_code ec;
    if (gate_.enabled() && fs::exists(fs::path(gate_.root()) / stem, ec)) return true;
    if (!formats::findGameFile(formats::dataSubdir(dataDir_, "maps"), stem + ".MAP").empty()) return true;
    if (!formats::findGameFile(formats::missionsDir(dataDir_), stem + ".MAP").empty()) return true;
    for (const std::string& d : builtinMissionDirs())
        if (!formats::findGameFile(d, stem + ".ini").empty()) return true;
    return false;
}

bool EditorScreen::prepareView(std::string& err) {
    const editor::MapDocument& d = core_.document();
    if (!view_.prepare(d.tileset(), d.tileAttributes(), err)) return false;
    editor::EditorServices s;
    s.kit = &view_.kit();
    s.specials = &view_.specials();
    s.templates = &view_.templates();
    s.techPos = view_.data()->haveTechPos ? &view_.data()->techPos : nullptr;
    for (const auto& t : kTilesets) {
        const bool have = !formats::findGameFile(dataDir_, std::string(t[0]) + ".R16").empty() ||
                          (std::string(t[0]) == "BLOXXMAS" && !formats::findGameFile(dataDir_, "BLOXXMAS.R8").empty());
        if (have) s.tilesets.push_back(std::string(t[0]) + ":" + t[1]);
    }
    s.translate = [](const char* k) { return std::string(render::tr(k)); };  // the Mission tab's sentences
    // Up to 128 the original files; larger maps (owner 2026-12-19) are saved as an oversize .MAP in the same package (the
    // form the generator and `--map-file` play, docs/large-maps.md) until the OpenD2K map file replaces it. The device's
    // limit applies (phones and TVs: 1024).
    s.maxSide = std::min(game::kFlatMapMax, game::playableMaxAt(game::MapLimits{}, game::kEnabledMapMax));
    s.attributes = view_.data() ? &view_.data()->tileAtr : nullptr;
    core_.setServices(std::move(s));
    if (!mapgen_) {
        auto b = std::make_unique<editor::MapgenBackend>([this](const std::string& ts) { return attributesFor(ts); }, &view_.specials(),
                                                         core_.services().maxSide);
        mapgen_ = b.get();
        core_.generator.setBackend(std::move(b));
    }
    clipPictures_.clear();
    viewDirty_ = true;
    return true;
}

bool EditorScreen::openFiles(const editor::ClassicFiles& f, editor::Provenance prov, const std::string& tileset, const std::string& atr,
                             std::string& err) {
    editor::MapDocument doc;
    try {
        // The specials need the game data of the tileset: load it first with the names, then import.
        editor::ClassicFiles files = f;
        if (files.mis.empty()) files.mis = formats::MisImage::blank(tileset, atr).bytes();
        const formats::MisImage mis(files.mis);
        // The view may load another tileset's data: the core must not keep pointers into the old one (a document set
        // before prepareView() would be checked with a freed kit).
        core_.setServices({});
        if (!view_.prepare(mis.tileset(), mis.tileAttributes(), err)) return false;
        doc = editor::importClassic(files, view_.specials());
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
    prov.sourceHash = editor::fnv1a64(f.map);
    doc.setProvenance(std::move(prov));
    core_.setDocument(std::move(doc));
    if (!prepareView(err)) return false;
    core_.setDocument(core_.document());  // revalidate with the services
    core_.markSaved();
    cam_ = {};
    fitPending_ = true;
    cam_.zoom = settings_.enhanced() ? 1.0f : 1.0f;
    core_.setWhere(titleWhere());
    return true;
}

std::string EditorScreen::titleWhere() const {
    const editor::Provenance& p = core_.document().provenance();
    switch (p.kind) {
    case editor::Provenance::UserPackage: return render::trf("User maps / %s", stem_.c_str());
    case editor::Provenance::New: return render::tr("New map (not saved yet)");
    case editor::Provenance::Generated: return render::tr("Generated map (not saved yet)");
    default: return render::trf("%s %s (save a copy)", render::tr(p.sourceWhere.c_str()), p.sourceStem.c_str());
    }
}

bool EditorScreen::open(const std::string& nameIn, std::string& err) {
    fake_ = false;
    stem_.clear();
    std::string name = nameIn;
    if (name.empty()) {
        editor::MapDocument d = editor::MapDocument::blank(64, 64, 48, "BLOXBGBS", "TILEATR3");
        editor::Provenance p;
        p.kind = editor::Provenance::New;
        d.setProvenance(p);
        core_.setDocument(std::move(d));
        if (!prepareView(err)) return false;
        core_.setDocument(core_.document());
        core_.setWhere(titleWhere());
        cam_ = {};
    fitPending_ = true;
        return true;
    }
    const std::string stem = upper(fs::path(name).stem().string());
    // A user package first (it is the player's own), then the data folder.
    std::error_code ec;
    if (gate_.enabled() && fs::is_directory(fs::path(gate_.root()) / stem, ec)) {
        try {
            const editor::ClassicFiles f = editor::readPackage((fs::path(gate_.root()) / stem).string(), stem);
            editor::Provenance p;
            p.kind = editor::Provenance::UserPackage;
            p.sourceStem = stem;
            p.sourceWhere = "usermaps";
            stem_ = stem;
            return openFiles(f, p, "BLOXBGBS", "TILEATR3", err);
        } catch (const std::exception& e) {
            err = e.what();
            return false;
        }
    }
    const std::string maps = formats::dataSubdir(dataDir_, "maps"), missions = formats::missionsDir(dataDir_);
    editor::Provenance p;
    p.kind = editor::Provenance::Copy;
    p.sourceStem = stem;
    try {
        if (const std::string m = formats::findGameFile(maps, stem + ".MAP"); !m.empty()) {
            p.sourceWhere = "Skirmish map";
            std::string ts, atr;
            stockMapTileset(stem, ts, atr);
            return openFiles(readLoose(m, {}, {}), p, ts, atr, err);
        }
        if (const std::string m = formats::findGameFile(missions, stem + ".MAP"); !m.empty()) {
            p.sourceWhere = formats::originalCampaignHouse(stem) >= 0 ? "Campaign mission" : "Community mission";
            std::string mis = formats::findGameFile(missions, "_" + stem + ".MIS");
            if (mis.empty()) mis = formats::findGameFile(missions, stem + ".MIS");
            if (mis.empty()) mis = formats::findGameFile(maps, "_" + stem + ".MIS");
            const std::string ini = formats::findGameFile(missions, stem + ".ini");
            if (!ini.empty()) {
                const formats::MissionIni mi = formats::loadMissionIni(ini);
                if (!mi.modsFolder.empty() || !mi.textUib.empty() || !mi.coloursFile.empty() || !mi.playersFile.empty()) {
                    p.viewOnly = true;
                    p.viewOnlyReason = "This mission needs files beyond its map, mission and .ini (a mods folder or a text table): it can be "
                                       "looked at, not copied, in this version.";
                }
            }
            return openFiles(readLoose(m, mis, ini), p, "BLOXBGBS", "TILEATR3", err);
        }
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
    err = "map " + stem + " not found";
    return false;
}

void EditorScreen::showFake(const std::string& name) {
    fake_ = true;
    fakeModel_ = editor::fakeModel(name);
}

namespace {
std::string sizeOf(const std::string& mapPath) {
    // The header only (u16 width, u16 height).
    const std::vector<std::uint8_t> b = formats::readFile(mapPath);
    if (b.size() < 4) return {};
    return std::to_string(b[0] | b[1] << 8) + " x " + std::to_string(b[2] | b[3] << 8);
}
std::string lowerAscii(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

void EditorScreen::listBrowser() {
    browser_.clear();
    std::vector<editor::BrowserRow> rows;
    auto add = [&](BrowserEntry e) {
        if (e.detail.empty() && !e.map.empty()) e.detail = sizeOf(e.map);
        e.search = lowerAscii(e.stem + " " + e.search);
        rows.push_back({e.label, e.detail, e.group, e.viewOnly, e.search});
        browser_.push_back(std::move(e));
    };
    // 0: the player's own maps (drafts too: they are the player's work).
    if (gate_.enabled())
        for (const editor::PackageInfo& p : editor::listPackages(gate_.root())) {
            BrowserEntry e;
            e.label = (p.name.empty() ? p.stem : p.name) + (p.playable ? "" : std::string("  [") + render::tr("draft") + "]");
            e.detail = std::to_string(p.width) + " x " + std::to_string(p.height);
            e.dir = p.dir, e.stem = p.stem, e.group = 0, e.package = true, e.map = p.mapFile, e.where = "User maps";
            add(std::move(e));
        }
    const Catalog cat = Catalog::load(dataDir_);
    const std::string maps = formats::dataSubdir(dataDir_, "maps"), missions = formats::missionsDir(dataDir_);
    auto missionEntry = [&](const MissionInfo& m, int group, const std::string& where, const std::string& label) {
        BrowserEntry e;
        e.stem = upper(m.stem.empty() ? fs::path(m.map).stem().string() : m.stem);
        e.label = label;
        e.group = group;
        e.where = where;
        e.search = lowerAscii(m.name + " " + m.author);
        if (!m.builtin.empty()) {
            const formats::MissionFiles f = formats::findBuiltinMission(dataDir_, builtinMissionDirs(), e.stem);
            e.map = f.map, e.mis = f.mis, e.ini = f.ini;
        } else {
            e.map = formats::findGameFile(missions, e.stem + ".MAP");
            e.mis = formats::findGameFile(missions, "_" + e.stem + ".MIS");
            if (e.mis.empty()) e.mis = formats::findGameFile(missions, e.stem + ".MIS");
            e.ini = formats::findGameFile(missions, e.stem + ".ini");
        }
        if (e.map.empty()) return;
        if (!m.modsFolder.empty() || !e.ini.empty()) {
            const formats::MissionIni mi = formats::loadMissionIni(e.ini);
            if (!mi.modsFolder.empty() || !mi.textUib.empty() || !mi.coloursFile.empty() || !mi.playersFile.empty()) {
                e.viewOnly = true;
                e.reason = "This mission needs files beyond its map, mission and .ini (a mods folder or a text table): it can be "
                           "looked at, not copied, in this version.";
            }
        }
        add(std::move(e));
    };
    // 1: skirmish / multiplayer maps (the MultiplayerMaps.ini order, then any other .MAP in maps/).
    std::set<std::string> listed;
    for (const SkirmishMap& m : cat.skirmish) {
        BrowserEntry e;
        e.stem = upper(m.stem);
        e.label = m.name.empty() ? m.stem : m.name + "  (" + m.stem + ")";
        e.map = formats::findGameFile(maps, m.file.empty() ? m.stem + ".MAP" : m.file);
        e.group = 1, e.where = "Skirmish map";
        if (e.map.empty()) continue;
        listed.insert(e.stem);
        add(std::move(e));
    }
    {
        std::vector<std::string> extra;
        formats::forEachGameEntry(maps, [&](const fs::directory_entry& f) {
            if (upper(f.path().extension().string()) == ".MAP" && !listed.count(upper(f.path().stem().string())))
                extra.push_back(f.path().string());
        });
        std::sort(extra.begin(), extra.end());
        for (const std::string& f : extra) {
            BrowserEntry e;
            e.stem = upper(fs::path(f).stem().string());
            e.label = fs::path(f).stem().string();
            e.map = f, e.group = 1, e.where = "Skirmish map";
            add(std::move(e));
        }
    }
    // 2-4: the original campaigns, per house in mission order.
    for (int h = 0; h < 3; ++h)
        for (const MissionInfo& m : cat.campaign[h])
            missionEntry(m, 2 + h, "Campaign mission",
                         (m.shortName.empty() ? m.name : m.shortName) + "  (" + fs::path(m.map).stem().string() + ")");
    // 5: community campaigns (and OpenD2K's own, 7), step by step; 6: the other community missions.
    std::set<std::size_t> inCampaign;
    for (const formats::CommunityCampaign& cc : cat.community)
        for (const formats::CommunityStep& st : cc.steps)
            for (int idx : st.missions) {
                if (idx < 0 || std::size_t(idx) >= cat.custom.size()) continue;
                inCampaign.insert(std::size_t(idx));
                const MissionInfo& m = cat.custom[std::size_t(idx)];
                const bool ours = !cc.builtin.empty();
                missionEntry(m, ours ? 7 : 5, ours ? "OpenD2K mission" : "Community mission",
                             cc.name + ": " + (st.label.empty() ? m.name : st.label) + (st.missions.size() > 1 ? "  (" + m.stem + ")" : std::string()));
            }
    for (std::size_t i = 0; i < cat.custom.size(); ++i) {
        if (inCampaign.count(i)) continue;
        const MissionInfo& m = cat.custom[i];
        missionEntry(m, m.builtin.empty() ? 6 : 7, m.builtin.empty() ? "Community mission" : "OpenD2K mission",
                     (m.name.empty() ? m.stem : m.name) + "  (" + m.stem + ")");
    }
    core_.setBrowser(std::move(rows));
}

bool EditorScreen::openEntry(const BrowserEntry& e, std::string& err) {
    if (e.package) return open(e.stem, err);
    fake_ = false;
    stem_.clear();
    editor::Provenance p;
    p.kind = editor::Provenance::Copy;
    p.sourceStem = e.stem;
    p.sourceWhere = e.where;
    p.viewOnly = e.viewOnly;
    p.viewOnlyReason = e.reason;
    try {
        std::string ts = "BLOXBGBS", atr = "TILEATR3";
        if (e.mis.empty()) stockMapTileset(e.stem, ts, atr);
        return openFiles(readLoose(e.map, e.mis, e.ini), p, ts, atr, err);
    } catch (const std::exception& ex) {
        err = ex.what();
        return false;
    }
}

bool EditorScreen::openRow(int row, std::string& err) {
    if (row < 0 || row >= int(browser_.size())) return false;
    return openEntry(browser_[std::size_t(row)], err);
}

editor::ShareInfo EditorScreen::measureShare() const {
    editor::ShareInfo si;
    const editor::MapDocument& d = core_.document();
    si.saved = d.provenance().kind == editor::Provenance::UserPackage && !stem_.empty() && !core_.model().modified;
    si.stem = stem_;
    si.draft = !core_.validation().playable();
    si.neededPercent = 100 - editor::kNearCopyUnchangedPercent;
    std::string original;
    const editor::CopyCheck cc = editor::checkAgainstOriginals(editor::exportMapFile(d, view_.specials()), dataDir_, &original);
    if (cc.sameSize) {
        si.original = original;
        si.changedPercent = cc.changedPercent;
        si.nearCopy = cc.refused;
    }
    if (si.shareable()) {
        editor::workshop::Package p;
        editor::workshop::Place place;
        std::string err;
        if (!editor::workshop::fromEditor(editor::exportClassic(d, view_.specials()), p, err, &place))
            si.workshopProblem = placedMessage(err, place, p);
    }
    return si;
}

bool EditorScreen::exportTo(const std::string& dir, std::string& outDir, std::string& err) {
    const editor::ShareInfo si = measureShare();
    if (!si.shareable()) {
        err = render::tr("This map cannot be shared yet.");
        return false;
    }
    return editor::exportPackage((fs::path(gate_.root()) / stem_).string(), stem_, dir, outDir, err);
}

bool EditorScreen::save(bool copy, const std::string& title, std::string& err) {
    editor::MapDocument& d = core_.documentForTests();
    if (!gate_.enabled()) {
        err = render::tr("This run cannot save (no user maps folder).");
        return false;
    }
    if (d.provenance().viewOnly) {
        err = render::tr(d.provenance().viewOnlyReason.c_str());
        return false;
    }
    const bool newPackage = copy || d.provenance().kind != editor::Provenance::UserPackage || stem_.empty();
    const std::string stem = newPackage ? editor::uniqueStem(title.empty() ? std::string("MAP") : title, [&](const std::string& s) { return stemTaken(s); })
                                        : stem_;
    core_.revalidate(true);
    // The [Basic] / [OpenD2K] keys of the package (spec 6.9), as one Meta step.
    editor::DocumentMeta meta = editor::metaOf(d);
    meta.hadIni = true;
    if (newPackage && !title.empty()) meta.ini.set("Basic", "Name", title);
    if (meta.ini.get("Basic", "Name").empty()) meta.ini.set("Basic", "Name", stem);
    meta.ini.set("OpenD2K", "Kind", d.kind() == editor::MapKind::Mission ? "Mission" : "Skirmish");
    if (d.kind() == editor::MapKind::Skirmish && meta.ini.get("OpenD2K", "Players").empty())
        meta.ini.set("OpenD2K", "Players", std::to_string(std::max(2, d.players())));
    if (newPackage || meta.ini.get("OpenD2K", "Id").empty()) meta.ini.set("OpenD2K", "Id", randomId());
    if (newPackage && d.provenance().kind == editor::Provenance::Copy) meta.ini.set("OpenD2K", "BasedOn", d.provenance().sourceStem);
    meta.ini.set("OpenD2K", "Playable", core_.validation().playable() ? "Yes" : "No");
    meta.ini.set("OpenD2K", "AppVersion", appVersion());
    if (meta.ini.text() != d.ini().text() || !d.hasIni()) {
        core_.history().run(d, std::make_unique<editor::MetaCommand>("Save", editor::metaOf(d), std::move(meta)));
    }
    std::vector<std::string> notes;
    const editor::ClassicFiles files = editor::exportClassic(d, view_.specials(), &notes);
    if (!editor::savePackage(gate_, "", stem, files, err)) return false;
    // Recovery snapshots end with a clean save.
    std::string e2;
    gate_.removeTree(".recovery", e2);
    editor::Provenance p = d.provenance();
    p.kind = editor::Provenance::UserPackage;
    p.sourceStem = stem;
    p.sourceWhere = "usermaps";
    d.setProvenance(p);
    stem_ = stem;
    core_.markSaved();
    core_.setWhere(titleWhere());
    core_.setMessage(core_.validation().playable() ? render::trf("Saved as %s", stem.c_str())
                                                   : render::trf("Saved as %s (a draft: it has errors)", stem.c_str()));
    return true;
}

bool EditorScreen::writeTest(std::string& err) {
    const editor::MapDocument& d = core_.document();
    if (!gate_.enabled()) {
        err = render::tr("This run cannot save (no user maps folder).");
        return false;
    }
    const std::string stem = stem_.empty() ? std::string("EDITOR_TEST") : stem_;
    // The recovery snapshot first (a Test game that crashes leaves the document safe).
    editor::ClassicFiles files = editor::exportClassic(d, view_.specials());
    std::string e2;
    gate_.removeTree(".recovery", e2);
    editor::savePackage(gate_, ".recovery", stem, files, e2);
    formats::IniDoc ini(files.ini);
    ini.set("OpenD2K", "Kind", d.kind() == editor::MapKind::Mission ? "Mission" : "Skirmish");
    if (d.kind() == editor::MapKind::Mission && ini.get("Basic", "SideId").empty()) ini.set("Basic", "SideId", "0");
    files.ini = ini.text();
    files.hasIni = true;
    gate_.removeTree(".test", e2);
    if (!editor::savePackage(gate_, ".test", stem, files, err)) return false;
    GameStart s;
    s.map = stem + ".MAP";
    s.contentOverlay = (fs::path(gate_.root()) / ".test" / stem).string();
    s.editorTest = true;
    s.title = render::trf("Test: %s", d.name().empty() ? stem.c_str() : d.name().c_str());
    const auto& o = core_.testOptions;
    if (d.kind() == editor::MapKind::Skirmish) {
        s.skirmish = true;
        s.sk.playerHouse = o.house;
        s.sk.aiPlayers = std::clamp(o.computers, 0, 7);
        s.sk.techLevel = o.tech;
        s.sk.startingCredits = std::uint32_t(o.credits);
        s.modernAiRule = o.modernAi ? 1 : 0;
    } else {
        s.playAsSide = o.missionSide;
        s.sk.difficulty = o.difficulty;
        s.campaignHouse = -1;
    }
    testStart_ = s;
    return true;
}

bool EditorScreen::requestTest() {
    core_.revalidate(true);
    if (core_.validation().errors > 0) return false;
    std::string err;
    if (!writeTest(err)) {
        core_.showError(err);
        return false;
    }
    result_ = Result::StartTest;
    return true;
}

void EditorScreen::resumeAfterTest(const std::string& how) {
    std::string err;
    if (!prepareView(err)) core_.showError(err);
    viewDirty_ = true;
    core_.setMessage(how);
    result_ = Result::None;
}

bool EditorScreen::newDocument(int w, int h, const std::string& tileset, bool mission, std::string& err) {
    const std::string ts = tileset.substr(0, tileset.find(':'));
    std::string atr = tileset.find(':') != std::string::npos ? tileset.substr(tileset.find(':') + 1) : std::string();
    if (atr.empty())
        for (const std::string& t : core_.services().tilesets)
            if (t.rfind(upper(ts) + ":", 0) == 0) atr = t.substr(t.find(':') + 1);
    if (atr.empty()) {
        err = "Unknown tileset " + ts;
        return false;
    }
    editor::MapDocument d = editor::MapDocument::blank(w, h, 48, upper(ts), atr);
    editor::Provenance p;
    p.kind = editor::Provenance::New;
    d.setProvenance(p);
    if (mission) editor::MapDocument::Writer{d}.setKind(editor::MapKind::Mission);
    stem_.clear();
    core_.setDocument(std::move(d));
    const bool ok = prepareView(err);
    // Plain sand of the tileset's own kit (tile 48 is the first sand variant of every original tileset).
    core_.setDocument(core_.document());
    core_.setWhere(titleWhere());
    cam_ = {};
    fitPending_ = true;
    return ok;
}

std::vector<editor::mcp::MapEntry> EditorScreen::mapsForAssistant() {
    listBrowser();
    std::vector<editor::mcp::MapEntry> out;
    for (const BrowserEntry& e : browser_) {
        editor::mcp::MapEntry m;
        m.name = e.stem;
        m.title = e.label;
        m.original = !e.package;  // only the player's own user maps go to an assistant (owner 2026-12-19)
        m.source = e.package ? "user map" : e.group >= 5 ? "community / OpenD2K content" : "original game data";
        m.mission = e.group >= 2 || e.where == "Campaign mission";
        if (e.package)
            for (const editor::PackageInfo& pk : editor::listPackages(gate_.root()))
                if (pk.stem == e.stem) m.width = pk.width, m.height = pk.height, m.players = pk.players, m.mission = pk.mission, m.playable = pk.playable;
        out.push_back(std::move(m));
    }
    return out;
}

bool EditorScreen::openUserMapForAssistant(const std::string& stemIn, std::string& err) {
    const std::string stem = upper(fs::path(stemIn).stem().string());
    std::error_code ec;
    if (!editor::validStem(stem) || !gate_.enabled() || !fs::is_directory(fs::path(gate_.root()) / stem, ec)) {
        err = "No user map \"" + stemIn + "\" (list_maps shows them).";
        return false;
    }
    return open(stem, err);
}

void EditorScreen::handleRequests() {
    const editor::EditorRequest q = core_.takeRequest();
    std::string err;
    switch (q.kind) {
    case editor::EditorRequest::None: return;
    case editor::EditorRequest::New:
        if (!newDocument(q.width, q.height, q.tileset, q.mission, err)) core_.showError(err);
        break;
    case editor::EditorRequest::AiAssistant:
        aiDialog_ = true;
        aiError_.clear();
        break;
    case editor::EditorRequest::Open:
        listBrowser();
        core_.openDialog(editor::Dialog::Browser);
        break;
    case editor::EditorRequest::OpenRow:
        if (!openRow(q.row, err)) core_.showError(render::trf("Could not open the map: %s", err.c_str()));
        break;
    case editor::EditorRequest::Save:
        if (!save(false, {}, err)) core_.showError(err);
        break;
    case editor::EditorRequest::SaveCopy:
        if (!save(true, q.title, err)) core_.showError(err);
        break;
    case editor::EditorRequest::Test:
        if (!writeTest(err)) core_.showError(err);
        else result_ = Result::StartTest;
        break;
    case editor::EditorRequest::Close: result_ = Result::Close; break;
    case editor::EditorRequest::Recover: {
        const auto list = editor::listPackages((fs::path(gate_.root()) / ".recovery").string());
        if (!list.empty()) {
            try {
                editor::Provenance p;
                p.kind = editor::Provenance::New;
                openFiles(editor::readPackage(list[0].dir, list[0].stem), p, "BLOXBGBS", "TILEATR3", err);
                if (!err.empty()) core_.showError(err);
            } catch (const std::exception& e) {
                core_.showError(e.what());
            }
        }
        core_.setRecoveryAvailable(false);
        break;
    }
    case editor::EditorRequest::DiscardRecovery:
        gate_.removeTree(".recovery", err);
        core_.setRecoveryAvailable(false);
        break;
    case editor::EditorRequest::Share:
        core_.revalidate(true);
        core_.showShare(measureShare());
        break;
    case editor::EditorRequest::Workshop: {
        core_.revalidate(true);
        if (const auto si = measureShare(); !si.shareable() || !si.workshopProblem.empty()) {
            core_.showError(si.shareable() ? si.workshopProblem : render::tr("This map cannot be shared yet."));
            break;
        }
        // Snapshot the clean document the author can see. A file replaced externally after
        // opening the map must never be substituted for what the player agreed to share.
        editor::workshop::Package p;
        const auto f = editor::exportClassic(core_.document(), view_.specials());
        if (!editor::workshop::fromEditor(f, p, err)) core_.showError(render::tr(err.c_str()));
        else upload_ = std::make_unique<WorkshopScreen>(SDL_GetRenderWindow(r_), ui_, settings_, dataDir_, std::move(p));
        break;
    }
    case editor::EditorRequest::Export:
        if (!q.title.empty()) {
            std::string out;
            if (exportTo(q.title, out, err)) core_.setMessage(render::trf("Exported to %s", out.c_str()));
            else core_.showError(err);
        } else {
            // The system's folder picker; the answer comes on another thread and is taken in frame().
            auto cb = [](void* self, const char* const* list, int) {
                auto* me = static_cast<EditorScreen*>(self);
                std::lock_guard<std::mutex> lock(me->exportMutex_);
                me->exportDir_ = list && list[0] ? list[0] : "";
                me->exportPicked_ = true;
            };
            SDL_ShowOpenFolderDialog(cb, this, SDL_GetRenderWindow(r_), nullptr, false);
        }
        break;
    case editor::EditorRequest::StampsChanged: writeStamps(); break;
    case editor::EditorRequest::BrowserPreview: {
        core_.setBrowserPreview({});
        if (q.row < 0 || q.row >= int(browser_.size())) break;
        const BrowserEntry& e = browser_[std::size_t(q.row)];
        std::vector<std::string> lines{e.label};
        try {
            const formats::MapFile m = formats::loadMap(e.map);
            std::string ts = "BLOXBGBS", atr = "TILEATR3";
            if (!e.mis.empty()) {
                const formats::MisImage mis(formats::readFile(e.mis));
                ts = mis.tileset();
            } else if (e.package) {
                const std::string misPath = formats::findFileNoCase(editor::packageMissionsDir(e.dir), "_" + e.stem + ".MIS");
                if (!misPath.empty()) ts = formats::MisImage(formats::readFile(misPath)).tileset();
            } else {
                stockMapTileset(e.stem, ts, atr);
            }
            int starts = 0;
            for (const formats::MapCell& c : m.cells) starts += c.special == 23;
            const std::string tsPath = formats::findGameFile(dataDir_, ts + ".R16");
            if (!tsPath.empty()) view_.setMapPicture(editor::kPicBrowserPreview, m, tsPath);
            lines.push_back(render::trf("%d x %d, %s", int(m.width), int(m.height), ts.c_str()));
            if (starts) lines.push_back(render::trf("%d start positions", starts));
        } catch (const std::exception& ex) {
            lines.push_back(ex.what());
        }
        lines.push_back(render::tr(e.where.c_str()));
        if (e.viewOnly) lines.push_back(render::tr(e.reason.c_str()));
        else if (!e.package) lines.push_back(render::tr("Opens as a copy: Save keeps the original unchanged."));
        core_.setBrowserPreview(std::move(lines));
        break;
    }
    }
    viewDirty_ = true;
}

float EditorScreen::fitZoom() const {
    const auto& d = core_.document();
    const float z = std::min({1.f, layout_.viewport.w / (float(d.width()) * 32), layout_.viewport.h / (float(d.height()) * 32)});
    if (z <= 0) return 1.f;
    return settings_.enhanced() ? z : std::pow(2.f, std::floor(std::log2(z)));
}

void EditorScreen::clampCamera() {
    const editor::MapDocument& d = core_.document();
    const float vw = layout_.viewport.w / cam_.zoom, vh = layout_.viewport.h / cam_.zoom;
    const float mw = float(d.width()) * 32, mh = float(d.height()) * 32;
    cam_.x = mw <= vw ? (mw - vw) / 2 : std::clamp(cam_.x, -64.0f, mw - vw + 64);
    cam_.y = mh <= vh ? (mh - vh) / 2 : std::clamp(cam_.y, -64.0f, mh - vh + 64);
}

void EditorScreen::centreOn(float cx, float cy) {
    cam_.x = cx * 32 - layout_.viewport.w / cam_.zoom / 2;
    cam_.y = cy * 32 - layout_.viewport.h / cam_.zoom / 2;
    clampCamera();
}

void EditorScreen::pointerAt(float x, float y, editor::PointerEvent::Phase ph, int button, SDL_Keymod mod) {
    const float wx = cam_.x + (x - layout_.viewport.x) / cam_.zoom, wy = cam_.y + (y - layout_.viewport.y) / cam_.zoom;
    editor::PointerEvent e;
    e.phase = ph;
    e.cellX = int(std::floor(wx / 32));
    e.cellY = int(std::floor(wy / 32));
    e.subX = wx / 32 - float(e.cellX);
    e.subY = wy / 32 - float(e.cellY);
    e.button = button;
    e.shift = (mod & SDL_KMOD_SHIFT) != 0;
    e.ctrl = (mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    e.alt = (mod & SDL_KMOD_ALT) != 0;
    const auto& vp = layout_.viewport;
    if (core_.stampingKit() && !e.alt && vp.x <= x && x < vp.x + vp.w && vp.y <= y && y < vp.y + vp.h)
        e.flagRadius = flagRadius(vp) / (32 * cam_.zoom);
    core_.pointer(e);
}

void EditorScreen::handleEvent(const SDL_Event& e) {
    if (fake_) return;
    if (upload_) {
        upload_->event(e);
        return;
    }
    if (aiDialog_) {  // the AI assistant dialog is modal (the Ui toolkit already has the event for its buttons)
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) aiDialog_ = false;
        return;
    }
    const editor::EditorModel m = core_.model();
    const bool taken = chrome_.handleEvent(e, m);
    if ((taken && e.type == SDL_EVENT_MOUSE_BUTTON_UP) || e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        // A stroke released on a dock must end on the last map cell. Otherwise
        // returning to the canvas can paint a line without a button held.
        if (painting_) {
            pointerAt(lastX_, lastY_, editor::PointerEvent::Up, 1, SDL_GetModState());
            viewDirty_ = true;
        }
        painting_ = panning_ = false;
    }
    if (taken) {
        if (e.type == SDL_EVENT_MOUSE_MOTION) pointerAt(-1e6f, -1e6f, editor::PointerEvent::Hover, 0, 0);  // no ghost under a panel
        return;
    }
    const SDL_Keymod mod = SDL_GetModState();
    switch (e.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (e.button.button == SDL_BUTTON_MIDDLE || (e.button.button == SDL_BUTTON_RIGHT && (mod & SDL_KMOD_SHIFT))) {
            panning_ = true;
        } else {
            painting_ = true;
            pointerAt(e.button.x, e.button.y, editor::PointerEvent::Down, e.button.button == SDL_BUTTON_RIGHT ? 3 : 1, mod);
        }
        lastX_ = e.button.x, lastY_ = e.button.y;
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (panning_) panning_ = false;
        else if (painting_) {
            painting_ = false;
            pointerAt(e.button.x, e.button.y, editor::PointerEvent::Up, e.button.button == SDL_BUTTON_RIGHT ? 3 : 1, mod);
        }
        viewDirty_ = true;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (panning_) {
            cam_.x -= (e.motion.x - lastX_) / cam_.zoom;
            cam_.y -= (e.motion.y - lastY_) / cam_.zoom;
            clampCamera();
        } else {
            pointerAt(e.motion.x, e.motion.y, painting_ ? editor::PointerEvent::Drag : editor::PointerEvent::Hover, 1, mod);
            if (painting_) viewDirty_ = true;
        }
        lastX_ = e.motion.x, lastY_ = e.motion.y;
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        // Ctrl / pinch-like wheel: zoom at the pointer; plain wheel / trackpad: pan.
        const bool zoom = (mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0 || (std::abs(e.wheel.y) >= 1.0f && e.wheel.x == 0 && !(mod & SDL_KMOD_SHIFT));
        if (zoom) {
            const float px = e.wheel.mouse_x - layout_.viewport.x, py = e.wheel.mouse_y - layout_.viewport.y;
            const float wx = cam_.x + px / cam_.zoom, wy = cam_.y + py / cam_.zoom;
            cam_.zoom = editor_ui::zoom(cam_.zoom, std::pow(1.15f, e.wheel.y), settings_.enhanced(), fitZoom());
            cam_.x = wx - px / cam_.zoom;
            cam_.y = wy - py / cam_.zoom;
        } else {
            cam_.x -= e.wheel.x * 24 / cam_.zoom;
            cam_.y -= e.wheel.y * 24 / cam_.zoom;
        }
        clampCamera();
        break;
    }
    case SDL_EVENT_KEY_DOWN: {
        editor::KeyEvent k;
        const SDL_Keycode kc = e.key.key;
        if (kc == SDLK_ESCAPE) k.code = editor::KeyEvent::Escape;
        else if (kc == SDLK_DELETE || kc == SDLK_BACKSPACE) k.code = editor::KeyEvent::Delete;
        else if (kc == SDLK_RETURN || kc == SDLK_KP_ENTER) k.code = editor::KeyEvent::Enter;
        else if ((kc >= SDLK_A && kc <= SDLK_Z) || (kc >= SDLK_0 && kc <= SDLK_9) || kc == SDLK_LEFTBRACKET || kc == SDLK_RIGHTBRACKET) {
            k.code = editor::KeyEvent::Char;
            k.ch = char(kc);
        }
        k.ctrl = (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
        k.shift = (e.key.mod & SDL_KMOD_SHIFT) != 0;
        k.alt = (e.key.mod & SDL_KMOD_ALT) != 0;
        if (k.code != editor::KeyEvent::None && core_.key(k)) viewDirty_ = true;
        else if (kc == SDLK_ESCAPE) core_.apply({editor::EditorAction::Close});
        break;
    }
    default: break;
    }
}

EditorScreen::Result EditorScreen::frame(int outW, int outH) {
    outW_ = outW;
    outH_ = outH;
    const std::uint64_t now = SDL_GetTicksNS();
    const float dt = std::min(0.1f, float(double(now - lastFrameNs_) / 1e9));
    lastFrameNs_ = now;
    if (fake_) {
        layout_ = chrome_.layout(fakeModel_, outW, outH);
        ui_.fill({0, 0, float(outW), float(outH)}, {12, 9, 6, 255});
        const SDL_FRect vp{layout_.viewport.x, layout_.viewport.y, layout_.viewport.w, layout_.viewport.h};
        ui_.fill(vp, {120, 96, 60, 255});
        for (float gx = vp.x; gx < vp.x + vp.w; gx += 32) ui_.fill({gx, vp.y, 1, vp.h}, {0, 0, 0, 40});
        for (float gy = vp.y; gy < vp.y + vp.h; gy += 32) ui_.fill({vp.x, gy, vp.w, 1}, {0, 0, 0, 40});
        chrome_.draw(fakeModel_, view_, {0, 0, 30, 20});
        chrome_.takeActions();
        return Result::None;
    }
    if (upload_) {
        // The upload dialog owns all input. Do not edit the document behind the preview.
        Ui::ModernScope modern(ui_);
        ui_.fill({0,0,float(outW),float(outH)}, {20,14,9,255});
        const float scale = std::min(outW / 640.0f, outH / 400.0f);
        const float oldText = ui_.textScale, oldBody = ui_.bodyScale, oldRow = ui_.minRowH;
        ui_.textScale = Ui::labelScaleFor(outW,outH);
        ui_.minRowH = 0;
        upload_->draw((outW-640*scale)*.5f, (outH-400*scale)*.5f, scale, Ui::bodyScaleFor(outW,outH));
        ui_.textScale = oldText;
        ui_.bodyScale = oldBody;
        ui_.minRowH = oldRow;
        if (upload_->leaving()) {
            if (upload_->published()) core_.setMessage(render::tr("Published in the workshop."));
            upload_.reset();
            ui_.resetFocus();
        }
        return Result::None;
    }
    // The camera keys: arrows (the editor's own; rebinding is later).
    const bool* keys = SDL_GetKeyboardState(nullptr);
    if (!chrome_.typing() && core_.model().dialog.kind == editor::Dialog::None) {
        const float sp = 900 * dt / cam_.zoom;
        if (keys[SDL_SCANCODE_LEFT]) cam_.x -= sp;
        if (keys[SDL_SCANCODE_RIGHT]) cam_.x += sp;
        if (keys[SDL_SCANCODE_UP]) cam_.y -= sp;
        if (keys[SDL_SCANCODE_DOWN]) cam_.y += sp;
    }
    core_.tick();
    if (link_) link_->poll();  // the AI assistant: at most one request per frame (each step is drawn)
    {
        std::string picked;
        bool have = false;
        {
            std::lock_guard<std::mutex> lock(exportMutex_);
            if (exportPicked_) have = true, picked = exportDir_, exportPicked_ = false;
        }
        if (have && !picked.empty()) {
            std::string out, err;
            if (exportTo(picked, out, err)) core_.setMessage(render::trf("Exported to %s", out.c_str()));
            else core_.showError(err);
        }
    }
    // The document's tileset changed (a generated map, Undo across it): load that tileset's art.
    if (core_.hasDocument()) {
        std::string key = core_.document().tileset() + "|" + core_.document().tileAttributes();
        for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (key != view_.loadedTileset()) {
            std::string err;
            if (!prepareView(err)) core_.showError(err);
        }
    }
    makePictures();
    chrome_.setScale(chromeScale(outW, outH));
    editor::EditorModel m = core_.model();
    layout_ = chrome_.layout(m, outW, outH);
    if (fitPending_ && core_.hasDocument() && layout_.viewport.w > 0) {
        // A map that was just opened fits the view (at most 1:1).
        cam_.zoom = fitZoom();
        fitPending_ = false;
    }
    clampCamera();
    if (core_.takeObjectsDirty() || !core_.takeDirty().empty() || viewDirty_) {
        view_.rebuild(core_.document());
        viewDirty_ = false;
    }
    const SDL_FRect vp{layout_.viewport.x, layout_.viewport.y, layout_.viewport.w, layout_.viewport.h};
    m.labels.clear();
    view_.draw(vp, cam_, core_, ui_, &m.labels);
    {
        Ui::ModernScope modern(ui_);
        const SDL_Rect clip{int(vp.x), int(vp.y), int(vp.w), int(vp.h)};
        SDL_SetRenderClipRect(r_, &clip);
        const float hoverX = vp.x + ((core_.hoverX() + .5f) * 32 - cam_.x) * cam_.zoom;
        const float hoverY = vp.y + ((core_.hoverY() + .5f) * 32 - cam_.y) * cam_.zoom;
        for (const editor::MapLabel& l : m.labels) {
            if (l.style != 0) {
                ui_.text(l.text, l.x, l.y - ui_.textHeight(1) / 2, theme::kText, 1, Align::Centre);
                continue;
            }
            float size = 1;
            if (core_.stampingKit()) {
                const auto radius = flagRadius(layout_.viewport);
                const SDL_FRect b{std::round(l.x - radius), std::round(l.y - radius), 2 * radius, 2 * radius};
                const auto& preview = core_.kitPreview();
                const bool hot = preview.flag && std::abs(l.x - hoverX) < .5f && std::abs(l.y - hoverY) < .5f;
                ui_.fill(b, hot ? Colour{49, 39, 27, 194} : Colour{29, 24, 21, 232});
                ui_.outline(b, hot ? (*preview.error ? theme::kBad : Colour{139, 236, 228, 255}) : theme::kTitle, hot ? 2 : 1);
                size = radius / 9.f;
                if (!core_.showStartNumbers()) editorSymbol(ui_, b, editor::kSymStart, theme::kTitle);
            }
            if (core_.showStartNumbers()) ui_.text(l.text, l.x, l.y - ui_.textHeight(size) / 2, theme::kTitle, size, Align::Centre);
        }
        SDL_SetRenderClipRect(r_, nullptr);
    }
    const SDL_FRect camCells{cam_.x / 32, cam_.y / 32, vp.w / cam_.zoom / 32, vp.h / cam_.zoom / 32};
    chrome_.draw(m, view_, camCells);
    for (const editor::EditorAction& a : chrome_.takeActions()) {
        if (a.kind == editor::EditorAction::Zoom) {
            if (a.x <= 0) fitPending_ = true;
            else {
                const float cx = camCells.x + camCells.w / 2, cy = camCells.y + camCells.h / 2;
                cam_.zoom = editor_ui::zoom(cam_.zoom, a.x, settings_.enhanced(), fitZoom());
                centreOn(cx, cy);
            }
            continue;
        }
        if (a.kind == editor::EditorAction::CentreOn) {
            centreOn(a.x, a.y);
            continue;
        }
        if (a.kind == editor::EditorAction::JumpTo) {
            if (a.id < m.issues.size() && m.issues[a.id].located) centreOn(float(m.issues[a.id].x) + .5f, float(m.issues[a.id].y) + .5f);
            continue;
        }
        core_.apply(a);
        viewDirty_ = true;
    }
    if (aiDialog_) drawAssistantDialog(outW, outH);
    handleRequests();
    return std::exchange(result_, Result::None);
}

float EditorScreen::chromeScale(int outW, int outH) const {
    // As the rest of the Enhanced UI (session.cpp): the UI scale setting (Auto = by the window's height in points) times
    // the display's pixel density, so the text is as large on a Retina screen as on a 1x one. 1.5 = the plain panels'
    // design size.
    float ppp = 1;
    if (SDL_Window* w = SDL_GetRenderWindow(r_)) ppp = std::max(1.0f, SDL_GetWindowPixelDensity(w));
    const int ptW = int(float(outW) / ppp), ptH = int(float(outH) / ppp);
    const float k = Settings::uiScaleFor(settings_.uiScale, render::UiSkin::scaleFor(ptW, ptH), ptW);
    return std::max(0.75f, k * ppp / 1.5f);
}

void EditorScreen::makePictures() {
    if (!core_.hasDocument() || !view_.data()) return;
    if (picturesTileset_ != view_.loadedTileset()) {
        clipPictures_.clear();
        picturesTileset_ = view_.loadedTileset();
    }
    std::set<std::uint32_t> alive;
    for (const editor::Clip& c : core_.clips()) {
        const std::uint32_t id = editor::kPicClipBase + c.id;
        alive.insert(id);
        if (clipPictures_.count(id)) continue;
        view_.setCellPicture(id, c.f.w, c.f.h, c.f.cells, &c.f.mask);
        clipPictures_.insert(id);
    }
    for (auto it = clipPictures_.begin(); it != clipPictures_.end();)
        if (!alive.count(*it)) view_.dropPicture(*it), it = clipPictures_.erase(it);
        else ++it;
    // The generator's preview: the generator's own picture of ground kinds.
    if (mapgen_ && mapgen_->preview() && mapgen_->previewSerial() != generatorPreviewSerial_) {
        generatorPreviewSerial_ = mapgen_->previewSerial();
        const mapgen::GeneratedMap& g = *mapgen_->preview();
        if (const formats::TileAtr* atr = attributesFor(mapgen::tilesetFile(g.recipe.tileset))) {
            int w = 0, h = 0;
            const std::vector<std::uint8_t> k = mapgen::overview(g, *atr, 256, w, h);
            // Sand, Dunes, Rock, Rim, Cliff, Rough, ThinSpice, ThickSpice, Bloom, Worm, Start (0xAABBGGRR).
            static const std::uint32_t kColours[] = {0xFF5AA0D2u, 0xFF3C82B4u, 0xFF46505Au, 0xFF323C46u, 0xFF1E2328u, 0xFF283746u,
                                                     0xFF2D78E6u, 0xFF1446B4u, 0xFF00C8FFu, 0xFFB4B4B4u, 0xFFFFFFFFu};
            std::vector<std::uint32_t> px(k.size());
            for (std::size_t i = 0; i < k.size(); ++i) px[i] = kColours[std::min<std::size_t>(k[i], 10)];
            view_.setPicture(editor::kPicGeneratorPreview, w, h, px);
        }
    }
}

bool EditorScreen::selftestExtras(const std::string& map) {
    using editor::EditorAction;
    std::string err;
    // Every kind of source opens (the player's data decides which groups exist).
    listBrowser();
    std::vector<bool> seen(editor::kBrowserGroupCount, false);
    int opened = 0;
    for (int row = 0; row < browserRows(); ++row) {
        const int g = browserGroup(row);
        if (seen[std::size_t(g)]) continue;
        seen[std::size_t(g)] = true;
        if (!openRow(row, err)) {
            SDL_Log("--editor-selftest: group %d row %d did not open: %s", g, row, err.c_str());
            return false;
        }
        const bool foreign = core_.document().provenance().foreign();
        SDL_Log("--editor-selftest: opened %s (group %d, %d x %d)%s", browser_[std::size_t(row)].stem.c_str(), g, core_.document().width(),
                core_.document().height(), foreign ? ", save a copy" : "");
        if (g != 0 && !foreign) return SDL_Log("--editor-selftest: a non-user map is not a foreign source"), false;
        ++opened;
    }
    SDL_Log("--editor-selftest: %d source groups opened", opened);
    if (map.empty()) {
        buildDemo();
        return true;
    }
    std::uint64_t hash = 0;
    if (map == "large") {
        editor::MapDocument d = editor::MapDocument::blank(512, 512, 48, "BLOXBGBS", "TILEATR3");
        editor::Provenance p;
        p.kind = editor::Provenance::New;
        d.setProvenance(p);
        stem_.clear();
        core_.setDocument(std::move(d));
        if (!prepareView(err)) return SDL_Log("--editor-selftest: %s", err.c_str()), false;
        auto stroke = [&](int x0, int y0, int x1, int y1) {
            core_.pointer({editor::PointerEvent::Down, x0, y0});
            const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
            for (int i = 1; i <= n; ++i) core_.pointer({editor::PointerEvent::Drag, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n});
            core_.pointer({editor::PointerEvent::Up, x1, y1});
        };
        core_.apply({EditorAction::FieldChanged, editor::EditorCore::kFieldSymmetry, int(editor::Symmetry::HalfTurn)});
        core_.apply({EditorAction::PaletteItem, (1u << 16) | 1});
        core_.apply({EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 8});
        for (int y = 30; y <= 60; y += 4) stroke(30, y, 70, y);
        core_.apply({EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Spice)});
        core_.apply({EditorAction::FieldChanged, editor::EditorCore::kFieldSpiceKind, 1});
        stroke(100, 100, 140, 120);
        core_.apply({EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Start)});
        stroke(45, 45, 45, 45);
    } else if (map == "generated") {
        if (!mapgen_) return SDL_Log("--editor-selftest: no generator"), false;
        core_.apply({EditorAction::Generate});
        mapgen::Recipe r = mapgen_->recipe();
        r.width = r.height = 96;
        r.seed = 7;
        r.options.players = 2;
        mapgen_->setRecipe(r);
        mapgen_->finish();
        core_.apply({EditorAction::DialogButton, editor::EditorCore::kBtnOk});
        if (core_.model().dialog.kind == editor::Dialog::Generator) core_.apply({EditorAction::DialogButton, editor::EditorCore::kBtnReplace});
        mapgen_->finish();
        core_.tick();
        if (core_.document().width() != 96) return SDL_Log("--editor-selftest: the generated map was not applied"), false;
        if (!prepareView(err)) return SDL_Log("--editor-selftest: %s", err.c_str()), false;
    } else {
        return SDL_Log("--editor-selftest: unknown map %s", map.c_str()), false;
    }
    // Save, open again: the same document.
    core_.revalidate(true);
    if (!save(true, map == "large" ? "Selftest large" : "Selftest generated", err)) return SDL_Log("--editor-selftest: save: %s", err.c_str()), false;
    const std::string stem = stem_;
    hash = core_.document().contentHash();
    const std::uint64_t cells = editor::fnv1a64(editor::exportClassic(core_.document(), view_.specials()).map);
    if (!open(stem, err)) return SDL_Log("--editor-selftest: reopen %s: %s", stem.c_str(), err.c_str()), false;
    const std::uint64_t cells2 = editor::fnv1a64(editor::exportClassic(core_.document(), view_.specials()).map);
    SDL_Log("--editor-selftest: %s saved as %s (%d x %d) and reopened: %s", map.c_str(), stem.c_str(), core_.document().width(),
            core_.document().height(), cells == cells2 ? "identical" : "DIFFERENT");
    (void)hash;
    return cells == cells2;
}

void EditorScreen::stage(const std::string& name) {
    using editor::EditorAction;
    const std::string what = name.substr(0, name.find(':'));
    if (what == "new" || what == "browser") core_.markSaved();  // (the demo is unsaved: no Unsaved question)
    std::string arg = name.find(':') == std::string::npos ? std::string() : name.substr(name.find(':') + 1);
    if (what == "ai") {  // the AI assistant dialog (D2K_EDITOR_STAGE=ai[:on]; docs/editor-mcp.md)
        if (arg == "on") {
            std::string err;
            link_->setEnabled(true, err);
        }
        aiDialog_ = true;
        return;
    }
    if (what == "new") core_.apply({EditorAction::New});
    else if (what == "resize") core_.apply({EditorAction::Resize});
    else if (what == "share") core_.apply({EditorAction::Share});
    else if (what == "share-saved" || what == "share-copy") {
        // share-saved: the demo saved as a user map; share-copy: an original skirmish map (arg, default 4PLAY1) with
        // one cell changed, saved as a copy (still the original: not shareable).
        std::string err;
        if (what == "share-copy") {
            open(arg.empty() ? std::string("4PLAY1") : arg, err);
            core_.apply({EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Spice)});
            core_.pointer({editor::PointerEvent::Down, 10, 10});
            core_.pointer({editor::PointerEvent::Up, 10, 10});
        }
        if (!save(true, what == "share-copy" ? "Copy of an original" : "Twin Plateaus", err)) core_.showError(err);
        else core_.apply({EditorAction::Share});
    }
    else if (what == "large") {
        // A 512 x 512 map (saving above 128).
        core_.markSaved();
        core_.apply({EditorAction::New});
        core_.apply({EditorAction::DialogField, editor::EditorCore::kFieldNewPreset, 6});
    }
    else if (what == "generator") {
        core_.apply({EditorAction::Generate});
        if (mapgen_) mapgen_->finish();
    } else if (what == "browser") {
        core_.apply({EditorAction::Open});
        handleRequests();
        int row = -1;
        if (const auto c = arg.find(':'); c != std::string::npos) row = std::atoi(arg.c_str() + c + 1), arg = arg.substr(0, c);
        if (!arg.empty()) core_.apply({EditorAction::Search, 0, 0, arg});
        if (row >= 0) {  // the n-th row shown (after the search)
            int n = 0;
            for (const editor::PaletteGroup& g : core_.model().dialog.lists)
                for (const editor::PaletteItem& it : g.items)
                    if (n++ == row) core_.apply({EditorAction::BrowserRow, it.id});
        }
    } else if (what == "copies") {
        // Two copied parts and a stamp.
        core_.apply({EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Select)});
        core_.pointer({editor::PointerEvent::Down, 4, 4});
        core_.pointer({editor::PointerEvent::Drag, 24, 22});
        core_.pointer({editor::PointerEvent::Up, 24, 22});
        core_.apply({EditorAction::Copy});
        core_.pointer({editor::PointerEvent::Down, 6, 38});
        core_.pointer({editor::PointerEvent::Drag, 19, 47});
        core_.pointer({editor::PointerEvent::Up, 19, 47});
        core_.apply({EditorAction::Copy});
        if (!core_.clips().empty()) core_.apply({EditorAction::StampSave, core_.clips().back().id, 0, "Rock plateau"});
        if (!core_.clips().empty()) core_.apply({EditorAction::ClipItem, core_.clips().front().id});
        core_.pointer({editor::PointerEvent::Hover, 40, 30});
        chrome_.showCopies(true);
    }
    handleRequests();
}

void EditorScreen::buildDemo() {
    std::string err;
    core_.setDocument(editor::MapDocument::blank(64, 64, 48, "BLOXBGBS", "TILEATR3"));
    if (!prepareView(err)) {
        core_.showError(err);
        return;
    }
    using editor::EditorAction;
    using editor::PointerEvent;
    auto act = [&](EditorAction::Kind k, editor::ItemId id = 0, int v = 0) { core_.apply({k, id, v}); };
    auto stroke = [&](int x0, int y0, int x1, int y1) {
        core_.pointer({PointerEvent::Down, x0, y0});
        const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        for (int i = 1; i <= n; ++i) core_.pointer({PointerEvent::Drag, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n});
        core_.pointer({PointerEvent::Up, x1, y1});
    };
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldSymmetry, int(editor::Symmetry::HalfTurn));
    // Rock plateaus for the bases.
    act(EditorAction::PaletteItem, (1u << 16) | 1);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 8);
    for (int y = 8; y <= 20; y += 4) stroke(6, y, 22, y);
    stroke(24, 12, 30, 18);
    // Dunes in the middle.
    act(EditorAction::PaletteItem, (1u << 16) | 2);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 5);
    stroke(26, 34, 38, 30);
    // Spice fields.
    act(EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Spice));
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldSpiceKind, 1);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 6);
    stroke(8, 40, 18, 46);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldSpiceKind, 2);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 3);
    stroke(11, 42, 15, 44);
    // A bloom, a worm spot, two starts (the half turn gives the second of each).
    act(EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Bloom));
    stroke(50, 20, 50, 20);
    act(EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Worm));
    stroke(44, 8, 44, 8);
    act(EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Start));
    stroke(13, 14, 13, 14);
    act(EditorAction::Tool, editor::EditorCore::kToolBase + editor::ItemId(editor::ToolId::Paint));
    act(EditorAction::PaletteItem, (1u << 16) | 1);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldBrush, 3);
    act(EditorAction::FieldChanged, editor::EditorCore::kFieldGrid, 0);
    editor::DocumentMeta meta = editor::metaOf(core_.document());
    meta.ini.set("Basic", "Name", "Demo: Twin Plateaus");
    meta.hadIni = true;
    core_.history().run(core_.documentForTests(), std::make_unique<editor::MetaCommand>("Name", editor::metaOf(core_.document()), meta));
    // D2K_EDITOR_DEMO=mission: the demo as a mission with a script made through the Mission tab (screenshots).
    if (const char* d = std::getenv("D2K_EDITOR_DEMO"); d && std::string(d) == "mission") buildDemoMission();
    core_.revalidate(true);
    core_.setWhere(titleWhere());
    viewDirty_ = true;
    fitPending_ = true;
}

void EditorScreen::buildDemoMission() {
    using editor::EditorAction;
    using editor::EditorCore;
    using editor::PointerEvent;
    auto act = [&](EditorAction::Kind k, editor::ItemId id = 0, int v = 0, std::string t = {}) { core_.apply({k, id, v, std::move(t)}); };
    act(EditorAction::FieldChanged, EditorCore::kFieldSymmetry, 0);
    act(EditorAction::FieldChanged, EditorCore::kFieldKind, 1);
    // A few units for both sides (the first unit / building groups of the palette).
    act(EditorAction::PaletteTab, 0, 1);
    act(EditorAction::FieldChanged, EditorCore::kFieldSide, 0);
    for (const editor::PaletteGroup& g : core_.model().palette)  // the first unit of the side's house
        if (g.id == 21 && !g.items.empty()) act(EditorAction::PaletteItem, g.items[std::min<std::size_t>(3, g.items.size() - 1)].id);
    for (int x : {10, 12, 14}) core_.pointer({PointerEvent::Down, x, 22}), core_.pointer({PointerEvent::Up, x, 22});
    act(EditorAction::FieldChanged, EditorCore::kFieldSide, 1);
    for (int x : {48, 50, 52}) core_.pointer({PointerEvent::Down, x, 44}), core_.pointer({PointerEvent::Up, x, 44});
    act(EditorAction::PaletteTab, 0, 3);
    auto choice = [&](editor::ItemId field, const char* label) {
        for (const editor::Field& f : core_.model().scriptFields)
            if (f.id == field)
                for (std::size_t i = 0; i < f.choices.size(); ++i)
                    if (f.choices[i] == label) return int(i);
        return 0;
    };
    auto addCond = [&](const char* label) {
        act(EditorAction::FieldChanged, EditorCore::kFieldNewConditionType, choice(EditorCore::kFieldNewConditionType, label));
        act(EditorAction::ScriptButton, EditorCore::kBtnAddCondition);
    };
    auto addEvent = [&](const char* label, std::initializer_list<int> conds) {
        act(EditorAction::FieldChanged, EditorCore::kFieldNewEventType, choice(EditorCore::kFieldNewEventType, label));
        act(EditorAction::ScriptButton, EditorCore::kBtnAddEvent);
        for (int c : conds) {
            act(EditorAction::FieldChanged, EditorCore::kFieldEvAddCondition, c);
            act(EditorAction::ScriptButton, EditorCore::kBtnAttachCondition);
        }
    };
    addCond("Side has no buildings left");
    act(EditorAction::FieldChanged, EditorCore::kFieldCondSide, 1);
    addCond("Side has no units left");
    act(EditorAction::FieldChanged, EditorCore::kFieldCondSide, 1);
    addCond("Side has no units left");
    addCond("Game time");
    act(EditorAction::FieldChanged, EditorCore::kFieldCondTime, 0, "0:30");
    addCond("Game time");
    act(EditorAction::FieldChanged, EditorCore::kFieldCondTime, 0, "5:00");
    addCond("Player sees a tile");
    act(EditorAction::FieldChanged, EditorCore::kFieldCondX, 40);
    act(EditorAction::FieldChanged, EditorCore::kFieldCondY, 30);
    addEvent("Win the mission", {0, 1});
    addEvent("Lose the mission", {2});
    addEvent("Show a message", {3});
    act(EditorAction::FieldChanged, EditorCore::kFieldEvMessage, 0, "Scouts report an enemy base to the south-east.");
    addEvent("Reinforcements (carryall)", {4});
    for (int i = 0; i < 3; ++i) act(EditorAction::ScriptButton, EditorCore::kBtnAddUnit);
    act(EditorAction::FieldChanged, EditorCore::kFieldEvX, 20);
    act(EditorAction::FieldChanged, EditorCore::kFieldEvY, 12);
    addEvent("Reveal the map", {5});
    act(EditorAction::FieldChanged, EditorCore::kFieldEvX, 40);
    act(EditorAction::FieldChanged, EditorCore::kFieldEvY, 30);
    act(EditorAction::ScriptRow, editor::kScriptEventRow | 3);
    editor::DocumentMeta meta = editor::metaOf(core_.document());
    meta.ini.set("Basic", "Name", "Demo: Twin Plateaus mission");
    core_.history().run(core_.documentForTests(), std::make_unique<editor::MetaCommand>("Name", editor::metaOf(core_.document()), meta));
}

}  // namespace d2k::platform
