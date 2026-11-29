#pragma once
// Where the game expects the art pack folders and what a hand-made install can get wrong.
// Pure file system logic (no SDL), tested by game_test.
//
// The release zips (tools/release/package_artpack.sh) each hold ONE top-level folder that unpacks straight into the
// artpacks/ folder (<pref path>/artpacks/, e.g. %APPDATA%\OpenD2K\Dune 2000\artpacks\ - or <UserData>\artpacks\ in
// portable mode):
//   opend2k-redesign/   OpenD2K-redesign-pack-<v>.zip       pack.ini + DATA/ + models/   (the main pack; pack.ini is THE marker)
//   models-reimagined/  OpenD2K-reimagined-models-pack-<v>.zip   models/ (+ models.ini)
//   photo-terrain/      OpenD2K-photo-terrain-pack-<v>.zip  *.d2kt textures
//   ground-clutter/     OpenD2K-ground-clutter-pack-<v>.zip clutter/
//   ru-ai-voices/       OpenD2K-ru-ai-voices-pack-<v>.zip   GAMESFX/*.AUD + text_ru.tsv - NOT an artpacks/ folder: the game
//                       reads it from <pref path>/Voices/ru-ai/ (the in-game download puts it there).
// installed.ini / artpack-manifest.json are written by the in-app download only; a hand-made install does not need them.
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "platform/safe_fs.hpp"

namespace d2k::render::packlayout {

namespace fs = std::filesystem;
namespace safefs = ::d2k::platform::safefs;

inline constexpr const char* kMain = "opend2k-redesign";
inline const std::vector<std::string>& knownNames() {
    static const std::vector<std::string> n = {"opend2k-redesign", "models-reimagined", "photo-terrain", "ground-clutter"};
    return n;
}

namespace detail {
inline bool hasChildMatching(const fs::path& dir, bool (*pred)(const fs::path&)) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (pred(it->path())) return true;
    return false;
}
inline std::string lowerStr(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}
inline bool isD2kt(const fs::path& p) { return lowerStr(p.extension().string()) == ".d2kt"; }
inline bool childDirNoCase(const fs::path& dir, const std::string& want) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (lowerStr(it->path().filename().string()) == lowerStr(want) && safefs::isDir(it->path())) return true;
    return false;
}
}  // namespace detail

// Does folder `dir` hold the content of the pack called `name`? The main pack: a pack.ini. The extras: their marker
// content (models/ or models.ini, *.d2kt, clutter/). An unknown name: any pack.ini.
inline bool looksLikePack(const fs::path& dir, const std::string& name) {
    if (!safefs::isDir(dir)) return false;
    if (safefs::isFile(dir / "pack.ini")) return true;
    if (name == "models-reimagined") return detail::childDirNoCase(dir, "models") || safefs::isFile(dir / "models.ini");
    if (name == "photo-terrain") return detail::hasChildMatching(dir, detail::isD2kt);
    if (name == "ground-clutter") return detail::childDirNoCase(dir, "clutter");
    return false;
}

enum class Layout {
    Ok,             // artpacks/<name>/ with the pack's files
    Nested,         // artpacks/<anything>/<name>/ (a zip unpacked "into a folder named after the zip"): found at path
    TooShallow,     // the pack's files lie directly in artpacks/ (the zip's top folder was left out)
    MissingMarker,  // artpacks/<name>/ exists but holds no pack.ini / pack content (an empty or wrong folder)
    NotFound,
};
struct Detection {
    Layout layout = Layout::NotFound;
    fs::path path;     // where the pack content is (Ok, Nested), else the folder that was looked at
    std::string hint;  // plain English for the Options page and the log; empty when Ok / NotFound
};

// `artpacks` = one artpacks folder (e.g. ArtPack::userDir()).
inline Detection detect(const fs::path& artpacks, const std::string& name) {
    Detection d;
    const fs::path direct = artpacks / name;
    if (looksLikePack(direct, name)) {
        d.layout = Layout::Ok;
        d.path = direct;
        return d;
    }
    // artpacks/<name>/<name>/ : the zip's folder unpacked into a folder of the same name.
    if (looksLikePack(direct / name, name)) {
        d.layout = Layout::Nested;
        d.path = direct / name;
        d.hint = "Found " + safefs::toUtf8(d.path) + " - one folder too deep. It is used as it is; to tidy up, move the inner \"" + name +
                 "\" folder up into the artpacks folder.";
        return d;
    }
    std::error_code ec;
    for (fs::directory_iterator it(artpacks, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path c = it->path();
        const std::string n = c.filename().string();
        if (n.empty() || n[0] == '.' || n == name || !safefs::isDir(c)) continue;
        if (looksLikePack(c / name, name)) {
            d.layout = Layout::Nested;
            d.path = c / name;
            d.hint = "Found " + safefs::toUtf8(d.path) + " - one folder too deep (the zip was extracted into a folder named after it). It is used as it is; to tidy up, move \"" + name +
                     "\" up into the artpacks folder.";
            return d;
        }
    }
    if (name == kMain ? safefs::isFile(artpacks / "pack.ini") : (looksLikePack(artpacks, name) && !safefs::isFile(artpacks / "pack.ini"))) {
        d.layout = Layout::TooShallow;
        d.path = artpacks;
        d.hint = "The files of \"" + name + "\" lie directly in " + safefs::toUtf8(artpacks) + ". Create a folder named \"" + name +
                 "\" there and move them into it (the zip contains that folder: extract it with its folder).";
        return d;
    }
    if (safefs::isDir(direct)) {
        d.layout = Layout::MissingMarker;
        d.path = direct;
        d.hint = "The folder " + safefs::toUtf8(direct) + " has no " + (name == kMain ? "pack.ini" : "pack content") +
                 ": the zip was not extracted completely, or into the wrong place.";
        return d;
    }
    d.path = direct;
    return d;
}

// Container folders under `artpacks` that hold packs one level too deep (artpacks/<zipname>/<pack>/): the game adds
// them to its search folders, so a pack extracted that way works without moving anything.
inline std::vector<fs::path> nestedContainers(const fs::path& artpacks) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(artpacks, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path c = it->path();
        const std::string n = c.filename().string();
        if (n.empty() || n[0] == '.' || !safefs::isDir(c) || safefs::isFile(c / "pack.ini")) continue;
        bool holds = false;
        for (const std::string& k : knownNames())
            if (looksLikePack(c / k, k)) holds = true;
        if (!holds)  // any pack.ini one level further (a pack of another name)
            for (fs::directory_iterator it2(c, ec), e2; !ec && it2 != e2; it2.increment(ec))
                if (safefs::isFile(it2->path() / "pack.ini")) holds = true;
        if (holds) out.push_back(c);
    }
    return out;
}

// What a hand-made install of the Russian voices needs (they are not art packs): artpacks/ru-ai-voices/GAMESFX.
inline std::string voicesHint(const fs::path& artpacks, const std::string& voicesDir) {
    const fs::path stray = artpacks / "ru-ai-voices";
    if (safefs::isDir(stray / "GAMESFX") && !safefs::isDir(fs::path(voicesDir) / "GAMESFX"))
        return "The Russian voices are not an art pack: copy the contents of " + safefs::toUtf8(stray) + " (the GAMESFX folder and text_ru.tsv) into " + voicesDir +
               " - or use Download in Options -> Art pack.";
    return {};
}

}  // namespace d2k::render::packlayout
