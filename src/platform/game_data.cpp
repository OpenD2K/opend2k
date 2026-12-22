#include "platform/game_data.hpp"

#include "platform/data_dir.hpp"
#include "platform/language.hpp"
#include "platform/map_labels.hpp"
#include "render/ui_text.hpp"

#include "formats/content_manifest.hpp"
#include "formats/io.hpp"
#include "formats/language.hpp"
#include "formats/mission_ini.hpp"
#include "formats/mod_layer.hpp"
#include "formats/rules106.hpp"
#include "formats/ui_art_fixes.hpp"
#include "game/scenario.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <stdexcept>
#include <string_view>

namespace d2k::platform {

namespace {

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Mission__LoadObjectives forces the tileset/TILEATR of some stock multiplayer maps by name
// (re/notes/map-and-spawn.md §3.2); everything else keeps _SPAWN.MIS's.
void applyMpTilesetOverride(const std::string& stem, formats::MisFile& mis) {
    const std::string s = upper(stem);
    if (s == "2PLAY11") { mis.tileset = "BLOXTREE"; mis.tileAttributes = "TILEATR1"; }
    else if (s == "2PLAY12") { mis.tileset = "BLOXBASE"; mis.tileAttributes = "TILEATR2"; }
    else if (s == "6PLAY3") { mis.tileset = "BLOXWAST"; mis.tileAttributes = "TILEATR4"; }
    else if (s == "2PLAY13" || s == "4PLAY9" || s == "4PLAY10" || s == "6PLAY4" || s == "6PLAY5" || s == "2PLAY14" ||
             s == "4PLAY8") {
        mis.tileset = "BLOXXMAS";
        mis.tileAttributes = "TILEATR7";
    }
}

// First music track of a mission (Game__MainLoopFrame 0x448550): campaign (GameType 0)
// "%s.aud" of gCampaignTable[MissionNumber + MySideID * 10].music (0x7957fc; loaded from
// UI_DATA/campaign.uib: 0x104-byte records, the track name at +0xF4); other game types
// "arakatak.aud". Campaign maps are named <A|H|O><mission>V<n>.
std::string missionMusic(const std::string& dataDir, const std::string& stem, bool skirmish, int side) {
    const std::string s = upper(stem);
    const bool campaign = !skirmish && s.size() >= 4 && (s[0] == 'A' || s[0] == 'H' || s[0] == 'O') &&
                          std::isdigit(static_cast<unsigned char>(s[1]));
    if (!campaign || side < 0 || side > 2) return "arakatak";
    const int mission = std::atoi(s.c_str() + 1);
    const std::string uib = formats::findGameFile(formats::dataSubdir(dataDir, "UI_DATA"), "campaign.uib");
    if (uib.empty() || mission < 0 || mission > 9) return "arakatak";
    const auto bytes = formats::readFile(uib);
    const std::size_t at = static_cast<std::size_t>(mission + side * 10) * 0x104 + 0xF4;
    if (at + 16 > bytes.size()) return "arakatak";
    std::string name;
    for (std::size_t i = at; i < at + 16 && bytes[i]; ++i) name += static_cast<char>(bytes[i]);
    return name.empty() ? "arakatak" : name;
}

// LoadTileset 0x462d10, bloxxmas branch: read BLOXXMAS.R8, build a 256-entry 16-bit palette
// from bin\Palette.bin (FUN_0046abe0: 256 x RGB, 6-bit VGA values) as
// GetColor16bit(r << 2, g << 2, b << 2) (0x42f3d0; 555 mode: each 8-bit channel >> 3), and
// raw-blit every 32x32 tile through it into a new 16 bpp image (index 0 -> palette[0], black).
formats::R16File loadXmasTileset(const std::string& r8Path, const std::string& palettePath) {
    formats::R16File f = formats::loadR16(r8Path);
    const auto pal = formats::readFile(palettePath);
    if (pal.size() < 0x300) throw std::runtime_error("bin/Palette.bin: too short");
    std::array<std::uint16_t, 256> c16{};
    for (int i = 0; i < 256; ++i) {
        const std::uint8_t r = static_cast<std::uint8_t>(pal[i * 3] << 2), g = static_cast<std::uint8_t>(pal[i * 3 + 1] << 2),
                           b = static_cast<std::uint8_t>(pal[i * 3 + 2] << 2);
        c16[i] = static_cast<std::uint16_t>((r >> 3) << 10 | (g >> 3) << 5 | (b >> 3));
    }
    for (auto& fr : f.frames) {
        if (fr.empty() || fr.bpp != 8) continue;
        std::vector<std::uint8_t> px(fr.pixels.size() * 2);
        for (std::size_t i = 0; i < fr.pixels.size(); ++i) {
            px[i * 2] = static_cast<std::uint8_t>(c16[fr.pixels[i]] & 0xff);
            px[i * 2 + 1] = static_cast<std::uint8_t>(c16[fr.pixels[i]] >> 8);
        }
        fr.pixels = std::move(px);
        fr.bpp = 16;
        fr.palette = -1;
    }
    f.palettes.clear();
    return f;
}

// The 1998 CD's DATA.R16 (numbered by its 1.00 Templates `cd`) renumbered as the 1.06 templates `eff` expect
// (docs/cd-vs-106.md): every art the CD has moves to its 1.06 frame number; the art 1.06 added gets stand-ins copied
// from similar frames - the Grenadier = the light infantry (palette tinted), the grenade = the howitzer shell / HMG
// bullet, EX_GRENADE = EX_TANKGUN, the three new sidebar icons = light infantry / raider / Sardaukar. Their frame
// numbers go to `standIns` (an art pack's own frames for them win, as for any frame).
formats::R16File renumberCdSprites(const formats::R16File& in, const formats::Templates& cd, const formats::Templates& eff,
                                   std::vector<int>& standIns) {
    const auto& cb = cd.bin;
    const auto& eb = eff.bin;
    const int cdEnd = cd.buildingAnimationFirstFrame[std::size_t(cb.buildingCount - 1)] + cb.buildingAnimationFrames[cb.buildingCount - 1];
    const int effEnd = eff.buildingAnimationFirstFrame[std::size_t(eb.buildingCount - 1)] + eb.buildingAnimationFrames[eb.buildingCount - 1];
    const int extra = std::max(0, int(in.frames.size()) - cdEnd);
    formats::R16File out;
    out.palettes = in.palettes;
    out.frames.resize(std::size_t(effEnd + extra));
    std::vector<int> tintedPalette(in.palettes.size(), -1);
    auto frameAt = [&](int i) -> const formats::R16Frame& {
        static const formats::R16Frame kEmpty{};
        return i >= 0 && i < int(in.frames.size()) ? in.frames[std::size_t(i)] : kEmpty;
    };
    auto copy = [&](int from, int to, int n) {
        for (int k = 0; k < n; ++k) out.frames[std::size_t(to + k)] = frameAt(from + k);
    };
    auto standIn = [&](int from, int to, int n, bool tint) {
        for (int k = 0; k < n; ++k) {
            formats::R16Frame f = frameAt(from + k);
            if (tint && f.bpp == 8 && f.palette >= 0 && f.palette < int(in.palettes.size())) {
                int& tp = tintedPalette[std::size_t(f.palette)];
                if (tp < 0) {  // an olive cast (indices 0 / 1 = transparent / shadow; 240.. = house colours, recoloured anyway)
                    formats::Palette pal = in.palettes[std::size_t(f.palette)];
                    for (int c = 2; c < 240; ++c) {
                        const std::uint32_t v = pal[std::size_t(c)];
                        const std::uint32_t r = (v & 0xFF) * 200 / 255, g = ((v >> 8) & 0xFF) * 235 / 255, b = ((v >> 16) & 0xFF) * 150 / 255;
                        pal[std::size_t(c)] = (v & 0xFF000000u) | r | g << 8 | b << 16;
                    }
                    tp = int(out.palettes.size());
                    out.palettes.push_back(pal);
                }
                f.palette = tp;
            }
            out.frames[std::size_t(to + k)] = std::move(f);
            standIns.push_back(to + k);
        }
    };
    copy(0, 0, cd.unitArtFirstFrame[0]);  // technical entries
    for (int i = 0; i < eb.unitArtCount; ++i) {
        const int n = eb.unitArtAnimationFrames[i] * eb.unitArtDirectionFrames[i];
        if (i < cb.unitArtCount) copy(cd.unitArtFirstFrame[std::size_t(i)], eff.unitArtFirstFrame[std::size_t(i)], n);
        else standIn(cd.unitArtFirstFrame[0], eff.unitArtFirstFrame[std::size_t(i)], n, true);  // the Grenadier: light infantry
    }
    for (int i = 0; i < eb.buildingArtCount; ++i)
        copy(cd.buildingArtFirstFrame[std::size_t(i)], eff.buildingArtFirstFrame[std::size_t(i)], eb.buildingArtDirections[i] * 2 + 1);
    for (int i = 0; i < eb.projectileArtCount; ++i) {
        const int n = eb.projectileArtDirections[i];
        if (i < cb.projectileArtCount) copy(cd.projectileArtFirstFrame[std::size_t(i)], eff.projectileArtFirstFrame[std::size_t(i)], n);
        else for (int k = 0; k < n; ++k)  // GRENADE: the howitzer shell (art 5); GRENDEATH: the HMG bullet (art 3)
            standIn(cd.projectileArtFirstFrame[i == 32 ? 5 : 3], eff.projectileArtFirstFrame[std::size_t(i)] + k, 1, false);
    }
    for (int i = 0; i < eb.animationArtCount; ++i) {
        const int n = eff.animationArtFrames[std::size_t(i)];
        if (i < cb.animationArtCount) copy(cd.animationArtFirstFrame[std::size_t(i)], eff.animationArtFirstFrame[std::size_t(i)], n);
        else standIn(cd.animationArtFirstFrame[6], eff.animationArtFirstFrame[std::size_t(i)], std::min(n, cd.animationArtFrames[6]), false);
    }
    for (int u = 0; u < eb.unitCount; ++u) {  // unit icons (then the empty ones)
        if (u < cb.unitCount) copy(cd.firstUnitIconFrame + u, eff.firstUnitIconFrame + u, 1);
        else standIn(cd.firstUnitIconFrame + (u == 27 ? 0 : u == 28 ? 6 : 4), eff.firstUnitIconFrame + u, 1, u == 27);
    }
    copy(cd.firstUnitIconFrame + cb.unitCount, eff.firstUnitIconFrame + eb.unitCount, formats::kNumEmptyUnitSidebarIcons);
    copy(cd.firstBuildingIconFrame, eff.firstBuildingIconFrame, eb.buildingCount + 1);
    for (int b = 0; b < eb.buildingCount; ++b) {
        copy(cd.buildupArtFirstFrame[std::size_t(b)], eff.buildupArtFirstFrame[std::size_t(b)], eb.buildupArtFrames[b]);
        copy(cd.buildingAnimationFirstFrame[std::size_t(b)], eff.buildingAnimationFirstFrame[std::size_t(b)], eb.buildingAnimationFrames[b]);
    }
    copy(cdEnd, effEnd, extra);
    return out;
}

// The game folder (the parent of the data folder).
std::string gameFolder(const std::string& dataDir) {
    std::filesystem::path d(dataDir);
    if (!d.has_filename()) d = d.parent_path();
    return d.parent_path().string();
}

}  // namespace

// rules.ini.c LoadVars: the VARS.BIN variables and the patch's rules by name (case-insensitive,
// like GetPrivateProfileInt). Byte-sized variables keep the low byte as the patch's
// assignments do (SandWormShotSleep=40000 -> 64).
void applyMissionVars(const formats::IniSection& vars, formats::Vars& v, game::RulesExt& ext, bool missionFile) {
    auto lower = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    auto boolOf = [&](const std::string& s) {
        const std::string l = lower(s);
        return l == "yes" || l == "true" || l == "1" || l == "on";
    };
    for (const auto& [key, value] : vars) {
        const std::string k = lower(key);
        const long n = std::strtol(value.c_str(), nullptr, 10);
        const auto u32 = static_cast<std::uint32_t>(n);
        const auto u8 = static_cast<std::uint8_t>(n & 0xff);
        if (k == "harvestunloaddelay") v.harvestUnloadDelay = u32;
        else if (k == "harvestblobvalue") v.harvestBlobValue = u32;
        else if (k == "harvestloadspicedelay") v.harvestLoadSpiceDelay = u32;
        else if (k == "starportupdatedelay") v.starportUpdateDelay = u32;
        else if (k == "starportstockincreasedelay") v.starportStockIncreaseDelay = u32;
        else if (k == "starportstockincreaseprob") v.starportStockIncreaseProb = u32;
        else if (k == "starportcostvariationpercent") v.starportCostVariationPercent = u32;
        else if (k == "starportfrigatedelay") v.starportFrigateDelay = u32;
        else if (k == "refineryexplosionoffsetx") v.refineryExplosionOffsetX = std::int32_t(n);
        else if (k == "refineryexplosionoffsety") v.refineryExplosionOffsetY = std::int32_t(n);
        else if (k == "harvesterdrivedistance") v.harvesterDriveDistance = u32;
        else if (k == "repairdrivedistance") v.repairDriveDistance = u32;
        else if (k == "buildingrepairvalue") v.buildingRepairValue = u32;
        else if (k == "unitrepairvalue") v.unitRepairValue = u32;
        else if (k == "singleplayerdelay") v.singlePlayerDelay = u32;
        else if (k == "numberoffremen") v.numberOfFremen = u8;
        else if (k == "sandwormappetite") v.sandWormAppetite = u8;
        else if (k == "sandworminitialsleep") v.sandWormInitialSleep = u8;
        else if (k == "sandwormfedsleep") v.sandWormFedSleep = u8;
        else if (k == "sandwormshotsleep") v.sandWormShotSleep = u8;
        else if (k == "numberofcrates") v.numberOfCrates = u8;
        else if (k == "cratesperplayer") v.cratesPerPlayer = boolOf(value) ? 1 : 0;
        else if (k == "devastatorexplodedelay") v.devastatorExplodeDelay = u8;
        else if (k == "ignoredistance") v.ignoreDistance = u32;
        else if (k == "cratecash") v.crateCash = u32;
        else if (k == "showwarnings") v.showWarnings = boolOf(value) ? 1 : 0;
        else if (k == "deathhandaccuracy") v.deathHandAccuracy = u8;
        else if (k == "infinitespice") { if (missionFile) ext.infiniteSpice = boolOf(value); }
        else if (k == "buildingsalwaysneedprerequisites") ext.buildingsAlwaysNeedPrerequisites = boolOf(value);
        else if (k == "guardmoderadius") ext.guardModeRadius = u32;
        else if (k == "costpercentageeasy") ext.costPercentageEasy = u32;
        else if (k == "costpercentagehard") ext.costPercentageHard = u32;
        else if (k == "buildspeedpercentageeasy") ext.buildSpeedPercentageEasy = u32;
        else if (k == "buildspeedpercentagehard") ext.buildSpeedPercentageHard = u32;
        else if (k == "returncreditstospicestorage") ext.returnCreditsToSpiceStorage = boolOf(value);
        else if (k == "infantryreleaselimit") ext.infantryReleaseLimit = u8;
        else if (k == "infantryreleasechance") ext.infantryReleaseChance = u8;
        else if (k == "uncloakremainingstealthunit") ext.uncloakRemainingStealthUnit = boolOf(value);
        else if (k == "showneutralbecomehostilemsg") ext.showNeutralBecomeHostileMsg = boolOf(value);
        else if (k == "intervalsareoffbyonetick") ext.intervalsAreOffByOneTick = boolOf(value);
        else SDL_Log("Mission rule %s=%s: not supported yet", key.c_str(), value.c_str());
    }
}

std::uint32_t newGameSeed() {
    // Mixed (splitmix64), so starts a moment apart don't begin with similar numbers.
    static std::uint64_t calls = 0;
    std::uint64_t h = (std::uint64_t(std::time(nullptr)) << 24) ^ std::uint64_t(SDL_GetTicksNS()) ^ (++calls << 56);
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    const auto seed = std::uint32_t((h ^ (h >> 31)) & 0x7FFFFFFFu);
    return seed ? seed : 1u;
}

game::Rules rulesOf(const GameData& g) {
    game::Rules r{&g.templates, &g.speed, &g.armour, &g.buildingArt, g.builExp.empty() ? nullptr : &g.builExp, &g.vars,
                  g.circles.empty() ? nullptr : &g.circles, &g.rulesExt};
    if (g.start.seed) r.seed = g.start.seed;
    return r;
}

game::SkirmishSetup skirmishSetupOf(const GameData& g) {
    if (g.start.mp) return game::skirmishSetupOf(*g.start.mp, g.haveTechPos ? &g.techPos : nullptr);
    game::SkirmishSetup s;
    s.techPos = g.haveTechPos ? &g.techPos : nullptr;
    s.playerHouse = g.start.sk.playerHouse;
    s.imperialGuard = g.start.imperialGuardRule == 1;
    s.savedImperialOpponent = g.start.savedImperialOpponent;
    s.aiPlayers = g.start.sk.aiPlayers;
    s.techLevel = g.start.sk.techLevel;
    s.startingCredits = g.start.sk.startingCredits;
    s.unitCount = g.start.sk.unitCount;
    s.worms = g.start.sk.worms;
    s.difficulty = g.start.sk.difficulty;
    s.crates = g.start.sk.crates;
    if (g.start.seed) s.seed = g.start.seed;
    s.playerColor = g.start.sk.playerColor;
    s.playerSpawn = g.start.sk.playerSpawn;
    s.playerTeam = g.start.sk.playerTeam;
    s.sharedStarts = g.start.sharedStarts();  // "Start positions: Shared" (not original; Pirate667, Discord)
    s.readyBases = std::clamp(g.start.readyBasesRule, 0, 3);  // "Ready bases" (not original; game/start_kit.hpp)
    for (int a = 0; a < s.aiPlayers && a < static_cast<int>(g.start.sk.computers.size()); ++a) {
        const SkirmishOptions::Computer& c = g.start.sk.computers[static_cast<std::size_t>(a)];
        s.aiHouses.push_back(c.house);
        s.aiColors.push_back(c.color);
        s.aiTeams.push_back(c.team);
        s.aiDifficulties.push_back(c.difficulty);
        s.aiSpawns.push_back(c.spawn);
        s.aiCredits.push_back(c.credits);
    }
    return s;
}

namespace {

formats::MissionIni loadBuiltinMissionIni(const std::string& ini, const std::string& dataDir, const std::string& stem,
                                          bool downloaded) {
    const auto suffix = campaignTextSuffix();
    if (downloaded && !suffix.empty() && formats::localizedIniPath(ini, suffix).empty()) {
        // Transfers carry the base mission. Use the local translation only when its base INI matches.
        const auto local = formats::findBuiltinMission(dataDir, builtinMissionDirs(), stem);
        const auto translation = formats::localizedIniPath(local.ini, suffix);
        if (!translation.empty()) {
            const auto base = formats::readIni(ini);
            if (!base.empty() && base == formats::readIni(local.ini))
                return formats::parseMissionIni(formats::mergeLocalizedIni(base, formats::readIni(translation)));
        }
    }
    return formats::loadMissionIni(ini, suffix);
}

}  // namespace

formats::MissionIni loadDownloadedMissionIni(const std::string& dataDir, const std::string& overlay, const std::string& map) {
    if (overlay.empty()) return {};
    const auto stem = std::filesystem::path(map).stem().string();
    const auto builtin = formats::findBuiltinMission(dataDir, {formats::overlayCampaignsDir(overlay)}, stem);
    if (builtin.builtin()) return loadBuiltinMissionIni(builtin.ini, dataDir, stem, true);
    const auto missions = formats::missionsDir(formats::overlayDataDir(overlay));
    return formats::loadMissionIni(formats::findGameFile(missions, stem + ".ini"));
}

void stockMapTileset(const std::string& stem, std::string& tileset, std::string& tileAttributes) {
    formats::MisFile m;
    m.tileset = "BLOXBGBS";
    m.tileAttributes = "TILEATR3";
    applyMpTilesetOverride(stem, m);
    tileset = m.tileset;
    tileAttributes = m.tileAttributes;
}

GameData loadGameData(const std::string& dataDir, const GameStart& start) {
    using formats::findGameFile;
    GameData g;
    g.dataDir = dataDir;
    g.start = start;
    const std::string& data = dataDir;
    // Community files received in a multiplayer lobby (GameStart::contentOverlay): the map / mission and its community
    // files (.MIS, .ini, mods folder, colours / players) from the download folder when it has them; the original
    // game's files (rules, tilesets, _SPAWN.MIS, ...) always from the data folder.
    const std::string& ov = start.contentOverlay;
    const bool useOverlay = !ov.empty() && (start.skirmish ? formats::overlayHasMap(ov, start.map) : formats::overlayHasMission(ov, start.map));
    const std::string root = useOverlay ? formats::overlayDataDir(ov) : data;
    if (useOverlay) SDL_Log("Community files from the lobby download: %s", ov.c_str());
    const std::string mapsDir = formats::dataSubdir(root, "maps"), missionsDir = formats::missionsDir(root);
    const std::string dataMapsDir = formats::dataSubdir(data, "maps");
    auto require = [](const std::string& path, const std::string& what) {
        if (path.empty()) throw std::runtime_error(what + " not found");
        return path;
    };

    // Community missions (docs/community-campaigns.md): Missions/<stem>.ini can name a mods
    // folder in CustomCampaignData whose data/ files replace the game's for this mission (the
    // Gruntmods launcher copies them over data/ before the start; we look there first instead).
    const std::string stem = std::filesystem::path(start.map).stem().string();
    // OpenD2K's own missions (not original; formats::findBuiltinMission): <stem>.ini + <stem>.MIS
    // from the app's campaigns folder, on its own <stem>.MAP or over the player's own, unmodified map
    // named by BaseMap=.
    formats::MissionFiles builtin;
    if (!start.skirmish)
        builtin = formats::findBuiltinMission(dataDir, useOverlay ? std::vector<std::string>{formats::overlayCampaignsDir(ov)} : builtinMissionDirs(), stem);
    if (builtin.builtin()) {
        if (builtin.mis.empty()) throw std::runtime_error("built-in mission " + stem + ": " + stem + ".MIS is missing in " + builtin.dir);
        if (builtin.map.empty())
            throw std::runtime_error("map " + (builtin.baseMap.empty() ? stem : builtin.baseMap) + ".MAP not found");
        SDL_Log("Built-in mission %s on %s", builtin.ini.c_str(), builtin.map.c_str());
    }
    formats::MissionIni mi;
    if (builtin.builtin()) {
        mi = loadBuiltinMissionIni(builtin.ini, dataDir, stem, useOverlay);
    } else if (!start.skirmish) {
        mi = formats::loadMissionIni(findGameFile(missionsDir, stem + ".ini"));
    }
    const std::string modsData = formats::missionModsDataDir(root, mi);
    if (!modsData.empty()) SDL_Log("Mission data overrides: %s", modsData.c_str());
    g.modsDataDir = modsData;
    // The 1998 CD's data with the 1.06 rules (GameStart::cdRules106Rule, docs/cd-vs-106.md); never with a mission's
    // mods folder (its own files). Multiplayer: exactly what this machine's rules fingerprint says (formats::cdRules106(),
    // the same test of the same files), so a game never runs other rules than the lobby compared.
    const bool cd106 = (start.mp ? formats::cdRules106() : start.cdRules106Rule == 1) && modsData.empty() && formats::dataIsCd100(data);
    auto dfind = [&](const std::string& sub, const std::string& name) {
        return formats::findOverlayFile(modsData, data, sub, name);
    };

    std::string mapPath = start.mapFile.empty() ? builtin.map : start.mapFile;
    if (mapPath.empty()) mapPath = findGameFile(mapsDir, start.map);
    if (mapPath.empty()) mapPath = findGameFile(missionsDir, start.map);
    // Refuse an unsupported header before loading the grid. Check the decoded
    // dimensions too in case the map was replaced between inspection and load.
    const auto checkMap = [&](int width, int height) {
        if (const auto why = game::mapRefusal(width, height, start.limits); why != game::MapRefusal::None)
            throw std::runtime_error(mapRefusalText(why, width, height, start.limits));
        if (!start.skirmish && game::mapClassOf(width, height) == game::MapClass::Experimental)
            throw std::runtime_error(render::tr("Missions cannot use maps larger than 255 x 255."));
    };
    const auto info = formats::inspectMap(require(mapPath, "map " + start.map), false);
    if (info.width && info.height) checkMap(info.width, info.height);
    const auto map = formats::loadMap(mapPath);
    checkMap(map.width, map.height);

    // The mission file names the tileset and assigns houses to sides. Campaign maps
    // have their own _NAME.MIS / NAME.MIS; skirmish maps share _SPAWN.MIS.
    std::string misPath = builtin.mis;
    if (!start.skirmish && misPath.empty()) {
        misPath = findGameFile(mapsDir, "_" + stem + ".MIS");
        if (misPath.empty()) misPath = findGameFile(missionsDir, stem + ".MIS");
        if (misPath.empty()) misPath = findGameFile(missionsDir, "_" + stem + ".MIS");  // Gruntmods missions
    }
    if (misPath.empty()) misPath = findGameFile(dataMapsDir, "_SPAWN.MIS");
    // The original game (1.0 CD, 1.06) has no _SPAWN.MIS (a community-patch file): its skirmish reads
    // _PRAC.MIS (the "prac" mission data, Game__LoadMap's GameType 1 / network branch), which the
    // Gruntmods _SPAWN.MIS copies apart from a leftover timer and events.
    if (misPath.empty()) misPath = findGameFile(dataMapsDir, "_PRAC.MIS");
    formats::MisFile mis;
    if (cd106 && start.skirmish && upper(std::filesystem::path(misPath).filename().string()) == "_PRAC.MIS") {
        // The CD has no _SPAWN.MIS: Gruntmods' skirmish mission from _PRAC.MIS + the table (formats/rules106.hpp).
        const auto spawn = formats::rules106::spawnMisFromPrac(formats::readFile(misPath));
        mis = spawn.empty() ? formats::loadMis(misPath) : formats::parseMis(spawn);
    } else {
        mis = formats::loadMis(require(misPath, "mission file"));
    }
    SDL_Log("Mission: %s", misPath.c_str());
    if (start.skirmish) {
        applyMpTilesetOverride(stem, mis);
        // A community map with start positions (a campaign map played in multiplayer) takes its tileset and
        // TILEATR from its own mission file (net lobby "community maps", docs/multiplayer.md).
        // A user map (an overlay: a lobby download or the editor's package) takes it from its own mission file in a
        // single-player skirmish too (docs/map-editor.md "Playing user maps"); maps of the data folder as before.
        if (start.mp || useOverlay) {
            if (const std::string src = formats::communityMapMis(root, start.map); !src.empty()) {
                const auto own = formats::loadMis(src);
                mis.tileset = own.tileset;
                mis.tileAttributes = own.tileAttributes;
            }
        }
    }

    g.tilesetName = start.tileset.empty() ? mis.tileset + ".R16" : start.tileset;
    if (upper(std::filesystem::path(g.tilesetName).stem().string()) == "BLOXXMAS") {
        // LoadTileset 0x462d10: "bloxxmas" (strcmpi) is always read from the 8-bit .R8 and
        // converted to 16 bpp through bin\Palette.bin, even when a .R16 exists.
        g.tilesetName = "BLOXXMAS.R8";
        g.tiles = loadXmasTileset(require(dfind("", "BLOXXMAS.R8"), "tileset BLOXXMAS.R8"),
                                  require(dfind("bin", "PALETTE.BIN"), "bin/Palette.bin"));
    } else {
        g.tiles = formats::loadR16(require(dfind("", g.tilesetName), "tileset " + g.tilesetName));
    }
    const std::string spritesPath = require(dfind("", "DATA.R16"), "DATA.R16");
    const std::string templatesPath = require(dfind("bin", "Templates.bin"), "Templates.bin");
    g.sprites = formats::loadR16(spritesPath);
    g.templates = formats::loadTemplates(templatesPath);
    g.tileData = formats::loadTileData(require(dfind("bin", "TILEDATA.BIN"), "TILEDATA.BIN"));
    if (cd106 && formats::rules106::isCdTemplates(g.templates.bin)) {
        namespace r106 = formats::rules106;
        const formats::Templates cd = g.templates;
        r106::applyTemplates(g.templates);
        if (r106::fnv1a(r106::tileDataBytes(g.tileData)) == r106::kCdTileData) r106::applyTileData(g.tileData);
        g.sprites = renumberCdSprites(g.sprites, cd, g.templates, g.standInFrames);
        g.cdRules106 = true;
        SDL_Log("Game rules: the 1998 CD's data (1.00) played with the 1.06 rules (docs/cd-vs-106.md); %zu stand-in frames",
                g.standInFrames.size());
    }
    // [Data] ColoursFile=: CustomCampaignData/<folder>/Colours/<file> replaces bin/COLOURS.BIN.
    std::string coloursPath;
    if (!mi.coloursFile.empty()) {
        const std::string dir = formats::customCampaignDir(root, mi.campaignFolder);
        const std::string cdir = dir.empty() ? std::string() : findGameFile(dir, "Colours");
        if (!cdir.empty()) coloursPath = findGameFile(cdir, mi.coloursFile);
        if (coloursPath.empty()) SDL_Log("ColoursFile %s not found", mi.coloursFile.c_str());
    }
    if (coloursPath.empty()) coloursPath = dfind("bin", "COLOURS.BIN");
    g.colours = formats::loadColours(require(coloursPath, "COLOURS.BIN"));
    g.speed = formats::loadSpeed(require(dfind("bin", "SPEED.BIN"), "SPEED.BIN"));
    g.armour = formats::loadArmour(require(dfind("bin", "ARMOUR.BIN"), "ARMOUR.BIN"));
    const std::string atrName = mis.tileAttributes + ".BIN";
    const std::string tileAtrPath = require(dfind("bin", atrName), atrName);
    g.tileAtr = formats::loadTileAtr(tileAtrPath);
    const char* modArtEnv = std::getenv("D2K_MOD_ART");  // "0": off (A/B checks), "1": list the types / frames
    if ((!modsData.empty() || formats::userMods()->appliesTo(data)) && !(modArtEnv && modArtEnv[0] == '0')) {
        // Community art (render/mod_art.hpp): the mods folder's files compared with the base install's.
        auto base = [&](const std::string& sub, const std::string& name) {
            // The comparison side must always be the unmodified installation.
            return formats::findFileNoCase(sub.empty() ? data : formats::dataSubdir(data, sub), name);
        };
        render::ModArtInput in;
        in.sprites = &g.sprites;
        in.spritesPath = spritesPath;
        in.baseSpritesPath = base("", "DATA.R16");
        in.templates = &g.templates;
        in.templatesPath = templatesPath;
        in.baseTemplatesPath = base("bin", "Templates.bin");
        in.tiles = &g.tiles;
        in.tilesetStem = std::filesystem::path(g.tilesetName).stem().string();
        in.tilesPath = dfind("", g.tilesetName);
        in.baseTilesPath = base("", g.tilesetName);
        in.tilesConverted = g.tilesetName == "BLOXXMAS.R8";
        in.tileAtrFromMod = tileAtrPath != base("bin", atrName);
        g.modArt = render::analyseModArt(in);
        if (g.modArt.active) {
            SDL_Log("%s", g.modArt.summary.c_str());
            if (modArtEnv && modArtEnv[0] == '1') {
                for (const auto& t : g.modArt.ownTypes) SDL_Log("Mod art: %s", t.c_str());
                std::string ranges;  // the campaign's own frames, as ranges
                const int n = int(g.modArt.frameSource.size());
                for (int i = 0; i < n; ++i) {
                    if (!g.modArt.ownFrame(i)) continue;
                    int j = i;
                    while (j + 1 < n && g.modArt.ownFrame(j + 1)) ++j;
                    ranges += " " + std::to_string(i) + (j > i ? "-" + std::to_string(j) : std::string());
                    i = j;
                }
                if (!ranges.empty()) SDL_Log("Mod art: own frames%s", ranges.c_str());
            }
        }
        else if (in.tileAtrFromMod) SDL_Log("Mod art: none; terrain: campaign %s (designed terrain follows its flags)", atrName.c_str());
    }
    g.mission = mis;
    // [Basic] TextUib=: the mission's string table instead of Text.UIB (spawn.ini TextUib).
    std::string textPath = mi.textUib.empty() ? std::string() : dfind("UI_DATA", mi.textUib);
    if (!mi.textUib.empty() && textPath.empty()) SDL_Log("TextUib %s not found", mi.textUib.c_str());
    if (textPath.empty()) textPath = dfind("UI_DATA", "Text.UIB");
    // The active language's values merged in by key (platform/language.hpp).
    if (!textPath.empty()) g.text = loadGameText(data, textPath);
    // Sidebar art: UI_ENG.R16, or the language's ui_<lng>.r16 (Setup__LoadUI_LanguageFile 0x460ec0).
    {
        std::string ui = formats::findOverlayFile(modsData, {}, "", "UI_ENG.R16");
        if (ui.empty()) ui = uiR16Path(data);
        if (!ui.empty()) {
            g.ui = formats::loadR16(ui, formats::R16Layout::Ui);
            // Spelling errors drawn into the original art (ui_SPA.r16 "COMPLIDA"), corrected in memory.
            if (const int n = formats::fixUiArt(g.ui)) SDL_Log("UI art: %d spelling fix(es) applied", n);
        }
    }
    (void)require(dfind("", "FONT.FNT"), "FONT.FNT");
    g.font = loadGameFont(data, false, modsData);
    if (auto p = dfind("", "UIBB.R16"); !p.empty()) {
        g.uibb = formats::readFile(p);
        if (g.uibb.size() < 640u * 400u * 2u) g.uibb.clear();
    }
    try {
        const auto fnt = dfind("", "FONTCOL.FNT"), fpl = dfind("", "FONTCOL.FPL");
        if (!fnt.empty() && !fpl.empty()) {
            g.fontCol = loadGameFont(data, true, modsData);
            g.fontColPalette = formats::loadFontPalette(fpl);
            g.haveFontCol = true;
        }
    } catch (const std::exception& e) {
        SDL_Log("FONTCOL: %s", e.what());
    }
    g.map = map;
    g.scenario = game::buildScenario(map, mis, g.templates, g.tileData);
    if (const std::string p = dfind("bin", "BUILEXP.BIN"); !p.empty()) g.builExp = formats::readFile(p);
    if (const std::string p = dfind("bin", "VARS.BIN"); !p.empty()) g.vars = formats::loadVars(p);
    const auto mods = formats::userMods();
    const auto modRules = mods->appliesTo(data) ? mods->replacement("rules.ini") : std::string();
    if ((!start.skirmish && mi.present) || !modRules.empty()) {
        // LoadRulesFromMap (1.06p rules.ini.c): VARS.BIN, then the game folder's rules.ini
        // [Vars], then the mission .ini [Vars] (InfiniteSpice only from the mission).
        const auto rootIni = formats::readIni(modRules.empty() ? formats::findFileNoCase(gameFolder(dataDir), "rules.ini") : modRules);
        if (const formats::IniSection* v = formats::iniSection(rootIni, "Vars")) applyMissionVars(*v, g.vars, g.rulesExt, false);
    }
    if (!start.skirmish && mi.present) {
        applyMissionVars(mi.vars, g.vars, g.rulesExt, true);
        // In-game strings are bytes of the active code page (like the game's text table): the
        // .ini's own code page converted (formats/language.hpp recode).
        const int cp = formats::lang::activeCodepage();
        for (const auto& [k, v] : mi.text) g.missionText[k] = formats::lang::recode(v, mi.codepage, cp);
        for (int i = 0; i < 8; ++i) g.sideNames[std::size_t(i)] = formats::lang::recode(mi.sides[std::size_t(i)], mi.codepage, cp);
        if (!mi.playersFile.empty()) {
            const std::string dir = formats::customCampaignDir(root, mi.campaignFolder);
            const std::string pdir = dir.empty() ? std::string() : findGameFile(dir, "Players");
            const std::string pf = pdir.empty() ? std::string() : findGameFile(pdir, mi.playersFile);
            if (!pf.empty()) {
                const auto names = formats::loadPlayersFile(pf);
                for (int i = 0; i < 8; ++i)
                    if (!names[std::size_t(i)].empty())
                        g.sideNames[std::size_t(i)] = formats::lang::recode(names[std::size_t(i)], formats::lang::kUtf8, cp);
            }
        }
    }
    if (const std::string p = dfind("bin", "CIRCLES.BIN"); !p.empty()) g.circles = formats::readFile(p);
    if (const std::string p = dfind("bin", "TECHPOS.BIN"); !p.empty()) {
        g.techPos = formats::loadTechPos(p);
        g.haveTechPos = true;
        if (g.cdRules106 && formats::rules106::fnv1a(formats::rules106::techPosBytes(g.techPos)) == formats::rules106::kCdTechPos)
            formats::rules106::applyTechPos(g.techPos);
    }
    // The campaign player's side (Harkonnen missions use side 1, Ordos side 2): "SideId=" in the
    // mission's .ini next to the map. Skirmish: the local player is side 0.
    std::string iniMusic;
    if (!start.skirmish && mi.present) {
        if (mi.sideId >= 0) g.playerSide = mi.sideId & 7;
    } else if (!start.skirmish && !builtin.builtin() && formats::originalCampaignHouse(stem) >= 0) {
        // An original install without the Gruntmods .ini: the house letter is the player's side.
        g.playerSide = formats::originalCampaignHouse(stem);
    }
    if (!start.skirmish && mi.present) {
        // "Music=NAME.AUD": a community-patch extension of the mission .ini (music-func.c).
        iniMusic = mi.music;
        if (const auto dot = iniMusic.rfind('.'); dot != std::string::npos) iniMusic.resize(dot);
    }
    g.missionSide = g.playerSide;
    // The mission's music stays the one of its own side (campaign.uib by mission and house).
    g.musicTrack = missionMusic(dataDir, stem, start.skirmish, g.playerSide);
    // Play as any side (not original): the human takes the chosen side; World gets missionSide
    // as its script side (AI swap + outcome rules, docs/play-as.md).
    if (!start.skirmish && start.playAsSide >= 0 && start.playAsSide < game::kMaxSides) {
        g.playerSide = start.playAsSide;
        SDL_Log("Play as side %d (house %d) instead of side %d", g.playerSide, int(g.mission.houseId[g.playerSide]),
                g.missionSide);
    }
    g.campaignMusic = !start.skirmish;
    if (!iniMusic.empty()) g.musicTrack = iniMusic;
    // Building art: [base][normal 0..N-1][damaged ...] per art (re/notes/rendering.md §3).
    const auto& T = g.templates;
    const int artCount = T.bin.buildingArtCount;  // (packed struct: copy before std::min)
    const int arts = std::min(artCount, static_cast<int>(T.buildingArtFirstFrame.size()));
    g.buildingArt.base.resize(static_cast<std::size_t>(arts));
    g.buildingArt.normal.resize(static_cast<std::size_t>(arts) * 32);
    auto sizeOf = [&](int frame) {
        game::ArtSize a;
        if (frame >= 0 && frame < static_cast<int>(g.sprites.frames.size()) && !g.sprites.frames[frame].empty()) {
            a.height = static_cast<std::uint8_t>(g.sprites.frames[frame].frameHeight);
            a.width = static_cast<std::uint8_t>(g.sprites.frames[frame].frameWidth);
            a.yoff = g.sprites.frames[frame].y;
        }
        return a;
    };
    for (int art = 0; art < arts; ++art) {
        const int first = T.buildingArtFirstFrame[art];
        g.buildingArt.base[art] = sizeOf(first);
        const int dirs = T.bin.buildingArtDirections[art];
        const int n = std::min(32, dirs);
        for (int i = 0; i < n; ++i) g.buildingArt.normal[static_cast<std::size_t>(art) * 32 + i] = sizeOf(first + 1 + i);
    }
    return g;
}

std::vector<int> yourHouseChoices(int own) {
    if (own < 0 || own > 2) return {};
    std::vector<int> v{own};
    for (int h = 0; h < 3; ++h)
        if (h != own) v.push_back(h);
    return v;
}

const char* houseName(int house) {
    static const char* const kNames[8] = {"Atreides", "Harkonnen", "Ordos",     "Emperor",
                                          "Fremen",   "Smugglers", "Mercenaries", "Sandworm"};
    return house >= 0 && house < 8 ? kNames[house] : "?";
}

std::vector<PlayAsOption> playAsOptions(const std::string& dataDir, const std::string& map, const std::string& overlay) {
    using formats::findGameFile;
    std::vector<PlayAsOption> out;
    try {
        const auto& root = overlay.empty() ? dataDir : formats::overlayDataDir(overlay);
        const std::string mapsDir = formats::dataSubdir(root, "maps"), missionsDir = formats::missionsDir(root);
        const std::string stem = std::filesystem::path(map).stem().string();
        // OpenD2K's own missions are written for one side: no choice.
        if (overlay.empty() && formats::findBuiltinMission(dataDir, builtinMissionDirs(), stem).builtin()) return out;
        std::string mapPath = findGameFile(mapsDir, map);
        if (mapPath.empty()) mapPath = findGameFile(missionsDir, map);
        // (the same .MIS search as loadGameData; no _SPAWN.MIS fallback: campaign-style missions only)
        std::string misPath = findGameFile(mapsDir, "_" + stem + ".MIS");
        if (misPath.empty()) misPath = findGameFile(missionsDir, stem + ".MIS");
        if (misPath.empty()) misPath = findGameFile(missionsDir, "_" + stem + ".MIS");
        const std::string tdPath = findGameFile(formats::dataSubdir(dataDir, "bin"), "TILEDATA.BIN");
        if (mapPath.empty() || misPath.empty() || tdPath.empty()) return out;
        const formats::MissionIni mi = formats::loadMissionIni(findGameFile(missionsDir, stem + ".ini"));
        const int own = mi.present && mi.sideId >= 0 ? (mi.sideId & 7) : std::max(formats::originalCampaignHouse(stem), 0);
        const auto mis = formats::loadMis(misPath);
        const auto counts = game::sideObjectCounts(formats::loadMap(mapPath), formats::loadTileData(tdPath));
        for (int s = 0; s < game::kMaxSides; ++s) {
            const int house = mis.houseId[std::size_t(s)];
            if (s != own && (counts[std::size_t(s)] == 0 || house == 7)) continue;  // nothing there / sandworms
            PlayAsOption o{s, house, counts[std::size_t(s)], s == own};
            if (s == own) out.insert(out.begin(), o);
            else out.push_back(o);
        }
    } catch (const std::exception& e) {
        SDL_Log("Play as: %s: %s", map.c_str(), e.what());
        out.clear();
    }
    return out;
}

}  // namespace d2k::platform
