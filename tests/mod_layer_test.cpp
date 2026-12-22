// User mods. These tests run inside game_test and need no original data.
#include "formats/content_manifest.hpp"
#include "formats/io.hpp"
#include "formats/mission_ini.hpp"
#include "formats/mod_layer.hpp"
#include "platform/mod_audio.hpp"
#include "platform/mod_order.hpp"
#include "game/savegame.hpp"
#include "net/handshake.hpp"
#include "net/lobby.hpp"
#include "net/loopback.hpp"
#include "net/protocol.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

using namespace d2k::formats;

namespace {
namespace fs = std::filesystem;
int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (0)

struct Tree {
    fs::path home = fs::temp_directory_path() / ("d2k-mods-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path mods = home / "mods", data = home / "install/data";
    Tree() {
        put("install/data/bin/VARS.BIN","default");
        put("install/data/Maps/old.MAP","map");
        put("install/data/maps2/old.MAP","other");
        put("install/data/Maps/_SPAWN.MIS","mission");
        put("mods/Fx/mod.ini","[Mod]\nName=Storm FX\nVersion=2\nAuthor=X\nUrl=https://example.invalid\n");
        put("mods/Fx/DATA/GameSfx/pop.wav","audio");
        put("mods/Red/MOD.ini","name=Red Planet\nkind=cosmetic\nversion=1.2\n");
        put("mods/Red/data/GAMESFX/POP.ogg","alternative");
        put("mods/Red/data/Bin/vars.bin","red");
        put("mods/Blue/mod.ini","[Mod]\nName=Blue\n");
        put("mods/Blue/data/bin/VARS.bin","blue");
        put("mods/Maps/mod.ini","name=Maps\n");
        put("mods/Maps/data/MAPS/Old.map","new map");
        put("mods/Maps/data/maps/extra.map","additional");
        put("mods/Maps/data/Missions/new.ini","[Basic]\nName=Fresh\n");
        put("mods/Loose/data/bin/VARS.BIN","disabled");
        put("mission/data/bin/Vars.bin","mission");
    }
    void put(const std::string& rel, const std::string& bytes) const {
        auto path = home / rel;
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out << bytes;
        CHECK(out.good());
    }
    void enable(std::vector<std::string> folders) const {
        setUserMods(std::make_shared<ModLayer>(data.string(), mods.string(), folders));
    }
    ~Tree() {
        setUserMods({});
        std::error_code ec;
        fs::remove_all(home, ec);
    }
};
std::string bytes(const std::string& p) {
    if (p.empty()) return {};
    const auto b = readFile(p);
    return {b.begin(), b.end()};
}

void priorityAndSafety() {
    Tree t;
    t.enable({"red","Blue","Red","missing","../install"});
    auto layer = userMods();
    CHECK(layer->mods().size() == 2);
    CHECK(bytes(layer->resolve("DaTa/bIN/VARS.BIN")) == "red");
    CHECK(bytes(layer->resolve("data/bin/vars.bin",(t.home / "mission/data").string())) == "mission");
    CHECK(bytes(findOverlayFile("", t.data.string(), "bin", "VARS.BIN")) == "red");
    CHECK(bytes(findOverlayFile((t.home / "mission/data").string(), t.data.string(), "bin", "VARS.BIN")) == "mission");
    CHECK(bytes(findFileNoCase((t.data / "bin").string(),"VARS.BIN")) == "default");
    CHECK(bytes(layer->resolve("data/maps2/OLD.MAP")) == "other");
    for (const char* rel : {"", "/", "..", "data/bin/../bin/VARS.BIN", "/data/bin/vars.bin", "data\\..\\secret",
                            "C:\\data\\bin\\VARS.BIN", "//server/data", "data//bin/vars.bin", "./data", "data/bin/a:b"})
        CHECK(layer->resolve(rel).empty());
    t.enable({"Blue","Red"});
    CHECK(bytes(findOverlayFile("", t.data.string(), "bin", "VARS.BIN")) == "blue");
    t.enable({});
    CHECK(bytes(findOverlayFile("", t.data.string(), "bin", "VARS.BIN")) == "default");

    // A symlink up to a different mod must not become a data source, even via a parent folder.
    std::error_code ec;
    fs::create_directory_symlink(t.mods / "Red/data/Bin", t.mods / "Fx/DATA/bin", ec);
    if (!ec) {
        fs::create_symlink(t.mods / "Red/data/Bin/vars.bin", t.mods / "Fx/DATA/items.r16", ec);
        CHECK(!ec);
        fs::create_directory_symlink(t.mods / "Red", t.mods / "Alias", ec);
        CHECK(!ec);
        t.enable({"Alias","Fx"});
        CHECK(bytes(userMods()->resolve("data/bin/VARS.BIN")) == "default");
        CHECK(userMods()->resolve("data/items.r16").empty());
    }
}

void classificationAndIdentity() {
    Tree t;
    const auto installed = installedMods(t.mods.string());
    CHECK(installed.size() == 4);
    t.enable({"Fx","Maps","Red"});
    const auto active = userMods();
    const auto& mods = active->mods();
    if (mods.size() != 3) { CHECK(false); return; }
    CHECK(mods[0].kind == ModKind::Cosmetic);
    CHECK(mods[0].name == "Storm FX" && mods[0].version == "2" && mods[0].author == "X");
    CHECK(mods[1].kind == ModKind::Content);
    CHECK(mods[2].kind == ModKind::Rules && mods[2].name == "Red Planet");
    CHECK(modConflicts(mods[0], mods[2]) == 1);  // same sample, different encoding
    CHECK(modConflicts(mods[0], mods[1]) == 0);
    CHECK(bytes(active->resolve("data/gamesfx/pop.aud")) == "audio");
    CHECK(active->stamps().size() == 2);
    CHECK(active->rulesLabel().find("Red Planet 1.2") != std::string::npos);
    CHECK(active->rulesLabel().find("Storm FX") == std::string::npos);
    CHECK(active->rulesLabel().find("Maps") == std::string::npos);
    t.enable({"Red","Fx","Maps"});
    CHECK(bytes(userMods()->resolve("data/gamesfx/pop.aud")) == "alternative");
    t.put("mods/Red/data/Bin/vars.bin","set");
    t.enable({"Fx","Maps","Red"});
    CHECK(active->stamps() != userMods()->stamps());
    CHECK(userMods()->stamps().size() == 2);
}

void soundFormats() {
    Tree t;
    // 2 stereo PCM frames, L/R = 17/-17 and 33/-33, no device or game installation.
    const std::uint8_t wav[] = {
        'R','I','F','F',44,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,
        0x44,0xac,0,0, 0x10,0xb1,2,0,4,0,16,0,'d','a','t','a',8,0,0,0,
        17,0,239,255,33,0,223,255};
    t.put("mods/Fx/DATA/GameSfx/pop.wav", std::string(reinterpret_cast<const char*>(wav), sizeof wav));
    t.enable({"Fx"});
    t.put("mods/Red/data/GAMESFXEng/near.ogg", "speech");
    t.put("mods/Fx/data/Gamesfx/NEAR.wav", "effect");
    t.enable({"Fx","Red"});
    const std::vector<std::string> candidates{"data/GamesfxEng/near.aud", "data/Gamesfx/near.aud"};
    CHECK(bytes(userMods()->preferred(candidates)) == "effect");
    t.enable({"Red","Fx"});
    CHECK(bytes(userMods()->preferred(candidates)) == "speech");
    t.enable({"Fx"});
    auto clip = d2k::platform::loadSoundFile(userMods()->resolve("data/gamesfx/pop.aud"));
    CHECK(clip.sampleRate == 44100 && clip.channels == 2);
    CHECK(clip.samples == std::vector<std::int16_t>({17,-17,33,-33}));
    for (const char* name : {"broken.wav", "bad.OGG", "program.exe"}) {
        t.put(name, "invalid");
        bool refused = false;
        try { (void)d2k::platform::loadSoundFile((t.home / name).string()); }
        catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
}

void communityMission() {
    Tree t;
    t.put("mods/North/mod.ini","Name=North\n");
    t.put("mods/North/data/Missions/new.ini","[Basic]\nName=North\n[Data]\nCampaignFolder=Vale\nModsFolder=One\n");
    t.put("mods/North/data/Missions/new.MIS","script");
    t.put("mods/North/data/Missions/new.MAP","custom");
    t.put("mods/North/CustomCampaignData/Vale/One/data/BLOX.R16","north");
    t.put("mods/North/data/BLOX.r16","ordinary");
    t.enable({"North","Maps"});
    auto d = t.data.string();
    auto mi = loadMissionIni(findGameFile(missionsDir(d),"New.ini"));
    CHECK(mi.name == "North");
    const auto own = missionModsDataDir(d, mi);
    CHECK(!own.empty());
    CHECK(bytes(findOverlayFile(own, d, "", "BLOX.R16")) == "north");
    auto m = missionContent(d, {}, "new.MAP", "Vale");
    CHECK(m.complete);
    bool found = false;
    for (const auto& f : m.files)
        if (f.name == "mods/blox.r16") found = f.present && bytes(f.path) == "north";
    CHECK(found);
    t.put("incoming/data/Missions/new.MAP","lobby");
    t.put("incoming/data/Missions/new.MIS","incoming");
    auto received = missionContent(d, {}, "new.MAP", "Vale", (t.home / "incoming").string());
    CHECK(received.complete && received.files.size() >= 3 && bytes(received.files[1].path) == "lobby");
    mi.campaignFolder = "..";
    CHECK(missionModsDataDir(d, mi).empty());
}

// An existing mission's private files win. A mod supplying another part of that
// same campaign must not hide them or make the transfer describe a different set.
void mixedCampaignFiles() {
    Tree t;
    t.put("install/data/Missions/valley.ini","[Basic]\nName=Crossing\n[Data]\nCampaignFolder=Vale\nModsFolder=One\n");
    t.put("install/data/Missions/valley.MIS","script");
    t.put("install/data/Missions/valley.MAP","map");
    t.put("install/CustomCampaignData/Vale/One/data/BLOX.R16","installed");
    t.put("install/CustomCampaignData/Vale/One/data/Music/first.AUD","first");
    t.put("mods/More/mod.ini","Name=Extras\n");
    t.put("mods/More/CustomCampaignData/Vale/One/data/BLOX.R16","shadow");
    t.put("mods/More/CustomCampaignData/Vale/One/data/Music/second.AUD","second");
    t.put("mods/More/CustomCampaignData/Vale/One/data/UI_ENG.R16","new ui");
    t.put("mods/More/data/BLOX.R16","ordinary");
    t.enable({"More"});
    const auto d = t.data.string();
    const auto mi = loadMissionIni(findGameFile(missionsDir(d),"valley.ini"));
    const auto own = missionModsDataDir(d, mi);
    CHECK(!own.empty());
    CHECK(bytes(findOverlayFile(own, d, "", "BLOX.R16")) == "installed");
    CHECK(bytes(findOverlayFile(own, d, "", "UI_ENG.R16")) == "new ui");
    CHECK(bytes(findGameFile(own, "BLOX.R16")) == "installed");
    CHECK(bytes(findGameFile(own, "UI_ENG.R16")) == "new ui");
    CHECK(bytes(findGameFile(d, "BLOX.R16")) == "ordinary");
    std::set<std::string> music;
    forEachGameEntry(dataSubdir(own, "Music"), [&](const fs::directory_entry& e) { music.insert(bytes(e.path().string())); });
    CHECK(music == std::set<std::string>({"first", "second"}));
    std::map<std::string, std::string> sent;
    const auto m = missionContent(d, {}, "valley.MAP", "Vale");
    for (const auto& f : m.files)
        if (f.name.starts_with("mods/")) {
            CHECK(f.origin == ContentOrigin::Community && f.present);
            CHECK(sent.emplace(f.name, bytes(f.path)).second);
        }
    CHECK(sent.size() == 4);
    CHECK(sent["mods/blox.r16"] == "installed");
    CHECK(sent["mods/music/first.aud"] == "first");
    CHECK(sent["mods/music/second.aud"] == "second");
    CHECK(sent["mods/ui_eng.r16"] == "new ui");
}

void partialFolders() {
    Tree t;
    t.put("install/data/Missions/new.fre.ini", "local");
    t.put("mods/Other/mod.ini", "name=Other\n");
    t.put("mods/Other/data/Missions/next.MIS", "another");
    t.put("mods/Other/data/bin/experimental", "new rule");
    t.put("mods/Other/data/bin/bad.exe", "program");
    t.put("mods/Other/data/bin/evil.cmd", "script");
    t.put("mods/Other/data/UI_DATA/win.dll", "library");
    t.put("mods/Other/data/UI_DATA/sound.lua", "code");
    t.put("mods/Other/data/rules.ini", "overlay");
    t.enable({"Maps","Other"});
    const auto layer = userMods();
    const auto f = layer->resolve("data/Missions/new.ini");
    CHECK(!f.empty());
    const auto dir = fs::path(f).parent_path().string();
    CHECK(bytes(findGameFile(dir, "new.FRE.ini")) == "local");
    CHECK(bytes(findGameFile(dir, "next.mis")) == "another");
    CHECK(bytes(layer->replacement("rules.ini")) == "overlay");
    CHECK(bytes(layer->replacement("data/bin/experimental")) == "new rule");
    for (const auto* key : {"data/bin/bad.exe","data/bin/evil.cmd","data/ui_data/win.dll","data/ui_data/sound.lua"})
        CHECK(layer->replacement(key).empty());
    // Replacing a folder or file after the initial scan must not allow a link to escape the mod.
    std::error_code ec;
    fs::remove(f, ec);
    fs::create_symlink(t.data / "Maps/old.MAP", f, ec);
    if (!ec) CHECK(layer->replacement("data/missions/new.ini").empty());
}

void saveCompatibility() {
    using namespace d2k::game;
    Tree t;
    t.enable({"Fx", "Maps", "Red", "Blue"});
    SaveMeta meta;
    meta.name = "Current campaign";
    meta.mods = userMods()->stamps();
    auto file = writeCampaignSaveFile(meta);
    std::span<const std::uint8_t> world;
    auto loaded = readSaveFile(file, world);
    CHECK(world.empty() && loaded.name == meta.name);
    CHECK(loaded.mods == meta.mods && readSaveMeta(file).mods.size() == 3);
    CHECK(loaded.mods[0].kind == ModKind::Content && loaded.mods[1].version == "1.2");
    t.enable({"Maps", "Red", "Blue"});
    CHECK(compareMods(loaded.mods, userMods()->stamps()) == ModChange::None);  // cosmetic
    t.enable({"Red", "Blue"});
    CHECK(compareMods(loaded.mods, userMods()->stamps()) == ModChange::Content);
    t.enable({"Blue", "Maps", "Red"});
    CHECK(compareMods(loaded.mods, userMods()->stamps()) == ModChange::Rules);  // priority
    t.enable({"Maps", "Red"});
    CHECK(compareMods(loaded.mods, userMods()->stamps()) == ModChange::Rules);
    t.put("mods/Red/data/Bin/vars.bin","changed");
    t.enable({"Maps", "Red", "Blue"});
    CHECK(compareMods(loaded.mods, userMods()->stamps()) == ModChange::Rules);
    CHECK(compareMods({}, userMods()->stamps()) == ModChange::Rules);
    // A forged file count, even in a slot preview, must be refused without allocating.
    const std::string tag = "MODS";
    auto where = std::search(file.begin(), file.end(), tag.begin(), tag.end());
    CHECK(where != file.end());
    if (where != file.end()) {
        std::fill(where + 4, where + 8, 255);
        bool refused = false;
        try { (void)readSaveMeta(file); }
        catch (const SaveError&) { refused = true; }
        CHECK(refused);
    }
    meta.mods.clear();
    meta.skirmish = true;
    meta.readyBases = 1;
    auto clean = writeCampaignSaveFile(meta);
    clean[8] = 35;  // 0.0.7 header, the same metadata up to KIT1
    CHECK(readSaveMeta(clean).mods.empty() && readSaveMeta(clean).readyBases == 1);
    meta.mods = loaded.mods;
    auto both = readSaveMeta(writeCampaignSaveFile(meta));
    CHECK(both.mods == loaded.mods && both.readyBases == 1);
}

void effectiveFiles() {
    Tree t;
    const std::string d = t.data.string();
    const auto base = rulesFingerprint(d);
    const auto before = skirmishContent(d,"OLD.map").fingerprint();
    t.enable({"Fx"});
    CHECK(rulesFingerprint(d) == base);
    CHECK(skirmishContent(d,"OLD.map").fingerprint() == before);
    t.enable({"Maps","Fx"});
    CHECK(rulesFingerprint(d) == base);
    CHECK(skirmishContent(d,"OLD.map").fingerprint() != before);
    CHECK(bytes(findDataMap(d,"OLD.MAP")) == "new map");
    CHECK(bytes(findDataMap(d,"extra.MAP")) == "additional");
    auto extra = skirmishContent(d,"extra.MAP");
    CHECK(extra.complete && extra.files.size() >= 2 && extra.files[1].dest == "data/maps/extra.map");
    // Installers can preserve timestamps, and some external drives have a coarse clock.
    // Refresh must also invalidate same-size replacements in the lobby's file hash cache.
    const auto mapFile = t.mods / "Maps/data/maps/extra.map";
    const auto beforeWrite = fs::last_write_time(mapFile);
    t.put("mods/Maps/data/maps/extra.map","overridden");
    fs::last_write_time(mapFile, beforeWrite);
    t.enable({"Maps"});
    CHECK(skirmishContent(d,"extra.MAP").fingerprint() != extra.fingerprint());
    CHECK(loadMissionIni(findGameFile(missionsDir(d),"New.ini")).name == "Fresh");
    std::set<std::string> maps;
    forEachGameEntry(t.data / "Maps", [&](const fs::directory_entry& e) { maps.insert(e.path().filename().string()); });
    CHECK(maps.size() == 3 && maps.count("Old.map") && maps.count("extra.map"));
    t.enable({"Red"});
    const auto red = rulesFingerprint(d);
    CHECK(red != base);
    t.enable({"Fx","Red"});
    CHECK(rulesFingerprint(d) == red);
    t.enable({"Blue","Red"});
    CHECK(rulesFingerprint(d) != red);
    t.put("mods/Ini/mod.ini","Name=Harvest\n");
    t.put("mods/Ini/RULES.INI","[Vars]\nHarvestBlobValue=10\n");
    t.enable({"Ini"});
    CHECK(rulesFingerprint(d) != base);
    t.put("mods/Future/mod.ini","Name=Future\n");
    t.put("mods/Future/data/BIN/tileatr99.BIN","new tiles");
    t.enable({"Future"});
    CHECK(rulesFingerprint(d) != base);
    t.enable({});
    CHECK(rulesFingerprint(d) == base);
    CHECK(skirmishContent(d,"OLD.map").fingerprint() == before);
}
void modMenuOrder() {
    using namespace d2k::platform;
    Tree t;
    ModOrder order;
    order.reset(installedMods(t.mods.string()), {"rED", "FX", "Offline", "red"});
    CHECK(order.enabled() == std::vector<std::string>({"Red", "Fx", "Offline"}));
    CHECK(order.rows[0].info.name == "Red Planet" && order.rows[1].info.name == "Storm FX");
    CHECK(order.rows[2].missing && order.rows[2].conflicts.empty());
    CHECK(order.rows[1].conflicts.size() == 1 && order.rows[1].conflicts.at(0) == 1);
    CHECK(order.rows[0].conflicts.at(1) == 1);
    CHECK(!order.move(0, -1) && !order.move(500, 1));
    CHECK(order.move(1, -1));
    CHECK(order.enabled() == std::vector<std::string>({"Fx", "Red", "Offline"}));
    CHECK(order.rows[0].conflicts.at(1) == 1);
    CHECK(order.toggle(0));
    CHECK(order.rows[0].conflicts.empty() && order.rows[1].conflicts.empty());
    CHECK(order.toggle(2) && !order.toggle(2));  // drop a missing folder, never enable it
    CHECK(order.enabled() == std::vector<std::string>({"Red"}));
    CHECK(order.toggle(0));
    CHECK(order.enabled() == std::vector<std::string>({"Fx", "Red"}));
    order.disableAll();
    CHECK(order.enabled().empty());
    for (const auto& row : order.rows) CHECK(row.conflicts.empty());

    // A three-way collision names the real owner, even on the last row.
    ModInfo a, b, c;
    a.folder = "Top";
    b.folder = "Middle";
    c.folder = "Bottom";
    a.files["a"] = b.files["a"] = c.files["a"] = c.files["b"] = b.files["b"] = "file";
    order.reset({a, b, c}, {"Top", "Middle", "Bottom"});
    CHECK(order.rows[2].conflicts.at(0) == 1 && order.rows[2].conflicts.at(1) == 1);
    CHECK(order.rows[0].conflicts.at(2) == 1);
    CHECK(order.toggle(0) && order.rows[2].conflicts.at(1) == 2);
}

void lobbyRulesMods() {
    using namespace d2k::net;
    // The old fixed prefix must still get a version refusal. Names are explanatory only.
    const std::string mods = "Red Planet 1.2";
    const auto h = decodeHello(encodeHello({kNetProtocol, 1, "Alice", mods}));
    CHECK(h.rulesHash == 1 && h.name == "Alice" && h.rulesMods == mods);
    const auto back = decodeRejoin(encodeRejoin({h, 42}));
    CHECK(back.hello.rulesMods == mods && back.round == 42);
    const auto old = decodeHello(encodeHello({kNetProtocol - 1, 7, "Old"}));
    CHECK(old.protocol == kNetProtocol - 1 && old.rulesMods.empty());
    const auto clipped = decodeHello(encodeHello({kNetProtocol, 1, "Bob", "a\nb]" + std::string(5000, 'x')}));
    CHECK(clipped.rulesMods.size() <= 192 && clipped.rulesMods.find_first_of("\n]") == std::string::npos);

    auto refusal = [](RulesInfo host, RulesInfo client) {
        LoopbackNetwork wire;
        LoopbackTransport lhs(wire), rhs(wire);
        LobbyHost room(lhs, LobbySettings{}, LobbyPlayer{}, host);
        LobbyClient peer(rhs, lhs.node(), "Guest", client, 0);
        for (std::uint64_t t = 10; t < 900; t += 10) {
            wire.setTime(t);
            peer.poll(t);
            room.poll(t);
        }
        if (host.hash != client.hash) {
            CHECK(peer.state() == LobbyClient::State::Rejected);
            CHECK(!room.log().empty() && room.log().back().detail == peer.error());
        } else CHECK(peer.state() == LobbyClient::State::InLobby);
        return peer.error();
    };
    const auto message = refusal({1, mods}, {2, "Wind 4"});
    CHECK(message.find(mods) != std::string::npos && message.find("Wind 4") != std::string::npos);
    CHECK(refusal(1, {2, "Wind 4"}).find("Wind 4") != std::string::npos);
    CHECK(refusal({1, mods}, 2).find(mods) != std::string::npos);
    CHECK(refusal({1, mods}, {1, "Renamed"}).empty());
    CHECK(refusal(1, 2).find("game data mismatch") != std::string::npos);
}
}  // namespace

int runModTests() {
    priorityAndSafety();
    classificationAndIdentity();
    lobbyRulesMods();
    modMenuOrder();
    soundFormats();
    effectiveFiles();
    saveCompatibility();
    communityMission();
    mixedCampaignFiles();
    partialFolders();
    std::printf("User mods: %d failures\n",failures);
    return failures;
}
