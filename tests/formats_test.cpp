// Format loader tests against the original game data (skipped if game/ is absent).

#include "formats/utf8_bom.hpp"
#include "formats/io.hpp"
#ifndef _WIN32
#include <unistd.h>
#endif
#include "formats/language.hpp"
#include "formats/file_list.hpp"
#include "formats/tar_reader.hpp"
#include "formats/map.hpp"
#include "formats/content_manifest.hpp"
#include "formats/mis.hpp"
#include "formats/r16.hpp"
#include "formats/ui_art_fixes.hpp"
#include "formats/templates.hpp"
#include "formats/bintables.hpp"
#include "formats/colour_ramp.hpp"
#include "formats/community.hpp"
#include "formats/mission_ini.hpp"
#include "formats/aud.hpp"
#include "formats/cyrillic_font.hpp"
#include "formats/font.hpp"
#include "formats/soundrs.hpp"
#include "formats/uib.hpp"
#include "formats/uil.hpp"
#include "formats/nsis.hpp"
#include "formats/is3.hpp"
#include "formats/iso9660.hpp"
#include "formats/ps1_str.hpp"
#include "formats/ps1_sound.hpp"
#include "formats/ps1_models.hpp"
#include "formats/vqa.hpp"
#include "formats/movie_voice.hpp"
#include "formats/artpack_manifest.hpp"
#include "formats/release_info.hpp"
#include "platform/setup_guide.hpp"
#include "formats/sha256.hpp"
#include "formats/zip_reader.hpp"
#include "formats/fs_safe.hpp"
#include "render/ui_text.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <random>
#include <vector>
#include <cctype>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <cstring>
#include <memory>
#include <tuple>
#include <sstream>
#include <set>
#include <filesystem>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                            \
        }                                                                          \
    } while (0)

// Per-run temp folder names (tests may run concurrently).
std::string uniqueName(const char* base) {
    return std::string(base) + "_" + std::to_string(std::random_device{}()) + "_" +
           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
}

// A tiny synthetic NSIS 3 (ANSI, non-solid, stored) installer: SetOutPath $INSTDIR\sub, then
// File a.txt, File ..\evil.txt and File b\..\..\x.txt (the last two must be refused).
std::vector<std::uint8_t> syntheticInstaller() {
    std::vector<std::uint8_t> h;
    auto put32 = [](std::vector<std::uint8_t>& v, std::uint32_t x) {
        for (int i = 0; i < 4; ++i) v.push_back(std::uint8_t(x >> (8 * i)));
    };
    const std::string strings = std::string("\0", 1) + std::string("\x03\x95\x80\\sub\0", 9) + std::string("a.txt\0", 6) +
                                std::string("..\\evil.txt\0", 12) + std::string("b\\..\\..\\x.txt\0", 14);
    const std::uint32_t entOff = 68, nEnt = 4, strOff = entOff + 28 * nEnt, langOff = strOff + std::uint32_t(strings.size());
    put32(h, 0);  // flags
    const std::uint32_t blocks[8][2] = {{0, 0}, {entOff, 0}, {entOff, nEnt}, {strOff, 0}, {langOff, 0}, {0, 0}, {0, 0}, {0, 0}};
    for (auto& b : blocks) { put32(h, b[0]); put32(h, b[1]); }
    const std::int32_t ents[4][7] = {{11, 1, 1, 0, 0, 0, 0},     // SetOutPath "$INSTDIR\sub"
                                     {20, 0, 10, 0, 0, 0, 0},    // File a.txt     @0
                                     {20, 0, 16, 9, 0, 0, 0},    // File ..\evil.txt @9
                                     {20, 0, 28, 9, 0, 0, 0}};   // File b\..\..\x.txt
    for (auto& e : ents)
        for (std::int32_t v : e) put32(h, std::uint32_t(v));
    h.insert(h.end(), strings.begin(), strings.end());
    std::vector<std::uint8_t> data;
    put32(data, std::uint32_t(h.size()));  // stored header block
    data.insert(data.end(), h.begin(), h.end());
    put32(data, 5);
    for (char c : std::string("hello")) data.push_back(std::uint8_t(c));
    std::vector<std::uint8_t> exe(512, 0);  // "stub"
    exe[0] = 'M'; exe[1] = 'Z';
    put32(exe, 0);           // first header flags
    put32(exe, 0xDEADBEEF);
    for (char c : std::string("NullsoftInst")) exe.push_back(std::uint8_t(c));
    put32(exe, std::uint32_t(h.size()));
    put32(exe, std::uint32_t(28 + data.size() + 4));
    exe.insert(exe.end(), data.begin(), data.end());
    put32(exe, 0);  // CRC (not checked)
    return exe;
}

// ---- art pack download pieces (no network): SHA-256, manifest, zip + traversal guard ----------

void testUtf8Bom() {
    // settings.ini / pack.ini / mission .ini written by Notepad or PowerShell 5 ("UTF-8" = with a BOM)
    std::istringstream bom("\xEF\xBB\xBFgameSpeed=100\nfullscreen=1\n"), plain("gameSpeed=100\n"), shortText("ab");
    std::string line;
    d2k::formats::skipUtf8Bom(bom);
    CHECK(std::getline(bom, line) && line == "gameSpeed=100");
    d2k::formats::skipUtf8Bom(plain);
    CHECK(std::getline(plain, line) && line == "gameSpeed=100");
    d2k::formats::skipUtf8Bom(shortText);
    CHECK(std::getline(shortText, line) && line == "ab");
    CHECK(d2k::formats::stripUtf8Bom("\xEF\xBB\xBFkey=v") == "key=v" && d2k::formats::stripUtf8Bom("key=v") == "key=v");
    const d2k::formats::IniFile ini = d2k::formats::parseIni("\xEF\xBB\xBF[Basic]\r\nName=Test\r\n");
    CHECK(d2k::formats::iniGet(ini, "Basic", "Name") == "Test");
}

// The Graphics page's preview game draws with its own settings (English for the standard scene) inside the menu frame:
// the menu's language must come back after it, or the menus flicker between the two languages while previews render
// (TiberFCSL, ModDB, 2026-12-10; render::UiLanguageScope in GraphicsPreviews::renderFrame).
void testUiLanguageScope() {
    using namespace d2k::render;
    setUiLanguage("es");
    CHECK(uiLanguage() == 3 && std::string(tr("Back")) == "Atr\xc3\xa1s");
    {
        const UiLanguageScope keep;
        setUiLanguage("en");  // what Session::render does with the preview's settings
        CHECK(uiLanguage() == 0 && std::string(tr("Back")) == "Back");
        {
            const UiLanguageScope inner;
            setUiLanguage("de");
        }
        CHECK(uiLanguage() == 0);
    }
    CHECK(uiLanguage() == 3 && std::string(tr("Back")) == "Atr\xc3\xa1s");
    // Stable: setting the same language every frame (App's loop) keeps it.
    for (int frame = 0; frame < 3; ++frame) {
        setUiLanguage("es");
        { const UiLanguageScope preview; setUiLanguage("en"); }
        CHECK(uiLanguage() == 3);
    }
    setUiLanguage("en");
}

// Large maps (docs/large-maps.md): every text a player sees about map sizes exists in all 8 languages.
void testLargeMapTexts() {
    using namespace d2k::render;
    static const char* const kKeys[] = {
        "Experimental",
        "Experimental map (larger than 255 x 255). Please report problems with Copy log.",
        "This map is %d x %d. This version plays maps up to %d x %d.",
        "This device plays maps up to %d x %d.",
        "3D graphics play maps up to %d x %d. Choose Original or Enhanced graphics for this map.",
        "Turn on Very large maps in Options to play maps larger than %d x %d.",
        "Maps larger than 255 x 255 are played by the Modern AI.",
        "Missions cannot use maps larger than 255 x 255.",
        "%s cannot play this map: that player's game plays maps up to %s x %s."};
    for (const char* code : {"fr", "de", "es", "ru-pc", "uk", "zh-CN", "nl", "pl"}) {
        setUiLanguage(code);
        for (const char* key : kKeys) {
            if (std::string(code) == "es" && std::string(key) == "Experimental") continue;  // the same word in Spanish
            if (std::string(tr(key)) == key) std::fprintf(stderr, "untranslated (%s): %s\n", code, key);
            CHECK(std::string(tr(key)) != key);
        }
    }
    setUiLanguage("en");
}

void testSha256() {
    using d2k::formats::Sha256;
    CHECK(Sha256::hex("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(Sha256::hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";  // 56 bytes: padding spills a block
    CHECK(Sha256::hex(two.data(), two.size()) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // A million 'a', fed in odd-sized pieces (block boundary handling).
    Sha256 s;
    const std::string chunk(997, 'a');
    std::size_t left = 1000000;
    while (left) {
        const std::size_t n = std::min(left, chunk.size());
        s.update(chunk.data(), n);
        left -= n;
    }
    CHECK(s.finishHex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

// First install and release upgrades use the same path as Options, with different first steps.
void testSetupGuide() {
    using namespace d2k::platform;
    using S = SetupStep;
    CHECK(setupDue(false, false, "", "0.0.7") == SetupEntry::None);  // screenshots, tests
    CHECK(setupDue(true, false, "", "0.0.7") == SetupEntry::Install);
    CHECK(setupDue(true, true, "", "0.0.7") == SetupEntry::Update);  // legacy settings
    CHECK(setupDue(true, true, "0.0.7", "0.0.7") == SetupEntry::None);
    CHECK(setupDue(true, true, "0.0.10", "0.0.7") == SetupEntry::None);
    CHECK(setupDue(true, true, "0.0.9", "0.0.10") == SetupEntry::Update);
    SetupGuide g;
    g.begin(SetupEntry::Install, false);
    CHECK(g.current == S::Preset && !g.seen(S::Rules) && g.seen(S::Preset));
    CHECK(g.go(S::Rules) && g.seen(S::Rules) && g.current == S::Rules);
    CHECK(!g.go(S::News));
    g.setOriginal(true);
    CHECK(g.current == S::Preset && !g.go(S::Rules));
    CHECK(g.go(S::Controls) && g.go(S::Language) && g.go(S::Movies));
    CHECK(g.move(-1) && g.current == S::Language);
    g.showAll();
    CHECK(g.go(S::Models) && g.go(S::Voices) && !g.move(1));
    g.begin(SetupEntry::Update, true);
    CHECK(g.current == S::News && g.move(1) && g.current == S::Preset);
    CHECK(!g.seen(S::Models));
    g.setOriginal(false);
    CHECK(g.go(S::Effects) && g.go(S::Interface) && g.go(S::ThreeD));
    g.begin(SetupEntry::Options, false);
    CHECK(g.current == S::Preset && !g.move(-1));
    int n = 1;
    while (g.move(1)) ++n;
    CHECK(n == int(S::Count) - 1 && g.current == S::Voices);
}

// The app update check (platform/app_update.*): semver order, the GitHub release JSON, and which
// release asset each platform downloads (names from tools/release/package_*.sh).
void testReleaseInfo() {
    using namespace d2k::formats;
    // Semver.
    CHECK(compareSemver("0.0.2", "0.0.1") > 0 && compareSemver("v0.0.1", "0.0.1") == 0 && compareSemver("0.0.10", "0.0.9") > 0);
    CHECK(compareSemver("0.1", "0.1.0") == 0 && compareSemver("1.0.0", "0.99.99") > 0 && compareSemver("0.0.1", "0.0.2") < 0);
    CHECK(compareSemver("0.1.0-beta", "0.1.0") < 0 && compareSemver("0.1.0", "0.1.0-rc.1") > 0);
    CHECK(compareSemver("0.1.0-alpha", "0.1.0-alpha.1") < 0 && compareSemver("0.1.0-alpha.2", "0.1.0-alpha.10") < 0);
    // A four-part hotfix version (0.0.4.1): newer than 0.0.4, older than 0.0.5; "0.0.4.0" = "0.0.4"
    CHECK(compareSemver("v0.0.4.1", "0.0.4") > 0 && compareSemver("0.0.4.1", "0.0.5") < 0 && compareSemver("0.0.4.0", "0.0.4") == 0);
    CHECK(compareSemver("0.0.4.2", "0.0.4.1") > 0 && compareSemver("0.0.4.10", "0.0.4.9") > 0 && compareSemver("0.0.4.1-rc.1", "0.0.4.1") < 0);
    CHECK(compareSemver("0.1.0-1", "0.1.0-alpha") < 0 && compareSemver("0.1.0-beta", "0.1.0-alpha") > 0);
    CHECK(compareSemver("0.1.0+build.5", "0.1.0") == 0 && compareSemver("00012.0", "12") == 0);
    CHECK(compareSemver("99999999999999999999.0", "99999999999999999998.9") > 0);  // no overflow

    // A trimmed GitHub API response (extra keys and nested objects are ignored).
    const std::string api = "https://api.github.com/repos/OpenD2K/opend2k/releases/latest";
    const std::string dl = "https://github.com/OpenD2K/opend2k/releases/download/v0.0.2/";
    std::string json = R"({ "url": "x", "id": 1234567, "tag_name": "v0.0.2", "name": "OpenD2K 0.0.2",
        "html_url": "https://github.com/OpenD2K/opend2k/releases/tag/v0.0.2", "draft": false, "prerelease": false,
        "published_at": "2026-12-01T10:00:00Z", "author": {"login": "someone", "id": 1},
        "body": "## 0.0.2\n- fixes \"quoted\"", "assets": [)";
    const char* names[] = {"OpenD2K-0.0.2-macos-universal.zip", "OpenD2K-0.0.2-macos-universal.zip.sha256",
                           "OpenD2K-0.0.2-windows-x64.zip",     "OpenD2K-0.0.2-linux-x86_64.tar.gz",
                           "OpenD2K-0.0.2-android.apk",         "OpenD2K-redesign-pack-0.0.2.zip",
                           "artpack-manifest.json"};
    for (std::size_t i = 0; i < std::size(names); ++i)
        json += std::string(i ? "," : "") + R"({"name": ")" + names[i] + R"(", "size": )" + std::to_string(1000 + i) +
                R"(, "uploader": {"login": "u"}, "browser_download_url": ")" + dl + names[i] + R"("})";
    json += "]}";
    ReleaseInfo r;
    std::string err;
    CHECK(parseReleaseInfo(json, api, r, err));
    CHECK(err.empty() && r.tag == "v0.0.2" && r.version == "0.0.2" && r.name == "OpenD2K 0.0.2");
    CHECK(r.page == "https://github.com/OpenD2K/opend2k/releases/tag/v0.0.2" && r.publishedAt == "2026-12-01T10:00:00Z");
    CHECK(!r.draft && !r.prerelease && r.assets.size() == std::size(names));
    CHECK(r.assets[2].size == 1002 && r.assets[2].url == dl + "OpenD2K-0.0.2-windows-x64.zip");
    auto pick = [&](const char* os, const char* arch) {
        const int i = selectReleaseAsset(r, PlatformId{os, arch});
        return i < 0 ? std::string() : r.assets[std::size_t(i)].name;
    };
    CHECK(pick("macos", "arm64") == "OpenD2K-0.0.2-macos-universal.zip");
    CHECK(pick("macos", "x86_64") == "OpenD2K-0.0.2-macos-universal.zip");
    CHECK(pick("windows", "x86_64") == "OpenD2K-0.0.2-windows-x64.zip");
    CHECK(pick("windows", "arm64").empty());  // only an x64 build: the release page instead
    CHECK(pick("linux", "x86_64") == "OpenD2K-0.0.2-linux-x86_64.tar.gz");
    CHECK(pick("linux", "arm64").empty());
    CHECK(pick("android", "arm64") == "OpenD2K-0.0.2-android.apk");
    CHECK(pick("ios", "arm64").empty());
    // A per-arch macOS build beats the universal one; a .zip beats a .dmg.
    ReleaseInfo r2;
    for (const char* n : {"OpenD2K-0.0.3-macos-universal.dmg", "OpenD2K-0.0.3-macos-arm64.zip", "OpenD2K-0.0.3-macos-x86_64.zip",
                          "OpenD2K-0.0.3-macos-universal.zip", "Other-0.0.3-macos-arm64.zip"})
        r2.assets.push_back({n, dl + n, 1});
    auto pick2 = [&](const char* arch) {
        const int i = selectReleaseAsset(r2, PlatformId{"macos", arch});
        return i < 0 ? std::string() : r2.assets[std::size_t(i)].name;
    };
    CHECK(pick2("arm64") == "OpenD2K-0.0.3-macos-arm64.zip" && pick2("x86_64") == "OpenD2K-0.0.3-macos-x86_64.zip");
    CHECK(pick2("") == "OpenD2K-0.0.3-macos-universal.zip");
    // A minimal hand-written file; relative asset URLs resolve against it (the local test server).
    CHECK(parseReleaseInfo(R"({"tag_name":"0.1.0","assets":[{"name":"OpenD2K-0.1.0-linux-x86_64.tar.gz","browser_download_url":"f.tar.gz"},
                              {"name":"no-url"}]})",
                           "http://127.0.0.1:8766/rel/release.json", r, err));
    CHECK(r.version == "0.1.0" && r.page.empty() && r.assets.size() == 1 && r.assets[0].url == "http://127.0.0.1:8766/rel/f.tar.gz");
    // Refused: GitHub's error document, a tag that is no version, junk.
    CHECK(!parseReleaseInfo(R"({"message":"Not Found","documentation_url":"https://docs.github.com"})", api, r, err) &&
          err == "GitHub: Not Found");
    CHECK(!parseReleaseInfo(R"({"tag_name":"latest"})", api, r, err) && !err.empty());
    CHECK(!parseReleaseInfo("[1]", api, r, err) && !parseReleaseInfo("<html>", api, r, err));
    CHECK(!currentPlatform().os.empty());
}

void testArtPackManifest() {
    using namespace d2k::formats;
    const std::string sha(64, 'a');
    ArtPackManifest m;
    std::string err;
    const std::string base = "https://github.com/OpenD2K/opend2k/releases/latest/download/artpack-manifest.json";
    const std::string json = R"({ "format": 1, "name": "opend2k-redesign", "title": "OpenD2K redesign \u00e9 pack",
        "version": "0.0.2", "file": "OpenD2K-redesign-pack-0.0.2.zip", "size": 612345678,
        "sha256": ")" + std::string(64, 'A') + R"(", "urls": ["https://example.org/a.zip", "b.zip", "/c.zip", "ftp://x/y"],
        "min_engine": "0.0.1", "licence": "cc-by-sa-4.0", "contains": ["art", "models"], "extra": {"ignored": [1, 2, null]} })";
    CHECK(parseArtPackManifest(json, base, m, err));
    CHECK(err.empty());
    CHECK(m.name == "opend2k-redesign" && m.version == "0.0.2" && m.size == 612345678ull && m.sha256 == sha);
    CHECK(m.title == "OpenD2K redesign \xC3\xA9 pack");
    CHECK(m.urls.size() == 3 && m.urls[0] == "https://example.org/a.zip" &&
          m.urls[1] == "https://github.com/OpenD2K/opend2k/releases/latest/download/b.zip" && m.urls[2] == "https://github.com/c.zip");
    CHECK(m.contains.size() == 2 && m.licence == "cc-by-sa-4.0" && m.minEngine == "0.0.1");
    // The 0.0.4+ licence string is carried through as is.
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip","licence":"cc-by-nc-sa-4.0"})",
                               base, m, err));
    CHECK(m.licence == "cc-by-nc-sa-4.0");
    // The pack page is opened in the browser: only an absolute http(s) URL is kept.
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip","page":"file:///etc/passwd"})",
                               base, m, err));
    CHECK(m.page.empty());
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip","page":"https://example.org/p"})",
                               base, m, err));
    CHECK(m.page == "https://example.org/p");
    // No urls: "file" next to the manifest (the local test server layout).
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip"})",
                               "http://127.0.0.1:8765/dir/artpack-manifest.json?x=1", m, err));
    CHECK(m.urls.size() == 1 && m.urls[0] == "http://127.0.0.1:8765/dir/p.zip");
    CHECK(m.extras.empty() && !m.isExtra);
    // Extras (0.0.3): valid ones kept (min_engine inherited), bad ones / duplicate names dropped, main still fine.
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip","min_engine":"0.0.3",
        "extras":[{"name":"models-reimagined","title":"Reimagined models","version":"0.0.3","size":7,"sha256":")" + sha +
                                   R"(","file":"r.zip","for3d":true,"requires":"p","description":"d"},
                  {"name":"../bad","version":"1","size":5,"sha256":")" + sha + R"(","file":"x.zip"},
                  {"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"dup.zip"},
                  {"name":"photo-terrain","version":"0.0.3","size":9,"sha256":")" + sha + R"(","file":"t.zip"}, 3]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    CHECK(m.extras.size() == 2 && m.extras[0].name == "models-reimagined" && m.extras[0].for3d && m.extras[0].requires_ == "p" &&
          m.extras[0].isExtra && m.extras[0].minEngine == "0.0.3" && m.extras[0].urls[0] == "http://127.0.0.1:8765/r.zip" &&
          m.extras[1].name == "photo-terrain" && !m.extras[1].for3d && m.extras[1].title == "photo-terrain");
    CHECK(m.item("photo-terrain") == &m.extras[1] && m.item("p") == &m && m.item("nope") == nullptr);
    CHECK(m.extras[0].install.empty());
    // "install": the AI voice folder is known; an unknown target drops that extra only.
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip",
        "extras":[{"name":"ru-ai-voices","version":"0.0.3","size":7,"sha256":")" + sha + R"(","file":"v.zip","install":"ai-voices"},
                  {"name":"future","version":"1","size":5,"sha256":")" + sha + R"(","file":"f.zip","install":"somewhere"}]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    CHECK(m.extras.size() == 1 && m.extras[0].name == "ru-ai-voices" && m.extras[0].install == kInstallAiVoices && !m.extras[0].for3d);
    // The Ukrainian AI voices (0.0.5+) have their own install kind: Voices/uk-ai, never the Russian folder (an older
    // game drops the unknown kind instead of installing the set into Voices/ru-ai).
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip",
        "extras":[{"name":"ru-ai-voices","version":"0.0.5","size":7,"sha256":")" + sha + R"(","file":"v.zip","install":"ai-voices"},
                  {"name":"uk-ai-voices","version":"0.0.5","size":6,"sha256":")" + sha + R"(","file":"u.zip","install":"ai-voices-uk"}]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    CHECK(m.extras.size() == 2 && m.extras[1].name == "uk-ai-voices" && m.extras[1].install == kInstallAiVoicesUk && !m.extras[1].for3d);
    CHECK(std::string(aiVoicesSet(m.extras[0].install)) == "ru-ai" && std::string(aiVoicesSet(m.extras[1].install)) == "uk-ai");
    CHECK(aiVoicesSet("") == nullptr && aiVoicesSet("somewhere") == nullptr);
    // The Simplified Chinese AI voices (0.0.5+): their own kind and folder too.
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip",
        "extras":[{"name":"zh-ai-voices","version":"0.0.5","size":6,"sha256":")" + sha + R"(","file":"z.zip","install":"ai-voices-zh"}]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    CHECK(m.extras.size() == 1 && m.extras[0].install == kInstallAiVoicesZh && std::string(aiVoicesSet(m.extras[0].install)) == "zh-ai");
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip",
        "extras":[{"name":"nl-ai-voices","size":6,"version":"1","sha256":")" + sha + R"(","file":"n.zip","install":"ai-voices-nl"}]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    const auto* nl = m.item("nl-ai-voices");
    CHECK(nl && nl->isExtra && !nl->for3d && nl->install == kInstallAiVoicesNl && std::string(aiVoicesSet(nl->install)) == "nl-ai");
    CHECK(parseArtPackManifest(R"({"name":"p","version":"1","size":5,"sha256":")" + sha + R"(","file":"p.zip",
        "extras":[{"name":"pl-ai-voices","size":6,"version":"1","sha256":")" + sha + R"(","file":"pl.zip","install":"ai-voices-pl"}]})",
                               "http://127.0.0.1:8765/artpack-manifest.json", m, err));
    const auto* pl = m.item("pl-ai-voices");
    CHECK(pl && pl->isExtra && !pl->for3d && pl->install == kInstallAiVoicesPl && std::string(aiVoicesSet(pl->install)) == "pl-ai");
    // Refused: bad names (path traversal via the folder name), bad hash, no size, newer format, junk.
    for (const char* bad : {R"({"name":"../evil","version":"1","size":5,"sha256":"%s","file":"p.zip"})",
                            R"({"name":"a/b","version":"1","size":5,"sha256":"%s","file":"p.zip"})",
                            R"({"name":"p","version":"1","size":5,"sha256":"1234","file":"p.zip"})",
                            R"({"name":"p","version":"1","sha256":"%s","file":"p.zip"})",
                            R"({"format":2,"name":"p","version":"1","size":5,"sha256":"%s","file":"p.zip"})",
                            R"({"name":"p","version":"1","size":5,"sha256":"%s"})",
                            R"({"name":"p","version":"1","size":5,"sha256":"%s","file":"p.zip")", R"([1,2])", "nonsense"}) {
        std::string j = bad;
        if (const auto at = j.find("%s"); at != std::string::npos) j.replace(at, 2, sha);
        CHECK(!parseArtPackManifest(j, base, m, err) && !err.empty());
    }
    CHECK(compareVersions("0.0.10", "0.0.9") > 0 && compareVersions("0.1", "0.1.0") == 0 && compareVersions("1.2.3", "1.10") < 0);
    CHECK(compareVersions("0.0.1-beta", "0.0.1") == 0);
    CHECK(isSafePackName("opend2k-redesign") && !isSafePackName("..") && !isSafePackName("a b") && !isSafePackName(""));
    CHECK(resolveUrl("https://h.org/a/b/m.json", "https://x.org/z") == "https://x.org/z");
}

// A zip writer for the tests: stored entries, plus raw (already deflated) ones.
struct TestZip {
    std::vector<std::uint8_t> data, cd;
    int count = 0;
    static void p16(std::vector<std::uint8_t>& v, unsigned x) {
        v.push_back(std::uint8_t(x));
        v.push_back(std::uint8_t(x >> 8));
    }
    static void p32(std::vector<std::uint8_t>& v, std::uint32_t x) {
        for (int i = 0; i < 4; ++i) v.push_back(std::uint8_t(x >> (8 * i)));
    }
    void add(const std::string& name, const std::vector<std::uint8_t>& payload, std::uint32_t size, std::uint32_t crc, unsigned method,
             std::uint32_t unixMode = 0100644) {
        const std::uint32_t off = std::uint32_t(data.size());
        p32(data, 0x04034b50); p16(data, 20); p16(data, 0); p16(data, method); p16(data, 0); p16(data, 0);
        p32(data, crc); p32(data, std::uint32_t(payload.size())); p32(data, size); p16(data, unsigned(name.size())); p16(data, 0);
        data.insert(data.end(), name.begin(), name.end());
        data.insert(data.end(), payload.begin(), payload.end());
        p32(cd, 0x02014b50); p16(cd, 0x031E); p16(cd, 20); p16(cd, 0); p16(cd, method); p16(cd, 0); p16(cd, 0);
        p32(cd, crc); p32(cd, std::uint32_t(payload.size())); p32(cd, size); p16(cd, unsigned(name.size())); p16(cd, 0); p16(cd, 0);
        p16(cd, 0); p16(cd, 0); p32(cd, unixMode << 16); p32(cd, off);
        cd.insert(cd.end(), name.begin(), name.end());
        ++count;
    }
    void stored(const std::string& name, const std::string& text, std::uint32_t unixMode = 0100644) {
        const std::vector<std::uint8_t> v(text.begin(), text.end());
        add(name, v, std::uint32_t(v.size()), d2k::formats::zip::crc32(v.data(), v.size()), 0, unixMode);
    }
    std::vector<std::uint8_t> finish() const {
        std::vector<std::uint8_t> out = data;
        const std::uint32_t cdOff = std::uint32_t(out.size());
        out.insert(out.end(), cd.begin(), cd.end());
        p32(out, 0x06054b50); p16(out, 0); p16(out, 0); p16(out, unsigned(count)); p16(out, unsigned(count));
        p32(out, std::uint32_t(cd.size())); p32(out, cdOff); p16(out, 0);
        return out;
    }
};

// Per-file lists (formats/file_list.hpp): parse / write, the update plan, the byte ranges, zip data offsets.
void testFileList() {
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const std::string h1(64, 'a'), h2(64, 'b'), h3(64, 'c'), h4(64, 'd');
    FileList l;
    l.name = "opend2k-redesign";
    l.version = "0.0.7";
    l.archive = "OpenD2K-redesign-pack-0.0.7.zip";
    l.archiveSize = 100000;
    l.archiveSha256 = h4;
    l.prefix = "opend2k-redesign/";
    l.files = {{"pack.ini", 10, h1, 100, 10, 0, false},
               {"DATA/a b.png", 2000, h2, 200, 2000, 0, false},
               {"models/x.glb", 9000, h3, 70000, 4000, 8, false},
               {"bin/run", 5, h4, 90000, 5, 0, true}};
    const std::string text = writeFileList(l);
    FileList r;
    std::string err;
    CHECK(parseFileList(text, r, err));
    CHECK(r.name == l.name && r.version == "0.0.7" && r.archiveSize == 100000 && r.archiveSha256 == h4 && r.prefix == l.prefix);
    CHECK(r.files.size() == 4 && r.files[1].path == "DATA/a b.png" && r.files[2].method == 8 && r.files[2].stored == 4000 &&
          r.files[3].exec && !r.files[0].exec && r.find("models/x.glb") == 2 && r.find("nope") == -1);
    CHECK(writeFileList(r) == text);
    // A tar list: no offsets.
    {
        FileList t = l;
        t.files[0].offset = -1;
        CHECK(parseFileList(writeFileList(t), r, err) && r.files[0].offset == -1);
    }
    // Refused: bad header, bad sha, unsafe / duplicate paths, offsets outside the archive, wrong count.
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {"OpenD2K-files 1", "OpenD2K-files 2"},
             {h2 + "\t", "xyz\t"},
             {"DATA/a b.png", "../evil.png"},
             {"DATA/a b.png", "/abs.png"},
             {"DATA/a b.png", "pack.ini"},
             {"\t90000\t", "\t99999\t"},
             {"count=4", "count=5"},
             {"\t8\t-\t", "\t9\t-\t"}}) {
        std::string bad = text;
        const auto at = bad.find(from);
        CHECK(at != std::string::npos);
        if (at == std::string::npos) continue;
        bad.replace(at, from.size(), to);
        CHECK(!parseFileList(bad, r, err) && !err.empty());
    }
    CHECK(!parseFileList("", r, err) && !parseFileList("{\"json\":1}", r, err));
    CHECK(isSha256Hex(h1) && !isSha256Hex("ABC") && !isSha256Hex(std::string(64, 'A')));

    // The plan: pack.ini same, a b.png changed, x.glb new, bin/run same size other content; old.png gone;
    // installed.ini kept.
    LocalFiles have{{"pack.ini", {10, h1}},
                    {"DATA/a b.png", {2000, h1}},
                    {"bin/run", {5, h1}},
                    {"old.png", {7, h2}},
                    {"installed.ini", {30, h3}}};
    UpdatePlan p = planUpdate(l, have, {"installed.ini", "installed-files.txt"});
    CHECK(p.keep == std::vector<std::size_t>{0});
    CHECK((p.fetch == std::vector<std::size_t>{1, 2, 3}));
    CHECK(p.remove == std::vector<std::string>{"old.png"});
    CHECK(p.fetchBytes == 2000 + 4000 + 5 && p.fetchSize == 2000 + 9000 + 5 && p.rangeable && !p.upToDate());
    CHECK(planUpdate(l, localFilesFrom(l)).upToDate());
    CHECK(planUpdate(l, {}).fetch.size() == 4);
    // Ranges: 200..2200 alone (70000 is too far), 70000..74000 and 90000..90005 merged (gap 16 KB < 64 KB).
    auto ranges = coalesceRanges(l, p.fetch);
    CHECK(ranges.size() == 2);
    if (ranges.size() == 2) {
        CHECK(ranges[0].begin == 200 && ranges[0].end == 2200 && ranges[0].entries == std::vector<std::size_t>{1});
        CHECK(ranges[1].begin == 70000 && ranges[1].end == 90005 && (ranges[1].entries == std::vector<std::size_t>{2, 3}));
    }
    CHECK(rangeBytes(ranges) == 2000 + 20005);
    // At most one request: one range over everything.
    ranges = coalesceRanges(l, p.fetch, 1);
    CHECK(ranges.size() == 1 && ranges[0].begin == 200 && ranges[0].end == 90005 && ranges[0].entries.size() == 3);
    // Worth it below 70 % of the archive; not when a file has no offset.
    CHECK(deltaWorthwhile(p, coalesceRanges(l, p.fetch), 100000) && !deltaWorthwhile(p, ranges, 100000));
    {
        FileList t = l;
        t.files[1].offset = -1;
        const UpdatePlan q = planUpdate(t, have);
        CHECK(!q.rangeable && !deltaWorthwhile(q, coalesceRanges(t, q.fetch), 100000));
        CHECK(coalesceRanges(t, q.fetch).size() == 1);  // (the file without an offset is left out)
    }

    // zip data offsets: the stored bytes of each entry are where Archive::dataOffset says.
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_filelist_test");
    fs::create_directories(tmp);
    TestZip z;
    z.stored("p/", "", 040755);
    z.stored("p/a.txt", "alpha");
    z.stored("p/run.sh", "#!/bin/sh\n", 0100755);
    const auto bytes = z.finish();
    std::ofstream(tmp / "t.zip", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    zip::Archive a;
    CHECK(a.open((tmp / "t.zip").string(), err) && a.entries().size() == 3);
    if (a.entries().size() == 3) {
        std::uint64_t off = 0;
        CHECK(a.dataOffset(a.entries()[1], off) && std::string(reinterpret_cast<const char*>(bytes.data() + off), 5) == "alpha");
        CHECK(a.entries()[2].executable() && !a.entries()[1].executable());
    }
    // Extraction keeps the executable bit (POSIX).
    const auto x = zip::extractAll((tmp / "t.zip").string(), (tmp / "out").string(), "p/");
    CHECK(x.ok && x.files == 2);
#ifndef _WIN32
    CHECK((fs::status(tmp / "out/run.sh").permissions() & fs::perms::owner_exec) != fs::perms::none);
    CHECK((fs::status(tmp / "out/a.txt").permissions() & fs::perms::owner_exec) == fs::perms::none);
#endif
    // inflateRaw: the deflated sample of testZipReader.
    const std::vector<std::uint8_t> deflated{0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0xc0, 0x41, 0xa6, 0xa4, 0xa6, 0xe5, 0x24, 0x96, 0xa4,
                                             0x2a, 0x64, 0xe6, 0x29, 0xf8, 0x17, 0xa4, 0xe6, 0xb9, 0x18, 0x79, 0x2b, 0x72, 0x01, 0x00};
    std::vector<std::uint8_t> out;
    CHECK(zip::inflateRaw(deflated.data(), deflated.size(), 50, out) && out.size() == 50 && out[0] == 'h');
    CHECK(!zip::inflateRaw(deflated.data(), deflated.size(), 40, out));  // longer than announced: refused
    std::error_code ec;
    fs::remove_all(tmp, ec);
}

// A ustar header + content for the tar test.
void tarAdd(std::vector<std::uint8_t>& t, const std::string& name, char type, const std::string& content, unsigned mode,
            const std::string& link = {}) {
    std::uint8_t h[512] = {};
    std::memcpy(h, name.data(), std::min<std::size_t>(name.size(), 100));
    std::snprintf(reinterpret_cast<char*>(h + 100), 8, "%07o", mode);
    std::snprintf(reinterpret_cast<char*>(h + 124), 12, "%011o", unsigned(content.size()));
    h[156] = std::uint8_t(type);
    std::memcpy(h + 157, link.data(), std::min<std::size_t>(link.size(), 100));
    std::memcpy(h + 257, "ustar", 5);
    t.insert(t.end(), h, h + 512);
    t.insert(t.end(), content.begin(), content.end());
    t.resize((t.size() + 511) / 512 * 512, 0);
}

// gzip of `data` with stored deflate blocks.
std::vector<std::uint8_t> gzipStored(const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> g{0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3};
    std::size_t at = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, data.size() - at);
        const bool last = at + n == data.size();
        g.push_back(last ? 1 : 0);
        g.push_back(std::uint8_t(n));
        g.push_back(std::uint8_t(n >> 8));
        g.push_back(std::uint8_t(~n));
        g.push_back(std::uint8_t(~n >> 8));
        g.insert(g.end(), data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + n));
        at += n;
    } while (at < data.size());
    const std::uint32_t crc = d2k::formats::zip::crc32(data.data(), data.size()), size = std::uint32_t(data.size());
    for (int i = 0; i < 4; ++i) g.push_back(std::uint8_t(crc >> (8 * i)));
    for (int i = 0; i < 4; ++i) g.push_back(std::uint8_t(size >> (8 * i)));
    return g;
}

void testTarReader() {
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    std::vector<std::uint8_t> t;
    tarAdd(t, "OpenD2K-0.0.7-linux-x86_64/", '5', "", 0755);
    tarAdd(t, "OpenD2K-0.0.7-linux-x86_64/d2k", '0', "ELF fake", 0755);
    tarAdd(t, "OpenD2K-0.0.7-linux-x86_64/libSDL3.so.0.4.20", '0', "lib", 0644);
    tarAdd(t, "OpenD2K-0.0.7-linux-x86_64/libSDL3.so.0", '2', "", 0777, "libSDL3.so.0.4.20");
    tarAdd(t, "././@LongLink", 'L', "OpenD2K-0.0.7-linux-x86_64/assets/" + std::string(120, 'n') + ".txt", 0644);
    tarAdd(t, "OpenD2K-0.0.7-linux-x86_64/assets/short", '0', "long name", 0644);
    t.resize(t.size() + 1024, 0);
    std::vector<tar::Entry> entries;
    std::string err;
    CHECK(tar::parse(t, entries, err) && entries.size() == 5);
    if (entries.size() == 5) {
        CHECK(entries[1].name == "OpenD2K-0.0.7-linux-x86_64/d2k" && entries[1].mode == 0755 && entries[1].size == 8);
        CHECK(entries[3].type == tar::Entry::Type::Symlink && entries[3].linkTarget == "libSDL3.so.0.4.20");
        CHECK(entries[4].name.size() > 140 && entries[4].size == 9);
    }
    std::vector<std::uint8_t> back;
    CHECK(tar::gunzip(gzipStored(t), back, err) && back == t);
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_tar_test");
    fs::create_directories(tmp);
    const auto gz = gzipStored(t);
    std::ofstream((tmp / "b.tar.gz").string(), std::ios::binary).write(reinterpret_cast<const char*>(gz.data()), std::streamsize(gz.size()));
    const auto x = tar::extractTarGz((tmp / "b.tar.gz").string(), (tmp / "out").string(), "auto");
    CHECK(x.ok && x.files == 3);
    CHECK(readFile((tmp / "out/d2k").string()).size() == 8 && fs::is_symlink(tmp / "out/libSDL3.so.0"));
#ifndef _WIN32
    CHECK((fs::status(tmp / "out/d2k").permissions() & fs::perms::owner_exec) != fs::perms::none);
    CHECK(readFile((tmp / "out/libSDL3.so.0").string()).size() == 3);  // through the link
#endif
    // Refused: a link leaving its folder, a path leaving the destination, a damaged gzip.
    for (int k = 0; k < 2; ++k) {
        std::vector<std::uint8_t> e;
        if (k == 0) tarAdd(e, "a/lib", '2', "", 0777, "../../etc/passwd");
        else tarAdd(e, "a/../../evil", '0', "x", 0644);
        e.resize(e.size() + 1024, 0);
        CHECK(!tar::parse(e, entries, err));
    }
    auto broken = gz;
    broken[broken.size() - 9] ^= 0xff;  // the last data byte: CRC mismatch
    CHECK(!tar::gunzip(broken, back, err) && !err.empty());
    std::error_code ec;
    fs::remove_all(tmp, ec);
}

void testFsSafe() {
    using namespace d2k::formats;
    // Long-path form (Windows): only absolute drive / UNC paths near MAX_PATH change; slashes become backslashes.
    const std::string deep = "E:\\Games\\QuiverLauncher-win-Portable\\Apps\\Dune2000-OpenD2K\\" + std::string(220, 'a');
    CHECK(longPathSafe(deep, true) == "\\\\?\\" + deep);
    CHECK(longPathSafe(deep, false) == deep);
    CHECK(longPathSafe("E:\\Games\\x", true) == "E:\\Games\\x");
    CHECK(longPathSafe("E:/" + std::string(250, 'b'), true) == "\\\\?\\E:\\" + std::string(250, 'b'));
    CHECK(longPathSafe("\\\\?\\" + deep, true) == "\\\\?\\" + deep);
    CHECK(longPathSafe("\\\\srv\\share\\" + std::string(250, 'c'), true) == "\\\\?\\UNC\\srv\\share\\" + std::string(250, 'c'));
    CHECK(longPathSafe(std::string(300, 'r'), true) == std::string(300, 'r'));  // relative: unchanged
    // retryFs: succeeds after transient errors, gives up after `attempts`, sleeps between tries only.
    {
        int calls = 0, sleeps = 0;
        std::error_code ec = retryFs([&] { return ++calls < 3 ? std::make_error_code(std::errc::permission_denied) : std::error_code(); },
                                     [&](int) { ++sleeps; }, 5);
        CHECK(!ec && calls == 3 && sleeps == 2);
        calls = sleeps = 0;
        ec = retryFs([&] { ++calls; return std::make_error_code(std::errc::permission_denied); }, [&](int) { ++sleeps; }, 4);
        CHECK(ec && calls == 4 && sleeps == 3);
        calls = 0;
        ec = retryFs([&] { ++calls; return std::make_error_code(std::errc::permission_denied); }, [&](int) {}, 1);
        CHECK(ec && calls == 1);
    }
}

void testZipReader() {
    namespace fs = std::filesystem;
    namespace zip = d2k::formats::zip;
    CHECK(zip::crc32("123456789", 9) == 0xCBF43926u);
    CHECK(zip::safeRelativePath("a/./b//c.png") == "a/b/c.png");
    for (const char* bad : {"../x", "a/../../x", "/etc/passwd", "C:/x", "a\\..\\x", "a/..", ".."}) CHECK(zip::safeRelativePath(bad).empty());

    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_zip_test");
    fs::create_directories(tmp);
    auto writeZip = [&](const std::string& name, const TestZip& z) {
        const auto bytes = z.finish();
        std::ofstream(tmp / name, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        return (tmp / name).string();
    };
    // A good pack: folder entry, stored files, a deflated file; a stray top-level file outside
    // the prefix is skipped.
    TestZip good;
    good.stored("opend2k-redesign/", "", 040755);
    good.stored("opend2k-redesign/pack.ini", "name=Test\nscale=2\n");
    good.stored("opend2k-redesign/DATA/12.png", std::string("\x89PNG fake", 9));
    const std::string text = "hello hello hello hello hello deflate in OpenD2K!\n";
    good.add("opend2k-redesign/models/readme.txt",
             {0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0xc0, 0x41, 0xa6, 0xa4, 0xa6, 0xe5, 0x24, 0x96, 0xa4,
              0x2a, 0x64, 0xe6, 0x29, 0xf8, 0x17, 0xa4, 0xe6, 0xb9, 0x18, 0x79, 0x2b, 0x72, 0x01, 0x00},
             std::uint32_t(text.size()), 0x155182c9u, 8);
    good.stored("README-outside.txt", "not part of the pack");
    const std::string goodZip = writeZip("good.zip", good);
    d2k::formats::zip::Archive a;
    std::string err;
    CHECK(a.open(goodZip, err) && a.entries().size() == 5);
    int progressCalls = 0;
    auto r = zip::extractAll(goodZip, (tmp / "out").string(), "opend2k-redesign/", [&](std::uint64_t, std::uint64_t) {
        ++progressCalls;
        return true;
    });
    CHECK(r.ok && r.files == 3 && progressCalls > 0);
    CHECK(d2k::formats::readFile((tmp / "out/pack.ini").string()).size() == 18);
    const auto inflated = d2k::formats::readFile((tmp / "out/models/readme.txt").string());
    CHECK(std::string(inflated.begin(), inflated.end()) == text);
    CHECK(!fs::exists(tmp / "out/README-outside.txt") && !fs::exists(tmp / "out/opend2k-redesign"));

    // Corrupt CRC -> error.
    TestZip crc;
    crc.add("p/pack.ini", {'a', 'b'}, 2, 0x12345678u, 0);
    r = zip::extractAll(writeZip("crc.zip", crc), (tmp / "crc").string(), "p");
    CHECK(!r.ok && r.error.find("CRC") != std::string::npos);

    // Path traversal: one bad entry refuses the whole archive and nothing is written.
    for (const char* evil : {"opend2k-redesign/../../evil.txt", "/abs.txt", "opend2k-redesign/..\\evil.txt", "C:evil.txt"}) {
        TestZip t;
        t.stored("opend2k-redesign/pack.ini", "x");
        t.stored(evil, "pwned");
        r = zip::extractAll(writeZip("evil.zip", t), (tmp / "evil/out").string(), "");
        CHECK(!r.ok && r.error.find("unsafe") != std::string::npos);
        CHECK(!fs::exists(tmp / "evil.txt") && !fs::exists(tmp / "evil/evil.txt") && !fs::exists(tmp / "evil/out/opend2k-redesign/pack.ini"));
    }
    // Symlinks are refused.
    TestZip link;
    link.stored("p/pack.ini", "x");
    link.stored("p/escape", "/etc", 0120777);
    r = zip::extractAll(writeZip("link.zip", link), (tmp / "link").string(), "p");
    CHECK(!r.ok && r.error.find("link") != std::string::npos);
    // Cancel from the progress callback.
    r = zip::extractAll(goodZip, (tmp / "cancel").string(), "opend2k-redesign", [](std::uint64_t, std::uint64_t) { return false; });
    CHECK(!r.ok && r.cancelled);
    // Not a zip.
    std::ofstream(tmp / "junk.zip") << "this is not a zip file at all, just text";
    CHECK(!a.open((tmp / "junk.zip").string(), err) && !err.empty());
    std::error_code ec;
    fs::remove_all(tmp, ec);
}

void testNsisSynthetic() {
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_nsis_synthetic");
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    const auto exe = syntheticInstaller();
    std::ofstream((tmp / "setup.exe").string(), std::ios::binary)
        .write(reinterpret_cast<const char*>(exe.data()), std::streamsize(exe.size()));
    const auto a = d2k::formats::nsis::open((tmp / "setup.exe").string());
    CHECK(!a.unicode && a.layout == d2k::formats::nsis::Layout::NonSolid && a.entrySize == 28);
    CHECK(a.files.size() == 1 && a.files[0].path == "sub/a.txt" && a.skipped == 2);
    const auto r = d2k::formats::nsis::extract(a, (tmp / "out").string());
    CHECK(r.ok && r.files == 1);
    CHECK(d2k::formats::readFile((tmp / "out/sub/a.txt").string()) == std::vector<std::uint8_t>({'h', 'e', 'l', 'l', 'o'}));
    CHECK(!fs::exists(tmp / "evil.txt") && !fs::exists(tmp / "x.txt"));

    // Error kinds (the UI picks its message from them): a cut-off download, a bit-rotted one, a foreign file.
    using d2k::formats::nsis::ErrorKind;
    auto kindOf = [&](const std::vector<std::uint8_t>& bytes) {
        const std::string path = (tmp / "bad.exe").string();
        { std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size())); }
        try {
            const auto ar = d2k::formats::nsis::open(path);
            return d2k::formats::nsis::extract(ar, (tmp / "bad-out").string()).errorKind;
        } catch (const d2k::formats::nsis::Error& e) {
            return e.kind();
        }
    };
    CHECK(kindOf(std::vector<std::uint8_t>(exe.begin(), exe.end() - 10)) == ErrorKind::Truncated);
    CHECK(kindOf(std::vector<std::uint8_t>(exe.begin(), exe.end() - 30)) == ErrorKind::Truncated);
    CHECK(kindOf(std::vector<std::uint8_t>(5000, 0x41)) == ErrorKind::NotAnInstaller);
    CHECK(kindOf(std::vector<std::uint8_t>()) == ErrorKind::NotAnInstaller);
    try {
        d2k::formats::nsis::open((tmp / "missing.exe").string());
        CHECK(false);
    } catch (const d2k::formats::nsis::Error& e) {
        CHECK(e.kind() == ErrorKind::IO);
    }
    fs::remove_all(tmp);
}

// ---- the original CD import: PKWARE DCL (blast), InstallShield 3 .Z, ISO 9660 -------------------

// In-memory byte source.
class MemSource final : public d2k::formats::ByteSource {
public:
    explicit MemSource(std::vector<std::uint8_t> d) : d_(std::move(d)) {}
    std::uint64_t size() const override { return d_.size(); }
    bool read(std::uint64_t off, void* dst, std::size_t n) override {
        if (off > d_.size() || n > d_.size() - off) return false;
        std::memcpy(dst, d_.data() + off, n);
        return true;
    }

private:
    std::vector<std::uint8_t> d_;
};

// A DCL stream with uncoded literals only (header 0, dictionary 4): per byte a 0 bit and the 8 bits
// low first; the end marker is a 1 bit, length symbol 15 (seven 0 bits: the inverted all-ones code)
// and 8 one bits (length 519).
std::vector<std::uint8_t> dclLiterals(const std::string& text) {
    std::vector<int> bits;
    for (unsigned char c : text) {
        bits.push_back(0);
        for (int i = 0; i < 8; ++i) bits.push_back((c >> i) & 1);
    }
    bits.push_back(1);
    for (int i = 0; i < 7; ++i) bits.push_back(0);
    for (int i = 0; i < 8; ++i) bits.push_back(1);
    while (bits.size() % 8) bits.push_back(0);
    std::vector<std::uint8_t> out = {0, 4};
    for (std::size_t i = 0; i < bits.size(); i += 8) {
        std::uint8_t b = 0;
        for (int j = 0; j < 8; ++j) b = std::uint8_t(b | (bits[i + j] << j));
        out.push_back(b);
    }
    return out;
}

void testBlast() {
    using d2k::formats::is3::explode;
    // The example stream from the PKWARE DCL documentation (quoted in blast.c).
    const std::uint8_t doc[] = {0x00, 0x04, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f};
    const auto a = explode(doc, sizeof doc);
    CHECK(std::string(a.begin(), a.end()) == "AIAIAIAIAIAIA");
    const auto lit = dclLiterals("hello, IS3");
    const auto b = explode(lit.data(), lit.size(), 10);
    CHECK(std::string(b.begin(), b.end()) == "hello, IS3");
    bool threw = false;
    try {
        explode(lit.data(), lit.size() - 2, 10);  // cut short: no end marker
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        explode(lit.data(), lit.size(), 4);  // more output than the entry announces
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

// A tiny InstallShield 3 archive laid out like SETUP.Z: header, file data, directory table, file table.
std::vector<std::uint8_t> syntheticIs3(const std::vector<std::pair<std::string, std::vector<std::string>>>& tree) {
    auto put16 = [](std::vector<std::uint8_t>& v, std::size_t at, std::uint32_t x) {
        v[at] = std::uint8_t(x);
        v[at + 1] = std::uint8_t(x >> 8);
    };
    auto put32 = [](std::vector<std::uint8_t>& v, std::size_t at, std::uint32_t x) {
        for (int i = 0; i < 4; ++i) v[at + i] = std::uint8_t(x >> (8 * i));
    };
    std::vector<std::uint8_t> z(255, 0);
    put32(z, 0, d2k::formats::is3::kSignature);
    struct F { std::uint16_t dir; std::string name; std::uint32_t size, csize, off; };
    std::vector<F> files;
    for (std::size_t d = 0; d < tree.size(); ++d)
        for (const std::string& name : tree[d].second) {
            const std::string content = "<" + tree[d].first + "/" + name + ">";
            const auto packed = dclLiterals(content);
            files.push_back({std::uint16_t(d), name, std::uint32_t(content.size()), std::uint32_t(packed.size()), std::uint32_t(z.size())});
            z.insert(z.end(), packed.begin(), packed.end());
        }
    const std::size_t dirOff = z.size();
    for (const auto& [dir, names] : tree) {
        const std::size_t at = z.size(), entry = 6 + dir.size() + 5;
        z.resize(at + entry, 0);
        put16(z, at, std::uint32_t(names.size()));
        put16(z, at + 2, std::uint32_t(entry));
        put16(z, at + 4, std::uint32_t(dir.size()));
        std::memcpy(z.data() + at + 6, dir.data(), dir.size());
    }
    const std::size_t fileOff = z.size();
    for (const F& f : files) {
        const std::size_t at = z.size(), entry = 0x1E + f.name.size() + 13;
        z.resize(at + entry, 0);
        put16(z, at + 0x01, f.dir);
        put32(z, at + 0x03, f.size);
        put32(z, at + 0x07, f.csize);
        put32(z, at + 0x0B, f.off);
        put16(z, at + 0x0F, 0x2169);  // DOS date / time
        put16(z, at + 0x11, 0x9403);
        put32(z, at + 0x13, 0x80);
        put16(z, at + 0x17, std::uint32_t(entry));
        z[at + 0x1D] = std::uint8_t(f.name.size());
        std::memcpy(z.data() + at + 0x1E, f.name.data(), f.name.size());
    }
    put16(z, 0x0C, std::uint32_t(files.size()));
    put32(z, 0x12, std::uint32_t(z.size()));
    put32(z, 0x29, std::uint32_t(dirOff));
    put32(z, 0x2D, std::uint32_t(fileOff - dirOff));
    put16(z, 0x31, std::uint32_t(tree.size()));
    put32(z, 0x33, std::uint32_t(fileOff));
    put32(z, 0x37, std::uint32_t(z.size() - fileOff));
    return z;
}

void testIs3Synthetic() {
    namespace is3 = d2k::formats::is3;
    const auto bytes = syntheticIs3({{"API", {"NL.CFG"}}, {"DUNE", {"DUNE2000.EXE", "README.TXT"}}, {"DUNE\\Data\\bin", {"VARS.BIN"}}});
    MemSource src(bytes);
    CHECK(is3::isArchive(src));
    const is3::Archive a = is3::open(src);
    CHECK(a.size == bytes.size() && a.dirs.size() == 3 && a.dirs[2] == "DUNE/Data/bin");
    CHECK(a.files.size() == 4 && a.files[3].path == "DUNE/Data/bin/VARS.BIN" && a.files[3].dir == 2 && a.files[3].attributes == 0x80);
    for (const is3::File& f : a.files) {  // (the content spells the directory with '\')
        const auto d = is3::readFile(src, f);
        std::string got(d.begin(), d.end());
        std::replace(got.begin(), got.end(), '\\', '/');
        CHECK(got == "<" + f.path + ">");
    }
    const auto v = is3::readFile(src, a.files[3]);
    CHECK(std::string(v.begin(), v.end()) == "<DUNE\\Data\\bin/VARS.BIN>");
    CHECK(a.compressedTotal() > 0);

    auto throws = [](std::vector<std::uint8_t> b) {
        MemSource m(std::move(b));
        try {
            is3::open(m);
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    auto bad = bytes;
    bad[0] ^= 0xFF;  // signature
    CHECK(throws(bad));
    bad = bytes;
    bad[0x29] = 0xFF, bad[0x2A] = 0xFF, bad[0x2B] = 0xFF;  // directory table outside the file
    CHECK(throws(bad));
    CHECK(throws(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + 40)));
    bad = bytes;
    bad.resize(bytes.size() - 8);  // truncated: header size > file
    CHECK(throws(bad));
}

// A tiny ISO 9660 image: sectors 16 PVD, [17 Joliet SVD], terminator, root directory at 20,
// SETUP/ at 21, file data from 22: README.TXT;1, SETUP/SETUP.Z;1.
std::vector<std::uint8_t> syntheticIso(bool joliet) {
    constexpr std::size_t S = 2048;
    std::vector<std::uint8_t> img(26 * S, 0);
    auto both32 = [&](std::size_t at, std::uint32_t x) {
        for (int i = 0; i < 4; ++i) {
            img[at + i] = std::uint8_t(x >> (8 * i));
            img[at + 7 - i] = std::uint8_t(x >> (8 * i));
        }
    };
    auto record = [&](std::size_t at, std::uint32_t lba, std::uint32_t size, bool dir, const std::string& name, bool ucs2) {
        std::string n = name;
        if (ucs2) {
            n.clear();
            for (char c : name) n += std::string("\0", 1) + c;
        }
        const std::size_t len = 33 + n.size() + ((33 + n.size()) % 2);
        img[at] = std::uint8_t(len);
        both32(at + 2, lba);
        both32(at + 10, size);
        img[at + 25] = dir ? 2 : 0;
        img[at + 32] = std::uint8_t(n.size());
        std::memcpy(img.data() + at + 33, n.data(), n.size());
        return len;
    };
    auto dirSector = [&](std::uint32_t lba, std::uint32_t parent, bool ucs2, const std::vector<std::tuple<std::uint32_t, std::uint32_t, bool, std::string>>& items) {
        std::size_t at = lba * S;
        at += record(at, lba, S, true, std::string("\0", 1), false);
        at += record(at, parent, S, true, std::string("\1", 1), false);
        for (const auto& [l, sz, d, nm] : items) at += record(at, l, sz, d, nm, ucs2);
    };
    const std::string readme = "readme", setupz = "IS3";
    std::memcpy(img.data() + 22 * S, readme.data(), readme.size());
    std::memcpy(img.data() + 23 * S, setupz.data(), setupz.size());
    auto vd = [&](std::uint32_t lba, std::uint8_t type, std::uint32_t root) {
        std::uint8_t* v = img.data() + lba * S;
        v[0] = type;
        std::memcpy(v + 1, "CD001", 5);
        v[6] = 1;
        if (type == 255) return;
        std::memset(v + 40, ' ', 32);
        std::memcpy(v + 40, "DUNE2000", 8);
        record(lba * S + 156, root, S, true, std::string("\0", 1), false);
        if (type == 2) std::memcpy(v + 88, "%/E", 3);
    };
    vd(16, 1, 20);
    dirSector(20, 20, false, {{21, S, true, "SETUP"}, {22, 6, false, "README.TXT;1"}});
    dirSector(21, 20, false, {{23, 3, false, "SETUP.Z;1"}, {22, 6, false, "NOEXT.;1"}});
    if (joliet) {  // the Joliet tree (24, 25): mixed-case names
        vd(17, 2, 24);
        vd(18, 255, 0);
        dirSector(24, 24, true, {{25, S, true, "Setup"}, {22, 6, false, "ReadMe.txt"}});
        dirSector(25, 24, true, {{23, 3, false, "Setup.z"}});
    } else {
        vd(17, 255, 0);
    }
    return img;
}

// The same image as a raw MODE1 track (2352-byte sectors: sync, header, 2048 data, EDC/ECC left 0).
std::vector<std::uint8_t> rawTrack(const std::vector<std::uint8_t>& iso) {
    std::vector<std::uint8_t> raw;
    for (std::size_t s = 0; s < iso.size() / 2048; ++s) {
        std::uint8_t h[16] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 2, 0, 1};
        raw.insert(raw.end(), h, h + 16);
        raw.insert(raw.end(), iso.begin() + std::ptrdiff_t(s * 2048), iso.begin() + std::ptrdiff_t((s + 1) * 2048));
        raw.resize(raw.size() + 288, 0);
    }
    return raw;
}

void testIso9660Synthetic() {
    namespace iso = d2k::formats::iso9660;
    for (int variant = 0; variant < 3; ++variant) {  // plain, raw MODE1 track, Joliet
        auto img = syntheticIso(variant == 2);
        if (variant == 1) img = rawTrack(img);
        iso::Image im;
        CHECK(im.open(std::make_unique<MemSource>(img)));
        CHECK(im.volumeId() == "DUNE2000");
        CHECK(im.joliet() == (variant == 2));
        const iso::Entry* z = im.find("setup/setup.z");
        CHECK(z && !z->directory && z->size == 3);
        if (z) {
            auto f = im.openFile(*z);
            char b[3] = {};
            CHECK(f->size() == 3 && f->read(0, b, 3) && std::string(b, 3) == "IS3");
            CHECK(!f->read(1, b, 3));  // past the end of the file
        }
        const iso::Entry* r = im.find("README.TXT");
        CHECK(r && r->size == 6);
        if (variant == 2) CHECK(r && r->path == "ReadMe.txt" && im.find("Setup") && im.find("Setup")->directory);
        else CHECK(r && r->path == "README.TXT" && im.find("SETUP/NOEXT"));  // ";1" and a trailing '.' removed
    }
    iso::Image bad;
    CHECK(!bad.open(std::make_unique<MemSource>(std::vector<std::uint8_t>(40 * 2048, 0))));
    auto loop = syntheticIso(false);  // a directory that names its parent as a child: must not recurse forever
    {
        std::size_t at = 21 * 2048 + 34 + 34;  // SETUP's first item -> point it at the root directory
        loop[at + 25] = 2;
        for (int i = 0; i < 4; ++i) {
            loop[at + 2 + i] = std::uint8_t(20 >> (8 * i));
            loop[at + 10 + i] = std::uint8_t(2048 >> (8 * i));
        }
    }
    iso::Image l;
    CHECK(!l.open(std::make_unique<MemSource>(loop)));  // too deep: an error, no hang / crash
}

// D2K_CD_ISO=<the original Dune 2000 CD image> (skipped otherwise; CI has no game data): SETUP.Z
// opens from inside the image and every file unpacks; files that the Gruntmods 1.06 install kept
// from 1.0 must match it byte for byte.
void testCdImage(const std::string& data) {
    const char* path = std::getenv("D2K_CD_ISO");
    if (!path || !*path) {
        std::printf("D2K_CD_ISO not set: original CD image test skipped\n");
        return;
    }
    namespace iso = d2k::formats::iso9660;
    namespace is3 = d2k::formats::is3;
    iso::Image im;
    CHECK(im.open(path));
    const iso::Entry* z = im.find("SETUP/SETUP.Z");
    CHECK(z != nullptr);
    if (!z) return;
    CHECK(im.find("MISSIONS/_A1V1.MIS") && im.find("MOVIES") && im.find("MUSIC/SCORE.AUD"));
    auto src = im.openFile(*z);
    const is3::Archive a = is3::open(*src);
    CHECK(a.files.size() > 1000);
    std::size_t done = 0, same = 0, compared = 0;
    for (const is3::File& f : a.files) {
        std::vector<std::uint8_t> bytes;
        try {
            bytes = is3::readFile(*src, f);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s: %s\n", f.path.c_str(), e.what());
            continue;
        }
        ++done;
        // The installed copy: "DUNE/Data/X" -> <data>/X (Gruntmods 1.06 changed some of them).
        const std::string prefix = "DUNE/Data/";
        if (f.path.compare(0, prefix.size(), prefix) == 0 && std::filesystem::exists(data)) {
            std::string p = data;
            std::string rest = f.path.substr(prefix.size());
            for (std::size_t s; (s = rest.find('/')) != std::string::npos; rest = rest.substr(s + 1)) {
                p = d2k::formats::findFileNoCase(p, rest.substr(0, s));
                if (p.empty()) break;
            }
            if (!p.empty()) p = d2k::formats::findFileNoCase(p, rest);
            if (!p.empty()) {
                ++compared;
                same += d2k::formats::readFile(p) == bytes;
            }
        }
    }
    CHECK(done == a.files.size());
    std::printf("CD image %s: %zu files unpacked; %zu of %zu identical to the installed data\n", im.volumeId().c_str(), done, same, compared);
    if (compared) CHECK(same * 10 > compared * 8);  // most data files are unchanged since 1.0
}

// The Gruntmods 1.6.7 installer next to the installed game (skipped if absent): a few files
// unpacked from it must equal the installed copy byte for byte.
void testNsisInstaller(const std::string& data) {
    namespace fs = std::filesystem;
    const std::string exe = data + "/../../Dune 2000 Gruntmods Edition 1.6.7.exe";
    if (!fs::exists(exe)) {
        std::puts("Gruntmods installer not found, skipping NSIS installer test");
        return;
    }
    using namespace d2k::formats;
    const auto a = nsis::open(exe);
    std::printf("installer: %s\n", a.describe().c_str());
    CHECK(a.unicode && a.layout == nsis::Layout::Chunked64 && a.entrySize == 36 && a.files.size() > 14000);
    const char* want[] = {"Dune 2000/DUNE2000.DAT", "Dune 2000/data/bin/Templates.bin", "Dune 2000/data/UI_DATA/menus.uib",
                          "Dune 2000/data/maps/_H5V1.MIS", "Dune 2000/version.txt"};
    auto wanted = [&](const nsis::File& f) {
        for (const char* w : want)
            if (std::equal(f.path.begin(), f.path.end(), w, w + std::strlen(w),
                           [](char x, char y) { return std::tolower((unsigned char)x) == std::tolower((unsigned char)y); }))
                return true;
        return false;
    };
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_nsis_gruntmods");
    fs::remove_all(tmp);
    nsis::ExtractOptions opt;
    opt.filter = wanted;
    const auto r = nsis::extract(a, tmp.string(), opt);
    if (!r.ok) std::fprintf(stderr, "installer extract failed: %s\n", r.error.c_str());
    CHECK(r.ok && r.files == std::size(want));
    for (const nsis::File& f : a.files) {
        if (!wanted(f)) continue;
        const std::string rel = f.path.substr(std::strlen("Dune 2000/"));
        const std::string installed = findFileNoCase((fs::path(data).parent_path() / fs::path(rel).parent_path()).string(),
                                                     fs::path(rel).filename().string());
        CHECK(!installed.empty() && readFile((tmp / f.path).string()) == readFile(installed));
    }
    fs::remove_all(tmp);
    // Cancelling from the progress callback stops at once.
    int calls = 0;
    const auto c = nsis::extract(a, tmp.string(), {}, [&](const nsis::Progress&) { return ++calls < 3; });
    CHECK(!c.ok && c.cancelled && c.files < 3);
    fs::remove_all(tmp);
}

// Format80 / LCW (formats/vqa.hpp): every command, absolute and relative forms.
void testFormat80() {
    using d2k::formats::decompressFormat80;
    std::vector<std::uint8_t> out;
    // literals "ABC", short back copy (3 from 3 back), fill 4 x 'Z', long copy 0xFF (5 from 0),
    // 0xC0 copy (3 from offset 1), end.
    const std::vector<std::uint8_t> abs = {0x83, 'A', 'B', 'C', 0x00, 0x03, 0xFE, 4, 0, 'Z', 0xFF, 5, 0, 0, 0,
                                           0xC0, 1, 0, 0x80};
    CHECK(decompressFormat80(abs, out, 100, false));
    CHECK(std::string(out.begin(), out.end()) == "ABCABCZZZZABCABBCA");
    // Relative: the 0xFF / 0xC0 offsets count back from the write position.
    const std::vector<std::uint8_t> rel = {0x83, 'A', 'B', 'C', 0xFF, 4, 0, 3, 0, 0xC0, 2, 0, 0x80};
    CHECK(decompressFormat80(rel, out, 100, true));
    CHECK(std::string(out.begin(), out.end()) == "ABCABCACAC");
    // A back reference before the start is refused; output stops at maxOut.
    CHECK(!decompressFormat80(std::vector<std::uint8_t>{0x00, 0x05, 0x80}, out, 100, false));
    CHECK(decompressFormat80(abs, out, 5, false) && out.size() == 5);
}

// A PC cutscene (skipped without the movie files): T_TITL_E.VQA from the game's movies folder,
// D2K_MOVIES_DIR, or the app-managed folder.
void testVqaMovie(const std::string& data) {
    namespace fs = std::filesystem;
    std::vector<std::string> dirs = {data + "/../movies"};
    if (const char* env = std::getenv("D2K_MOVIES_DIR")) dirs.insert(dirs.begin(), env);
    if (const char* home = std::getenv("HOME")) dirs.push_back(std::string(home) + "/Library/Application Support/d2k-mac/Dune 2000/Movies");
    std::string path;
    for (const auto& d : dirs) {
        const std::string p = fs::exists(d) ? d2k::formats::findFileNoCase(d, "T_TITL_E.VQA") : std::string();
        std::error_code ec;
        if (!p.empty() && fs::file_size(p, ec) > 0) { path = p; break; }
    }
    if (path.empty()) {
        std::puts("T_TITL_E.VQA not found, skipping VQA movie test");
        return;
    }
    d2k::formats::VqaDecoder d;
    CHECK(d.open(path));
    const auto& h = d.header();
    CHECK(h.version == 2 && h.width == 640 && h.height == 400 && h.blockW == 4 && h.blockH == 4 && h.fps == 15);
    CHECK(h.hicolor() && h.colors == 0 && h.frames == 96);
    CHECK(h.hasAudio() && h.sampleRate == 22050 && h.channels == 1 && h.bits == 16);
    auto fnv = [](const std::vector<std::uint32_t>& v) {
        std::uint64_t x = 1469598103934665603ull;
        for (std::uint32_t p : v)
            for (int i = 0; i < 4; ++i) { x ^= (p >> (8 * i)) & 255; x *= 1099511628211ull; }
        return x;
    };
    int frames = 0;
    std::size_t samples = 0;
    std::uint64_t h40 = 0, last = 0;
    while (d.nextFrame()) {
        samples += d.takeAudio().size();
        if (d.frameIndex() == 40) h40 = fnv(d.pixels());
        last = fnv(d.pixels());
        ++frames;
    }
    std::printf("VQA %s: %d frames, %zu samples\n", path.c_str(), frames, samples);
    CHECK(d.error().empty());
    CHECK(frames == 96 && samples == 141120);
    // Frame 40 (first codebook) and the last frame (after the VQFL codebook switch at 76).
    CHECK(h40 == 0x66ae07b6bfef417aull);
    CHECK(last == 0x22bfd3bb54a08a35ull);
}

// A PS1 cutscene (skipped without the disc image game/ps1/*.cue): A_LOSE.STR frame 9.
void testPs1Movie(const std::string& data) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(data) / "../../ps1";
    std::string cue;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.path().extension() == ".cue") cue = e.path().string();
    if (cue.empty()) {
        std::puts("PS1 disc image not found, skipping STR test");
        return;
    }
    using namespace d2k::formats::ps1;
    Disc disc;
    CHECK(disc.open(cue));
    CHECK(disc.fat().size() == 762);
    const FatEntry* e = disc.xaEntry("A_LOSE.STR");
    CHECK(e != nullptr);
    if (!e) return;
    StrDecoder st;
    CHECK(st.open(disc, *e));
    CHECK(st.width() == 320 && st.height() == 208 && st.sampleRate() == 18900 && st.channels() == 1);
    for (int i = 0; i < 10; ++i) CHECK(st.nextFrame());
    double r = 0, g = 0, b = 0;
    for (std::uint32_t p : st.pixels()) { r += (p >> 16) & 255; g += (p >> 8) & 255; b += p & 255; }
    const double n = double(st.pixels().size());
    // Means of the decoded picture (float IDCT: compared with a tolerance).
    std::printf("STR A_LOSE frame 9: mean RGB %.2f %.2f %.2f\n", r / n, g / n, b / n);
    CHECK(std::abs(r / n - 88.15) < 0.5 && std::abs(g / n - 79.12) < 0.5 && std::abs(b / n - 72.06) < 0.5);
    CHECK(st.takeAudio().size() == 12096);  // three 4032-sample XA sectors so far
}

// PS1 speech (formats/ps1_sound.hpp): SPU ADPCM decoding of hand-built blocks and the
// PC name -> bank slot table. Synthetic, always run.
void testPs1SpeechSynthetic() {
    using namespace d2k::formats::ps1;
    // Block 1: filter 0, shift 12 -> samples are the raw nibbles (signed): 1, -1, 7, -8, then 0.
    // Block 2: filter 1 (60/64), shift 12, all nibbles 0 -> decays from the previous sample;
    //          end flag set. Block 3 must not be decoded.
    std::uint8_t blocks[48] = {};
    blocks[0] = 0x0C;
    blocks[2] = 0xF1;  // low nibble first: 1, then 0xF = -1
    blocks[3] = 0x87;  // 7, then 0x8 = -8
    blocks[16] = 0x1C;
    blocks[17] = 0x01;  // end
    blocks[32] = 0x0C;
    blocks[34] = 0x11;
    const std::vector<std::int16_t> pcm = decodeSpuAdpcm(blocks);
    CHECK(pcm.size() == 56);
    if (pcm.size() == 56) {
        CHECK(pcm[0] == 1 && pcm[1] == -1 && pcm[2] == 7 && pcm[3] == -8 && pcm[4] == 0 && pcm[27] == 0);
        CHECK(pcm[28] == 0);  // (0*60 + 32) >> 6
    }
    // Shift 0 = full scale; the filter keeps the running value and clamps at 16 bits.
    std::uint8_t loud[16] = {0x00, 0x00, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77};
    loud[0] = 0x40;  // filter 4 (122/64, -60/64), shift 0
    const std::vector<std::int16_t> l = decodeSpuAdpcm(loud);
    CHECK(l.size() == 28 && l[0] == 28672 && l[1] == 32767 && l[27] <= 32767);
    // A partial trailing block is ignored.
    CHECK(decodeSpuAdpcm(std::span<const std::uint8_t>(blocks, 15)).empty());

    std::string bank;
    int slot = -1;
    CHECK(speechSlotFor("AI_ATACK", bank, slot) && bank == "satr" && slot == 138);
    CHECK(speechSlotFor("hi_power", bank, slot) && bank == "shar" && slot == 120);
    CHECK(speechSlotFor("O_SSEL1.AUD", bank, slot) && bank == "sord" && slot == 67);
    CHECK(speechSlotFor("A_VSEL1", bank, slot) && bank == "satr" && slot == 61);
    CHECK(speechSlotFor("G_SCONF2", bank, slot) && bank == "satr" && slot == 90);
    CHECK(speechSlotFor("AI_ENEMY", bank, slot) && bank == "matr" && slot == 1);
    CHECK(speechSlotFor("OI_ENEMY", bank, slot) && bank == "sord" && slot == 151);
    CHECK(!speechSlotFor("AI_MAP1A", bank, slot));
    CHECK(!speechSlotFor("AI_GLOAD", bank, slot));
    CHECK(!speechSlotFor("S01V1-00", bank, slot));
    CHECK(!speechSlotFor("mgun2", bank, slot));
    CHECK(!speechSlotFor("", bank, slot));
}

// PS1 speech from the Russian disc (skipped without game/ps1/*.cue).
void testPs1Speech(const std::string& data) {
    namespace fs = std::filesystem;
    std::string cue;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::path(data) / "../../ps1", ec))
        if (e.path().extension() == ".cue") cue = e.path().string();
    if (cue.empty()) {
        std::puts("PS1 disc image not found, skipping PS1 speech test");
        return;
    }
    using namespace d2k::formats::ps1;
    SpeechBanks sb;
    CHECK(!sb.clip("AI_ATACK"));  // not open yet
    CHECK(sb.open(cue));
    CHECK(sb.slotCount("satr") == 150 && sb.slotCount("matr") == 4);
    for (const char* name : {"AI_ATACK", "HI_REINF", "OI_1MIN", "A_VSEL1", "H_ECONF2", "G_SSEL1", "AI_HATTK"}) {
        const auto c = sb.clip(name);
        CHECK(c.has_value());
        if (!c) continue;
        const double sec = double(c->samples.size()) / c->sampleRate;
        CHECK(c->sampleRate == kSpeechSampleRate && c->channels == 1 && sec > 0.3 && sec < 4.0);
        CHECK(c->samples.back() != 0);  // zero padding trimmed
        int peak = 0;
        for (std::int16_t v : c->samples) peak = std::max(peak, std::abs(int(v)));
        CHECK(peak > 2000);
    }
    const auto overflow = sb.slotClip("shar", 150);  // count 150 on this disc -> matr 0
    const auto matr0 = sb.slotClip("matr", 0);
    CHECK(overflow && matr0 && overflow->samples == matr0->samples);
    CHECK(!sb.clip("AI_MAP1A"));
    CHECK(!sb.clip("O_SSEL1"));  // the Russian banks have no saboteur lines
}

// PS1 3D models (formats/ps1_models.hpp) from both discs when present (game/ps1, game/ps1-en).
void testPs1Models(const std::string& data) {
    namespace fs = std::filesystem;
    int discs = 0;
    for (const char* sub : {"../../ps1", "../../ps1-en"}) {
        std::string cue;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(fs::path(data) / sub, ec))
            if (e.path().extension() == ".cue") cue = e.path().string();
        if (cue.empty()) continue;
        ++discs;
        using namespace d2k::formats::ps1;
        Disc disc;
        CHECK(disc.open(cue));
        std::vector<d2k::formats::Model3D> models;
        std::vector<ModelInfo> info;
        std::string err;
        CHECK(loadModels(disc, models, err, &info));
        if (!err.empty()) std::printf("PS1 models: %s\n", err.c_str());
        CHECK(models.size() == 35 + 16);  // + the PS1 wall pieces per link frame (wall_f0 .. wall_f15)
        if (models.size() != 35 + 16) continue;
        CHECK(models[0].name == "trike" && models[10].name == "cmbtnk" && models[14].name == "wtrap" &&
              models[34].name == "wall");
        CHECK(models[0].texW == 32 && models[10].texW == 64 && models[10].texH == 64);
        for (const auto& m : models) CHECK(!m.body.empty() && m.texture.size() == std::size_t(m.texW * m.texH));
        // Combat tank: body, a house marker (2 triangles), shadow, turret on its own pivot.
        const auto& t = models[10];
        CHECK(t.house.tris.size() == 6 && !t.shadow.empty() && !t.turret.empty());
        CHECK(t.turretPivot[1] > 8 && t.turretPivot[1] < 12);  // 80 PS1 units up = 10 px
        // Wind trap: anchored at the art box's bottom-left (z <= 0 = north of it) with no shift, as DUNE.EXE places
        // it: its ground (PS1 z 256..764) on the upper two rows of the 2x3 box (z -96..-32 px); the curtains closing
        // its back stay inside that box.
        float zmin = 1e9f, zmax = -1e9f;
        for (const auto& v : models[14].body.tris) zmin = std::min(zmin, v.pos[2]), zmax = std::max(zmax, v.pos[2]);
        CHECK(zmin > -98 && zmax < -30);
        CHECK(models[14].anchor == d2k::formats::Model3D::Anchor::ArtBottomLeft);
        // Not a mirror: the Atreides barracks' hawk faces the (south) camera: with faces wound
        // counter-clockwise seen from outside, nearly all its area faces south (+z), not north.
        CHECK(models[20].name == "a_barrak");
        float south = 0, north = 0;
        const auto& bt = models[20].body.tris;
        for (std::size_t i = 0; i + 2 < bt.size(); i += 3) {
            if (bt[i].oneSided > 0.5f) continue;
            const float ux = bt[i + 1].pos[0] - bt[i].pos[0], uy = bt[i + 1].pos[1] - bt[i].pos[1];
            const float vx = bt[i + 2].pos[0] - bt[i].pos[0], vy = bt[i + 2].pos[1] - bt[i].pos[1];
            const float nz = ux * vy - uy * vx;  // z of the right-hand normal (x area)
            (nz > 0 ? south : north) += std::fabs(nz);
        }
        CHECK(south > 5 * north);
        // The open back of a building gets one-sided curtains.
        bool curtains = false;
        for (const auto& v : models[14].body.tris) curtains |= v.oneSided > 0.5f;
        CHECK(curtains);
        CHECK(modelForUnit("COMBAT_TANK") == "cmbtnk" && modelForBuilding("ORDOS BARRACKS", "BARRACKS") == "o_barrak");
        // Marker colours: block 2 blue, block 3 red (Atreides, Harkonnen).
        CHECK(t.ps1 && t.ps1Marker[0][2] > t.ps1Marker[0][0] && t.ps1Marker[1][0] > t.ps1Marker[1][2]);
        // Wall pieces: every frame inside its cell (x 0..32, z -32..0 px); the arms reach the edges of the frame's
        // links (frame 11 = N + E corner, 15 = E + S, 12 = W + N, 13 = W + S, 10 = T W + E + S, 7 = T W + N + E).
        CHECK(models[35].name == "wall_f0" && models[50].name == "wall_f15");
        for (int f = 0; f < 16; ++f) {
            float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
            for (const auto& v : models[std::size_t(35 + f)].body.tris)
                x0 = std::min(x0, v.pos[0]), x1 = std::max(x1, v.pos[0]), z0 = std::min(z0, v.pos[2]), z1 = std::max(z1, v.pos[2]);
            CHECK(x0 > -1 && x1 < 33 && z0 > -33 && z1 < 1);
            const bool w = x0 < 1, e = x1 > 31, n = z0 < -31, sth = z1 > -1;
            static constexpr int kArms[16] = {5, 5, 5, 10, 10, 10, 5, 7, 14, 11, 13, 6, 3, 9, 15, 12};  // W1 N2 E4 S8
            CHECK((w ? 1 : 0) + (n ? 2 : 0) + (e ? 4 : 0) + (sth ? 8 : 0) == kArms[f]);
        }
    }
    if (!discs) std::puts("PS1 disc images not found, skipping PS1 model test");
}

// Community campaigns (formats/community.hpp, formats/mission_ini.hpp): synthetic data.
void testCommunitySynthetic() {
    using namespace d2k::formats;
    // Mission .ini keys (case-insensitive), [Text] by index, [Vars] in order.
    const MissionIni mi = parseMissionIni(parseIni(
        "[Basic]\r\nName=War of the Landsraad - Atreides Mission 3\r\nsideid=0\r\nBriefing=Line one_Line two\r\n"
        "TextUib=WOL_Text.uib\r\n[Data]\r\nCampaignFolder=WarOfTheLandsraad\r\nModsFolder=WOL_A\r\n"
        "ColoursFile=colours_A3.bin\r\n[Vars]\r\nInfiniteSpice=Yes\r\nSandWormShotSleep=40000\r\n[Text]\r\n"
        "2=Second\r\n0=Zero\r\n"));
    CHECK(mi.present && mi.sideId == 0 && mi.textUib == "WOL_Text.uib" && mi.modsFolder == "WOL_A");
    CHECK(mi.campaignFolder == "WarOfTheLandsraad" && mi.coloursFile == "colours_A3.bin");
    CHECK(mi.vars.size() == 2 && mi.vars[0].first == "InfiniteSpice" && mi.vars[1].second == "40000");
    CHECK(mi.text.size() == 2 && mi.text.at(0) == "Zero" && mi.text.at(2) == "Second");
    CHECK(missionBriefingText(mi.briefing) == "Line one\nLine two");

    // Mission name scheme.
    auto p = parseCommunityMissionName("War of the Landsraad - Sardaukar Mission 4");
    CHECK(p.valid && p.series == "War of the Landsraad" && p.house == "Sardaukar" && p.number == 4 && !p.bonus);
    p = parseCommunityMissionName("Coalition of Nobles - Mission 3 (Option 2)");
    CHECK(p.valid && p.series == "Coalition of Nobles" && p.number == 3 && p.option == 2 && p.house.empty());
    p = parseCommunityMissionName("AntiFremen - Mission 9 (part 2)");
    CHECK(p.valid && p.number == 9 && p.part == 2 && p.option == 0);
    p = parseCommunityMissionName("Rise Of The Mercenaries - by gruntmods.com - Mission 2");
    CHECK(p.valid && p.series == "Rise Of The Mercenaries" && p.subtitle == "by gruntmods.com" && p.number == 2);
    p = parseCommunityMissionName("Coalition of Nobles: New Enemies - Mission Bonus");
    CHECK(p.valid && p.bonus && p.series == "Coalition of Nobles: New Enemies");
    CHECK(parseCommunityMissionName("Coalition of Nobles - Bonus").bonus);
    CHECK(parseCommunityMissionName("Original Campaign - Atreides Mission 1a").valid == false);  // not a community series
    CHECK(parseCommunityMissionName("S01V1: Quality Control").valid == false);
    CHECK(parseCommunityMissionName("Test - Mission 4b").option == 2);

    // Grouping, order, alternatives, bonus, houses; progress / unlock rules.
    std::vector<CommunityMissionRef> refs = {
        {"T2", "Test - Mission 2", "Me", 1, ""},          {"T1", "Test - Mission 1", "Me", 1, ""},
        {"T3B", "Test - Mission 3 (Option 2)", "Me", 1, ""}, {"T3A", "Test - Mission 3 (Option 1)", "me", 1, ""},
        {"TB", "Test - Bonus", "Me", 1, ""},              {"T4", "Test - Mission 4", "Me", 1, ""},
        {"HA1", "Houses - Atreides Mission 1", "X", 0, ""}, {"HA2", "Houses - Atreides Mission 2", "X", 0, ""},
        {"HO1", "Houses - Ordos Mission 1", "X", 2, ""},  {"HO2", "Houses - Ordos Mission 2", "X", 2, ""},
        {"S1", "Single - Mission 1", "Y", 0, ""},
    };
    const auto camps = buildCommunityCampaigns(refs, "");
    CHECK(camps.size() == 3);  // Houses - Atreides, Houses - Ordos, Test (Single has one mission)
    if (camps.size() == 3) {
        CHECK(camps[0].name == "Houses - Atreides" && camps[1].name == "Houses - Ordos" && camps[1].side == 2);
        const CommunityCampaign& t = camps[2];
        CHECK(t.name == "Test" && t.id == "test" && t.author == "Me" && t.steps.size() == 5);
        if (t.steps.size() == 5) {
            CHECK(t.steps[0].stems == std::vector<std::string>{"T1"} && t.steps[1].stems == std::vector<std::string>{"T2"});
            CHECK((t.steps[2].stems == std::vector<std::string>{"T3A", "T3B"}));  // alternatives, option order
            CHECK(t.steps[3].stems == std::vector<std::string>{"T4"} && t.steps[4].bonus);
        }
        CommunityProgress pr;
        CHECK(communityStepUnlocked(t, 0, pr) && !communityStepUnlocked(t, 1, pr));
        CHECK(communityNextStep(t, pr) == 0 && communityRequiredSteps(t) == 4);
        pr.markWon("test", "T1");
        pr.markWon("test", "t2");
        CHECK(communityStepUnlocked(t, 2, pr) && !communityStepUnlocked(t, 3, pr));
        pr.markWon("TEST", "T3B");  // either alternative wins the step
        CHECK(communityStepWon(t, 2, pr) && communityStepUnlocked(t, 3, pr) && !communityStepUnlocked(t, 4, pr));
        CHECK(communityNextStep(t, pr) == 3 && communityWonSteps(t, pr) == 3);
        pr.markWon("test", "T4");
        CHECK(communityStepUnlocked(t, 4, pr) && communityWonSteps(t, pr) == 4);  // bonus open, not required
        // Round trip through the progress file.
        const std::string path = (std::filesystem::temp_directory_path() / "d2k_community_progress_test.ini").string();
        CHECK(pr.save(path));
        const CommunityProgress back = CommunityProgress::load(path);
        CHECK(back.won == pr.won && back.isWon("test", "t3b"));
        std::filesystem::remove(path);
    }
    const auto chinese = buildCommunityCampaigns({{"Z1", "沙海 - 任务 1", {}, 0, {}, {}},
                                                  {"Z2", "沙海 - 任务 2", {}, 0, {}, {}}}, "");
    CHECK(chinese.size() == 1);
    if (chinese.size() == 1) {
        const auto& campaign = chinese.front();
        const auto path = std::filesystem::temp_directory_path() / "d2k_chinese_campaign_progress.ini";
        CommunityProgress progress;
        progress.markWon(campaign.id, "Z1");
        CHECK(progress.save(path.string()));
        const auto reopened = CommunityProgress::load(path.string());
        CHECK(reopened.isWon(campaign.id, "Z1") && communityStepUnlocked(campaign, 1, reopened));
        std::filesystem::remove(path);
    }
    const auto sameNumber = buildCommunityCampaigns({{"Z1", "沙海2 - 任务 1", {}, 0, {}, {}},
                                                     {"Z2", "沙海2 - 任务 2", {}, 0, {}, {}},
                                                     {"Y1", "沙丘2 - 任务 1", {}, 0, {}, {}},
                                                     {"Y2", "沙丘2 - 任务 2", {}, 0, {}, {}}}, "");
    CHECK(sameNumber.size() == 2 && sameNumber[0].id != sameNumber[1].id);
    const auto mixed = buildCommunityCampaigns({{"Z1A", "沙海2 - Mission 1a", {}, 0, {}, {}},
                                                {"Z1B", "沙海2 - Mission 1b", {}, 0, {}, {}},
                                                {"Z2", "沙海2 - 任务 2", {}, 0, {}, {}},
                                                {"Y1A", "沙丘2 - Mission 1a", {}, 0, {}, {}},
                                                {"Y1B", "沙丘2 - Mission 1b", {}, 0, {}, {}},
                                                {"Y2", "沙丘2 - 任务 2", {}, 0, {}, {}},
                                                {"X1", "沙地3 - Mission 1", {}, 0, {}, {}},
                                                {"X2", "沙地3 - Mission 2", {}, 0, {}, {}},
                                                {"X3", "沙地3 - 任务 3", {}, 0, {}, {}}}, "");
    const auto oldId = std::find_if(mixed.begin(), mixed.end(), [](const auto& c) { return c.name == "沙地3"; });
    CHECK(mixed.size() == 3 && oldId != mixed.end());
    if (oldId != mixed.end()) {
        CommunityProgress oldProgress;
        oldProgress.markWon("3", "X1");
        CHECK(communityMissionWon(*oldId, "X1", oldProgress));
        CHECK(communityStepUnlocked(*oldId, 1, oldProgress));
        CHECK(!communityMissionWon(*oldId, "X2", oldProgress));
    }
    std::set<std::string> ids;
    for (const auto& campaign : mixed) ids.insert(campaign.id);
    CHECK(ids.size() == mixed.size());

    std::vector<CommunityMissionRef> growing{{"G1", "沙海2 - 任务 1", {}, 0, {}, {}},
                                             {"G2", "沙海2 - Mission 2", {}, 0, {}, {}}};
    const auto beforeExpansion = buildCommunityCampaigns(growing, "");
    CHECK(beforeExpansion.size() == 1);
    growing.push_back({"G3", "沙海2 - Mission 3", {}, 0, {}, {}});
    const auto afterExpansion = buildCommunityCampaigns(growing, "");
    CHECK(afterExpansion.size() == 1);
    if (beforeExpansion.size() == 1 && afterExpansion.size() == 1) {
        CommunityProgress progress;
        progress.markWon(beforeExpansion.front().id, "G1");
        CHECK(beforeExpansion.front().id == afterExpansion.front().id);
        CHECK(communityStepUnlocked(afterExpansion.front(), 1, progress));
    }
}

// Community campaigns from the installed Gruntmods data (skipped without it).
void testCommunityData(const std::string& data) {
    using namespace d2k::formats;
    const std::string missions = data + "/Missions";
    if (!std::filesystem::exists(missions + "/WOL_A1.ini")) {
        std::puts("Gruntmods community missions not found, skipping community tests");
        return;
    }
    std::vector<CommunityMissionRef> refs;
    for (const auto& e : std::filesystem::directory_iterator(missions)) {
        const std::string f = e.path().filename().string();
        if (f.size() < 5 || (f.substr(f.size() - 4) != ".ini" && f.substr(f.size() - 4) != ".INI")) continue;
        const MissionIni mi = loadMissionIni(e.path().string());
        refs.push_back({e.path().stem().string(), mi.name, mi.author, mi.sideId, mi.campaignFolder});
    }
    const auto camps = buildCommunityCampaigns(refs, data);
    auto find = [&](const std::string& name) -> const CommunityCampaign* {
        for (const auto& c : camps)
            if (c.name == name) return &c;
        return nullptr;
    };
    // Summers' Solstice from SplashArtData: 4 arcs, 21 steps (3 bonus), 30 maps; S01 has 2 versions.
    const CommunityCampaign* ss = find("Summers' Solstice");
    CHECK(ss && ss->chapters == 4 && ss->steps.size() == 21 && ss->missionCount() == 30 && ss->author == "Fey");
    if (ss && ss->steps.size() == 21) {
        CHECK((ss->steps[0].stems == std::vector<std::string>{"FEYS01V1", "FEYS01V2"}) && ss->steps[2].bonus);
        CHECK(ss->steps[2].label == "SBON1" && ss->steps[20].stems.front() == "FEYS18V1" && ss->steps[20].chapter == 4);
        CHECK(communityRequiredSteps(*ss) == 18);
    }
    const CommunityCampaign* wola = find("War of the Landsraad - Atreides");
    CHECK(wola && wola->steps.size() == 15 && wola->folder == "WarOfTheLandsraad" && wola->side == 0);
    if (wola && !wola->steps.empty()) CHECK(wola->steps[9].stems.front() == "WOL_A10");  // numeric order
    const CommunityCampaign* wols = find("War of the Landsraad - Sardaukar");
    CHECK(wols && wols->steps.size() == 5);
    const CommunityCampaign* con = find("Coalition of Nobles");
    CHECK(con && con->steps.size() == 17 && con->steps[2].missions.size() == 2 && con->steps[5].missions.size() == 3 &&
          con->steps.back().bonus);
    const CommunityCampaign* seq = find("Coalition of Nobles: New Enemies");
    CHECK(seq && seq->steps.size() == 17 && seq->steps[11].missions.size() == 3 && seq->steps.back().bonus);
    const CommunityCampaign* zz = find("Butlerian Jihad: Zone Zero");
    CHECK(zz && zz->steps.size() == 10 && zz->steps.back().stems.front() == "Butlerian Jihad Zone Zero Z");
    CHECK(find("Butlerian Jihad") && find("Butlerian Jihad War Machines") && find("War Of Assassins - Ordos"));
    CHECK(find("WoA Sandstorm - Harkonnen") && find("Rise Of The Mercenaries") && find("AntiFremen"));
    const CommunityCampaign* af = find("AntiFremen");
    CHECK(af && af->steps.size() == 10);  // mission 9 in two parts
    CHECK(!find("Original Campaign"));
    // A mods folder overlay and a colours file of a real mission.
    const MissionIni wol = loadMissionIni(missions + "/WOL_A10.ini");
    const std::string mods = missionModsDataDir(data, wol);
    CHECK(!mods.empty() && !findOverlayFile(mods, data, "bin", "Templates.bin").empty());
    CHECK(findOverlayFile(mods, data, "", "DATA.R16").find("CustomCampaignData") != std::string::npos);
    {  // not overridden (compare files, not strings: separators differ on Windows)
        std::error_code ec;
        CHECK(std::filesystem::equivalent(findOverlayFile(mods, data, "bin", "VARS.BIN"),
                                          findFileNoCase(data + "/bin", "VARS.BIN"), ec));
    }
    const std::string ccd = customCampaignDir(data, wol.campaignFolder);
    CHECK(!ccd.empty() && !findFileNoCase(findFileNoCase(ccd, "Colours"), wol.coloursFile).empty());
    // Extended .MIS counts.
    const auto feys = loadMis(findFileNoCase(missions, "_FEYS01V1.MIS"));
    CHECK(feys.extended && feys.extendedEvents > 64 && feys.events.size() <= 64);
    CHECK(!loadMis(findFileNoCase(missions, "_WOL_A1.MIS")).extended);
}

}  // namespace

// ---- languages (formats/language.hpp) ----------------------------------------------------

void writeFile(const std::filesystem::path& p, const std::string& bytes) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << bytes;
}

std::string uibBytes(const std::vector<std::pair<std::string, std::string>>& entries) {
    std::string out;
    auto u32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) out += char(v >> (8 * i)); };
    auto str = [&](const std::string& t) {
        const std::size_t n = t.size() + 1;
        out += char(n & 0xff);
        out += char(n >> 8);
        out += t;
        out += '\0';
    };
    u32(std::uint32_t(entries.size()));
    for (const auto& [k, v] : entries) { str(k); str(v); }
    return out;
}

void testSkirmishCredits() {
    namespace lang = d2k::formats::lang;
    lang::Sources sources;
    sources.ruOwnText = "text_ru.tsv";
    sources.ukOwnText = "text_uk.tsv";
    sources.zhOwnText = "text_zh-CN.tsv";
    struct Label { lang::Id id; const char* money; const char* authors; };
    const Label labels[] = {{lang::Id::RussianPc, "Солярисы", "Авторы"}, {lang::Id::Ukrainian, "Кредити", "Автори"},
                            {lang::Id::ChineseSimplified, "资金", "制作人员"}};
    for (const Label& label : labels) {
        const auto language = lang::resolve({label.id, label.id, label.id}, sources);
        d2k::render::setUiLanguage(lang::code(language.sel.text));
        const char* money = d2k::render::skirmishCreditsOverride(language);
        CHECK(money && std::string(money) == label.money);
#ifdef D2K_CAMPAIGNS_DIR
        // The unqualified Text.UIB lookup still gives the authors term in the shipped overlays.
        const auto dir = std::filesystem::path(D2K_CAMPAIGNS_DIR).parent_path() / "assets" / "lang";
        if (std::filesystem::is_directory(dir)) {
            const auto bytes = d2k::formats::readFile((dir / lang::campaignSuffix(label.id) / language.ownTextTsv).string());
            const auto overlay = lang::parseOwnText(std::string(bytes.begin(), bytes.end()));
            d2k::formats::StringTable english;
            english.entries = {{"Credits", "Credits"}};
            const auto translated = lang::applyOwnText(english, overlay, language.codepage);
            CHECK(lang::toUtf8(translated.entries.front().second, language.codepage) == label.authors);
        }
#endif
    }
    d2k::render::setUiLanguage("en");
}

// A Russian repack (owner 2026-12-10, a Russian player's video): data/UI_DATA/Text.UIB replaced by a Russian one in CP1251,
// sometimes with Cyrillic fonts. Detection, the code page of the text whatever language is chosen, our UI language
// rule (docs/languages.md "Russian repacks"). Synthetic tables only (no game data).
void testRussianRepack() {
    namespace lang = d2k::formats::lang;
    using d2k::formats::StringTable;
    auto table = [](const std::vector<std::pair<std::string, std::string>>& e) {
        const auto b = uibBytes(e);
        return d2k::formats::parseUib(std::vector<std::uint8_t>(b.begin(), b.end()));
    };
    const std::string load = lang::toCodepage("Загрузить", 1251), cancel = lang::toCodepage("Отмена", 1251),
                      pick = lang::toCodepage("Выберите территорию для атаки..", 1251);
    const StringTable ru = table({{"VersionNumber", "V 1.06"}, {"Language", "ENG"}, {"Load", load}, {"Cancel", cancel},
                                  {"PickTerritory", pick}, {"Harvester", lang::toCodepage("Харвестер", 1251)}});
    const StringTable en = table({{"VersionNumber", "V 1.06"}, {"Language", "ENG"}, {"Load", "Load"}, {"Cancel", "Cancel"},
                                  {"PickTerritory", "Select a territory to attack.."}, {"Briefing", "Gr\xE2" "ce au sable"}});
    CHECK(lang::isStockTextRussian(ru));
    CHECK(!lang::isStockTextRussian(en));
    CHECK(!lang::isStockTextRussian(StringTable{}));
    // What the player saw: the CP1251 bytes read as CP1252.
    CHECK(lang::toUtf8(*ru.find("Load"), 1252) == "\xC3\x87\xC3\xA0\xC3\xA3\xC3\xB0\xC3\xB3\xC3\xA7\xC3\xA8\xC3\xB2\xC3\xBC");  // "Çàãðóçèòü"

    // Fonts: the Fargus-style map (А..я on glyphs 128..191 of their own) vs the game's Latin map (blanks among them).
    std::array<std::uint8_t, 256> latin{}, cyr{};
    for (int c = 0; c < 256; ++c) latin[std::size_t(c)] = cyr[std::size_t(c)] = std::uint8_t(c < 0x80 ? c : 0x20);
    for (int c = 0xC0; c <= 0xFF; ++c) cyr[std::size_t(c)] = std::uint8_t(128 + c - 0xC0);
    for (int c = 0xC0; c <= 0xFF; c += 2) latin[std::size_t(c)] = std::uint8_t(128 + (c - 0xC0) / 2);  // accents, some blank
    CHECK(lang::fontMapCyrillic(cyr));
    CHECK(!lang::fontMapCyrillic(latin));
    auto shared = cyr;
    shared[0xC1] = shared[0xC0];  // two letters on one glyph
    CHECK(!lang::fontMapCyrillic(shared));

    // English chosen with the Russian stock text: CP1251, decoded right (never mojibake), Cyrillic bitmap glyphs (the
    // repack's fonts when they have them, else OpenD2K's own: bitmapCyrillic false -> addOwnCyrillic).
    lang::Sources src;
    const lang::Selection english{lang::Id::English, lang::Id::English, lang::Id::English};
    CHECK(lang::resolve(english, src).codepage == 1252);  // normal data: unchanged
    src.stockTextCodepage = 1251;
    CHECK(src.stockTextRussian());
    {
        const lang::Resolved r = lang::resolve(english, src);
        CHECK(r.codepage == 1251 && !r.bitmapCyrillic && r.sel.text == lang::Id::English && r.textUib.empty() && r.ownTextTsv.empty());
        StringTable shown = ru;
        lang::recodeValues(shown, src.stockTextCodepage, r.codepage);  // platform::loadGameText
        CHECK(lang::toUtf8(*shown.find("Load"), r.codepage) == "Загрузить");
        CHECK(lang::toUtf8(*shown.find("Cancel"), r.codepage) == "Отмена");
        CHECK(lang::toUtf8(*shown.find("PickTerritory"), r.codepage) == "Выберите территорию для атаки..");
        // Enhanced menus convert the active code page's bytes to UTF-8 for the TrueType font.
        CHECK(lang::sourceToUtf8(*shown.find("Load"), r.codepage) == "Загрузить");
    }
    src.stockFontsCyrillic = true;
    CHECK(lang::resolve(english, src).bitmapCyrillic && lang::resolve(english, src).fontFnt.empty());
    // Russian without a Fargus folder: the repack's own Cyrillic fonts (data folder) instead of OpenD2K's glyphs.
    src.ruOwnText = "text_ru.tsv";
    {
        const lang::Resolved r = lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, src);
        CHECK(r.codepage == 1251 && r.bitmapCyrillic && r.fontFnt.empty() && r.fontBin.empty() && r.ownTextTsv == "text_ru.tsv");
    }
    // A Latin language over the Russian stock text: CP1252, the untranslated Russian values recoded (transliterated),
    // never shown as Latin-1 accents.
    src.nlOwnText = "text_nl.tsv";
    {
        const lang::Resolved r = lang::resolve({lang::Id::Dutch, lang::Id::English, lang::Id::English}, src);
        CHECK(r.codepage == 1252);
        StringTable shown = ru;
        lang::recodeValues(shown, src.stockTextCodepage, r.codepage);
        const std::string v = *shown.find("Load");
        CHECK(v != load && std::all_of(v.begin(), v.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; }));
    }

    // OpenD2K's UI text language: Russian for a Russian stock text unless the player chose a language.
    CHECK(lang::uiLanguageFor(lang::Id::English, false, true) == lang::Id::Russian);
    CHECK(lang::uiLanguageFor(lang::Id::English, true, true) == lang::Id::English);   // an explicit English stays
    CHECK(lang::uiLanguageFor(lang::Id::English, false, false) == lang::Id::English); // normal data: unchanged
    CHECK(lang::uiLanguageFor(lang::Id::French, true, true) == lang::Id::French);
    CHECK(lang::uiLanguageFor(lang::Id::Ukrainian, true, false) == lang::Id::Ukrainian);
}

void testLanguageSynthetic() {
    namespace lang = d2k::formats::lang;
    using d2k::formats::StringTable;
    {
        using namespace d2k::formats;
        const auto id = lang::fromCode("zh-cn");
        CHECK(id && *id == lang::Id::ChineseSimplified);
        lang::Sources sources;
        sources.zhOwnText = "text_zh-CN.tsv";
        const auto resolved = lang::resolve({lang::Id::ChineseSimplified, lang::Id::ChineseSimplified,
                                             lang::Id::ChineseSimplified}, sources);
        CHECK(resolved.codepage == lang::kUtf8 && resolved.ownTextTsv == sources.zhOwnText);
        // Speech: Chinese (the Emperor's own Chinese lines; the original speech from the Chinese AI set when present,
        // else English, SoundBank file by file); cutscenes English.
        CHECK(resolved.sel.voices == lang::Id::ChineseSimplified && resolved.voicesDir.empty());
        CHECK(resolved.sel.movies == lang::Id::English && resolved.movieLetter == 'e');
        sources.zhVoicesDir = "zh-ai/GAMESFX";
        CHECK(lang::resolve({lang::Id::ChineseSimplified, lang::Id::ChineseSimplified, lang::Id::ChineseSimplified}, sources)
                  .voicesDir == "zh-ai/GAMESFX");
        sources.zhVoicesDir.clear();
        CHECK(lang::expandUibBreaks("本关¬下一段", resolved.codepage) == "本关\n下一段");
        CHECK(lang::expandUibBreaks("First\xAC" "Second", 1252) == "First\nSecond");
        StringTable english;
        english.entries = {{"Keep", "English"}, {"Brief", "Brief"}, {"Keep", "Second"}};
        const auto overlay = lang::parseOwnText("Brief\t本关目标\nKeep#2\t第二项\n");
        const auto translated = lang::applyOwnText(english, overlay, resolved.codepage);
        const std::vector<std::pair<std::string, std::string>> expected = {
            {"Keep", "English"}, {"Brief", "本关目标"}, {"Keep", "第二项"}};
        CHECK(translated.entries == expected);
    }
    // UTF-8 <-> code pages.
    const std::string ru = "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9";  // "Русский"
    CHECK(lang::toCodepage(ru, 1251) == "\xD0\xF3\xF1\xF1\xEA\xE8\xE9");
    CHECK(lang::toUtf8("\xD0\xF3\xF1\xF1\xEA\xE8\xE9", 1251) == ru);
    CHECK(lang::toCodepage("Fran\xC3\xA7" "ais", 1252) == "Fran\xE7" "ais");
    CHECK(lang::toCodepage("Fran\xC3\xA7" "ais", 1251) == "Francais");                  // no ç in CP1251
    CHECK(lang::toCodepage("\xD0\x96\xD1\x83\xD0\xBA", 1252) == "Zhuk");                 // "Жук" for a Latin font
    CHECK(lang::encodable(ru, 1251) && !lang::encodable(ru, 1252));
    CHECK(lang::displayName(lang::Id::French, 1251) == "French");
    CHECK(lang::displayName(lang::Id::French, 1252) == "Fran\xE7" "ais");
    CHECK(lang::displayName(lang::Id::RussianPs1, 1251) == "\xD0\xF3\xF1\xF1\xEA\xE8\xE9 (PS1)");
    CHECK(lang::displayName(lang::Id::RussianPc, 1252) == "Russian (translation)");
    CHECK(lang::upper("\xE0\xE1\xFF z", 1251) == "\xC0\xC1\xDF Z");                     // "абя z" -> "АБЯ Z"
    CHECK(lang::upper("\xB8", 1251) == "\xA8");                                          // ё -> Ё
    CHECK(lang::fromCode("ru-ps1") == lang::Id::RussianPs1 && !lang::fromCode("xx"));
    CHECK(lang::codepageOf(lang::Id::RussianPc) == 1251 && lang::codepageOf(lang::Id::German) == 1252);

    // Per-source code pages: a community .ini is Latin ("Coup de Grâce", FEYS14V2.ini), never
    // the active language's CP1251 ("Grвce" with the Russian font).
    {
        const std::string grace1252 = "S14V2: Coup de Gr\xE2" "ce";
        const std::string graceUtf8 = "S14V2: Coup de Gr\xC3\xA2" "ce";
        CHECK(lang::detectCodepage(grace1252) == 1252);
        CHECK(lang::detectCodepage(graceUtf8) == lang::kUtf8);
        CHECK(lang::detectCodepage(std::string("\xD0\xF3\xF1\xF1\xEA\xE8\xE9 \xF2\xE5\xEA\xF1\xF2")) == 1251);  // "Русский текст"
        CHECK(lang::detectCodepage(std::string("Plain ASCII")) == 1252);
        CHECK(!lang::isUtf8("ASCII") && lang::isUtf8(graceUtf8) && !lang::isUtf8(grace1252));
        CHECK(lang::sourceToUtf8(grace1252, 1252) == graceUtf8);
        // The Play font draws the UTF-8 as is; the bitmap fonts get the active code page:
        CHECK(lang::forBitmapFont(graceUtf8, 1252) == grace1252);                          // Latin font: â
        CHECK(lang::forBitmapFont(graceUtf8, 1251) == "S14V2: Coup de Grace");              // Fargus font: bare a
        CHECK(lang::forBitmapFont("\xD0\xF3\xF1", 1251) == "\xD0\xF3\xF1");                 // CP1251 bytes stay
        CHECK(lang::recode(grace1252, 1252, 1251) == "S14V2: Coup de Grace");
        CHECK(lang::recode("abc\xAC" "def", 1252, 1251) == "abc\xAC" "def");               // the ¬ line break survives
        const auto mi = d2k::formats::parseMissionIni(d2k::formats::parseIni(
            "[Basic]\nName=Summers' Solstice - S14V2: Coup de Gr\xE2" "ce\nBriefing=Coup de gr\xE2" "ce.\n[Vars]\nA=1\nB=2\n"));
        CHECK(mi.codepage == 1252);
        const auto miRu = d2k::formats::parseMissionIni(d2k::formats::parseIni(
            "[Basic]\nName=\xCC\xE8\xF1\xF1\xE8\xFF 1\n[Vars]\nHarvesterSpeed=1\nCarryallSpeed=2\n"));  // "Миссия 1"
        CHECK(miRu.codepage == 1251);
        StringTable t;
        t.entries = {{"A", "Gr\xE2" "ce"}, {"B", "plain"}};
        CHECK(lang::detectCodepage(t) == 1252);
        lang::recodeValues(t, 1252, 1251);
        CHECK(t.entries[0].second == "Grace" && t.entries[1].second == "plain");
    }

    // CP1251 bytes -> glyphs through the font's character map (the Russian FONT.BIN maps
    // 0xC0..0xFF, А..я, to glyph codes 0x80..0xBF).
    {
        std::vector<std::uint8_t> fnt(0x408, 0);
        fnt[1] = 4;     // space width
        fnt[2] = 0x21;  // first glyph code
        fnt[3] = 1;     // spacing
        fnt[4] = 1;     // height
        for (int code = 0x21; code < 0xC0; ++code) {  // glyph `code`: width = code & 0x3f | 1
            const int w = (code & 0x3f) | 1;
            for (int v : {w, 0, 0, 0, 1, 0, 0, 0}) fnt.push_back(std::uint8_t(v));
            for (int x = 0; x < w; ++x) fnt.push_back(1);
        }
        std::vector<std::uint8_t> map(256, 0x20);
        for (int c = 0x20; c < 0x80; ++c) map[std::size_t(c)] = std::uint8_t(c);
        for (int c = 0xC0; c < 0x100; ++c) map[std::size_t(c)] = std::uint8_t(c - 0x40);
        const auto f = d2k::formats::parseFont(fnt, map);
        const std::string word = lang::toCodepage("\xD0\x90\xD1\x8F", 1251);  // "Ая" = C0 FF
        CHECK(word == "\xC0\xFF");
        CHECK(f.glyphFor(0xC0) == &f.glyphs[0x80 - 0x21] && f.glyphFor(0xFF) == &f.glyphs[0xBF - 0x21]);
        CHECK(f.glyphFor(0xA0) == nullptr);  // mapped to a space
        CHECK(f.textWidth(word) == ((0x80 & 0x3f) | 1) + 1 + ((0xBF & 0x3f) | 1) + 1);
    }

    // OpenD2K's own Cyrillic glyphs (formats/cyrillic_font.hpp): a Latin font gets ours for the CP1251 letters, 1-bit
    // for the text font, the FONTCOL scheme for the coloured one, on glyph codes no other character uses.
    {
        using namespace d2k::formats;
        auto latin = [](int height) {
            Font f;
            f.firstChar = 33; f.height = height; f.spaceWidth = 5; f.spacing = 1;
            f.glyphs.resize(0xFF - 33 + 1);
            for (int c = 33; c < 0xC0; ++c) f.glyphs[std::size_t(c - 33)] = Glyph{3, height, std::vector<std::uint8_t>(std::size_t(3 * height), 1)};
            for (int i = 0; i < 256; ++i) f.charMap[std::size_t(i)] = std::uint8_t(i < 0x20 ? 0x20 : i);
            f.charMap[0xC0] = 0x80;  // like the English FONT.BIN: an accented letter drawn with glyph 0x80
            f.charMap[0xB0] = 0xB0;  // a sign CP1251 shares (°): stays
            return f;
        };
        CHECK(ownCyrillicGlyphCount() == 66 + 8 + 3);  // А-Я а-я Ё ё, Є є І і Ї ї Ґ ґ, № « »
        Font f = latin(14);
        const Glyph* degree = f.glyphFor(0xB0);
        addOwnCyrillic(f, false);
        CHECK(f.glyphFor(0xB0) == degree && f.glyphFor('A')->width == 3);  // ASCII and shared signs untouched
        CHECK(f.charMap[0xC1] == 0xC1 && f.charMap[0xC0] != 0x80);  // own codes when free; 0x80 no longer needed
        bool distinct = true;
        std::set<const Glyph*> seen;
        for (unsigned c : {0xC0u, 0xFFu, 0xA8u, 0xB8u, 0xAAu, 0xBAu, 0xB2u, 0xB3u, 0xAFu, 0xBFu, 0xA5u, 0xB4u, 0xB9u, 0xABu, 0xBBu}) {
            const Glyph* g = f.glyphFor(static_cast<unsigned char>(c));
            CHECK(g && g->height == 14);
            distinct = distinct && seen.insert(g).second && g != degree;
        }
        CHECK(distinct);
        CHECK(f.glyphFor(0xB3)->width == 1);  // і: a dot and a stem
        Font col = latin(17);
        addOwnCyrillic(col, true);
        const Glyph* g = col.glyphFor(0xCD);  // Н: stems at x 0 and 5, ink row 2 = index 3, its shadow index 1
        CHECK(g && g->width == 7 && g->height == 17 && g->pixels[2 * 7 + 0] == 3 && g->pixels[2 * 7 + 1] == 1 &&
              g->pixels[10 * 7 + 0] == 11 && g->pixels[11 * 7 + 0] == 1);
        Font small = latin(10);  // not the 14-row grid: left alone
        addOwnCyrillic(small, false);
        CHECK(small.charMap[0xC1] == 0xC1 && small.glyphs[0xC1 - 33].width == 0);
    }

    // Merging a translation: base order kept, missing / empty keys stay English, extra keys
    // appended, the version stays the data's; a mission's own value survives.
    {
        const StringTable base = d2k::formats::parseUib(std::vector<std::uint8_t>(
            [] { auto b = uibBytes({{"A", "a"}, {"B", "b"}, {"C", "c"}, {"VersionNumber", "V 1.06"}}); return std::vector<std::uint8_t>(b.begin(), b.end()); }()));
        const auto tb = uibBytes({{"B", "\xC1"}, {"A", ""}, {"D", "\xC4"}, {"VersionNumber", "V 1.02 RUS"}});
        const StringTable tr = d2k::formats::parseUib(std::vector<std::uint8_t>(tb.begin(), tb.end()));
        const StringTable m = lang::mergeTranslation(base, base, tr);
        CHECK(m.entries.size() == 5 && m.entries[0].second == "a" && m.entries[1].second == "\xC1" && m.entries[2].second == "c");
        CHECK(*m.find("VersionNumber") == "V 1.06" && m.find("D") && *m.find("D") == "\xC4" && m.findNoCase("d"));
        const auto mb = uibBytes({{"B", "mission text"}, {"C", "c"}, {"D", ""}});
        const StringTable mission = d2k::formats::parseUib(std::vector<std::uint8_t>(mb.begin(), mb.end()));
        const StringTable mm = lang::mergeTranslation(mission, base, tr);
        CHECK(*mm.find("B") == "mission text");
        CHECK(mm.find("D")->empty());  // The language's extra key cannot fill an author's empty value.
        // Repeated keys merge by position when both tables repeat them equally often, else stay.
        const auto rb = uibBytes({{"K", "e1"}, {"K", "e2"}, {"C", "x"}, {"C", "y"}, {"C", "z"}});
        const StringTable rbase = d2k::formats::parseUib(std::vector<std::uint8_t>(rb.begin(), rb.end()));
        const auto rt = uibBytes({{"K", "r1"}, {"K", "r2"}, {"C", "TITLE"}, {"C", "w"}});
        const StringTable rtr = d2k::formats::parseUib(std::vector<std::uint8_t>(rt.begin(), rt.end()));
        const StringTable rm = lang::mergeTranslation(rbase, rbase, rtr);
        CHECK(rm.entries[0].second == "r1" && rm.entries[1].second == "r2");
        CHECK(rm.entries[2].second == "x" && rm.entries[3].second == "y" && rm.entries[4].second == "z");
        const auto unchanged = lang::mergeTranslation(StringTable(rbase), rbase, rtr);
        CHECK(unchanged.entries[1].second == "r2");
        StringTable changed = rbase;
        changed.entries[1].second = "e1";  // A mission can deliberately use the first value again.
        const auto preserved = lang::mergeTranslation(changed, rbase, rtr);
        CHECK(preserved.entries[0].second == "r1" && preserved.entries[1].second == "e1");
        // The fixes overlay replaces by key (all occurrences), appends new keys, ignores empty values.
        const auto ob = uibBytes({{"B", "\xC2"}, {"K", "fix"}, {"E", "new"}, {"D", ""}});
        const StringTable ov = d2k::formats::parseUib(std::vector<std::uint8_t>(ob.begin(), ob.end()));
        const StringTable o1 = lang::applyOverlay(rtr, ov);
        CHECK(o1.entries[0].second == "fix" && o1.entries[1].second == "fix" && o1.find("E") && *o1.find("E") == "new");
        const StringTable o2 = lang::applyOverlay(tr, ov);
        CHECK(*o2.find("B") == "\xC2" && *o2.find("D") == "\xC4");
        const StringTable om = lang::mergeTranslation(base, base, o2);
        CHECK(*om.find("B") == "\xC2" && *om.find("E") == "new");
    }

    // OpenD2K's own Russian text (text_ru.tsv): UTF-8 key -> value over the English table. Order and size kept,
    // "key#n" = the n-th occurrence, plain keys = every occurrence, unknown keys ignored, values to CP1251.
    {
        const std::string tsv =
            "\xEF\xBB\xBF# comment\r\n"
            "A\t\xD0\x90\r\n"                     // A -> "А"
            "K#2\t\xD0\x91\n"                       // 2nd K -> "Б"
            "C\t\xD0\x92\n"                         // every C -> "В"
            "K#9\tnone\n"                            // no 9th K: ignored
            "Missing\t\xD0\x93\n"                   // not in the table: not appended
            "no tab line\n"
            "Pct\t%s \xD0\xB8\xD0\xB3\xD1\x80\xD0\xB0 %d\n"  // "%s игра %d"
            "#notakey\tx\n";
        const lang::OwnText own = lang::parseOwnText(tsv);
        CHECK(own.entries.size() == 6);
        CHECK(own.entries[0].key == "A" && own.entries[0].occurrence == 0 && own.entries[0].value == "\xD0\x90");
        CHECK(own.entries[1].key == "K" && own.entries[1].occurrence == 2);
        const auto eb = uibBytes({{"A", "a"}, {"K", "k1"}, {"C", "x"}, {"K", "k2"}, {"C", "y"}, {"K", "k3"}, {"Pct", "%s game %d"}, {"Z", "z"}});
        const StringTable en = d2k::formats::parseUib(std::vector<std::uint8_t>(eb.begin(), eb.end()));
        const StringTable ru = lang::applyOwnText(en, own, 1251);
        CHECK(ru.entries.size() == en.entries.size() && !ru.find("Missing"));
        for (std::size_t i = 0; i < en.entries.size(); ++i) CHECK(ru.entries[i].first == en.entries[i].first);
        CHECK(ru.entries[0].second == "\xC0" && ru.entries[1].second == "k1" && ru.entries[3].second == "\xC1" && ru.entries[5].second == "k3");
        CHECK(ru.entries[2].second == "\xC2" && ru.entries[4].second == "\xC2");
        CHECK(ru.entries[6].second == "%s \xE8\xE3\xF0\xE0 %d" && ru.entries[7].second == "z");
        // Merged like a translation: over Text.UIB itself everything listed; over a mission's own table only the
        // keys whose value equals the English one.
        const StringTable m = lang::mergeTranslation(en, en, ru);
        CHECK(m.entries.size() == en.entries.size() && m.entries[3].second == "\xC1" && m.entries[1].second == "k1");
        const auto mb = uibBytes({{"A", "mission's own"}, {"C", "x"}, {"K", "k1"}, {"C", "y"}, {"K", "k2"}, {"K", "k3"}});
        const StringTable mission = d2k::formats::parseUib(std::vector<std::uint8_t>(mb.begin(), mb.end()));
        const StringTable mm = lang::mergeTranslation(mission, en, ru);
        CHECK(*mm.find("A") == "mission's own" && mm.entries[1].second == "\xC2");
        CHECK(lang::applyOwnText(en, lang::OwnText{}, 1251).entries == en.entries);
    }

    // A translation folder laid out like game/ru-pc, and a Gruntmods-like data folder.
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / uniqueName("d2k_lang");
    writeFile(root / "ru" / "Text" / "Data" / "Ui_data" / "Text.uib", uibBytes({{"Ready", "\xC3\xCE\xD2\xCE\xC2\xCE"}}));
    writeFile(root / "ru" / "Text" / "Data" / "font.fnt", "x");
    writeFile(root / "ru" / "Text" / "Data" / "Bin" / "Font.bin", std::string(256, ' '));
    writeFile(root / "ru" / "Voices" / "data" / "GAMESFX" / "AI_ATACK.AUD", "x");
    writeFile(root / "ru" / "Voices" / "MOVIES" / "A_BR01_E.vqa", "x");
    writeFile(root / "data" / "UI_DATA" / "TextFre.UIB", uibBytes({{"Ready", "PRET"}}));
    writeFile(root / "data" / "GAMESFXFre" / "AI_ATACK.AUD", "x");
    writeFile(root / "data" / "FONTFre.FNT", "x");
    writeFile(root / "data" / "ui_FRE.r16", "x");
    writeFile(root / "data" / "UI_RUS.R16", "x");
    writeFile(root / "movies" / "A_BR01_G.VQA", "x");
    writeFile(root / "movies" / "A_BR02_F.VQA", "");  // 0-byte placeholder: not a French movie
    const lang::Translation t = lang::scanTranslation((root / "ru").string());
    CHECK(t.any() && fs::path(t.textDir).filename() == "Data" && fs::path(t.voicesDir).filename() == "GAMESFX" &&
          fs::path(t.moviesDir).filename() == "MOVIES");
    CHECK(!lang::scanTranslation((root / "nothing").string()).any());
    lang::Sources src;
    src.dataDir = (root / "data").string();
    src.translation = t;
    src.movieDirs = {(root / "movies").string()};
    const auto fr = lang::availability(lang::Id::French, src);
    CHECK(fr.text && fr.voices && !fr.movies && !fr.needs.empty());
    CHECK(lang::availability(lang::Id::German, src).movies && !lang::availability(lang::Id::German, src).text);
    const auto rpc = lang::availability(lang::Id::RussianPc, src);
    CHECK(rpc.text && rpc.voices && rpc.movies && rpc.needs.empty());
    const auto rps = lang::availability(lang::Id::RussianPs1, src);
    CHECK(rps.text && !rps.voices && !rps.movies && rps.needs == "needs the Russian PS1 disc image");
    {
        const lang::Resolved r = lang::resolve({lang::Id::RussianPc, lang::Id::RussianPc, lang::Id::RussianPc}, src);
        CHECK(r.codepage == 1251 && !r.textUib.empty() && !r.fontFnt.empty() && !r.fontBin.empty() && r.fontColFnt.empty());
        CHECK(r.voicesDir == t.voicesDir && r.movieDirs.size() == 1 && r.movieLetter == 'e' && !r.uiR16.empty());
        CHECK(r.textOverlayUib.empty());
        // The Russian text fixes: artpacks/lang/ru-fixes/Text.uib, applied unless switched off.
        writeFile(root / "artpacks" / "lang" / "ru-fixes" / "Text.uib", uibBytes({{"Ready", "\xC3"}}));
        CHECK(lang::findRuFixes({"", (root / "nothing").string()}).empty());
        lang::Sources fx = src;
        fx.ruFixesDir = lang::findRuFixes({"", (root / "artpacks").string()});
        CHECK(!fx.ruFixesDir.empty());
        lang::Selection sel{lang::Id::RussianPc, lang::Id::RussianPc, lang::Id::RussianPc};
        CHECK(!lang::resolve(sel, fx).textOverlayUib.empty());
        sel.ruText = lang::RuText::Fargus;
        CHECK(lang::resolve(sel, fx).textOverlayUib.empty());
        CHECK(lang::resolve({lang::Id::French, lang::Id::French, lang::Id::French}, fx).textOverlayUib.empty());
    }
    {
        // Mixed: French text, Russian (PS1) voices without a disc -> English voices, German movies.
        const lang::Resolved r = lang::resolve({lang::Id::French, lang::Id::RussianPs1, lang::Id::German}, src);
        CHECK(r.sel.text == lang::Id::French && r.codepage == 1252 && !r.fontFnt.empty() && !r.uiR16.empty());
        CHECK(r.sel.voices == lang::Id::English && r.ps1Speech.empty() && r.movieLetter == 'g');
        src.ps1Image = "disc.cue";
        src.ps1Russian = true;
        const lang::Resolved p = lang::resolve({lang::Id::English, lang::Id::RussianPs1, lang::Id::RussianPs1}, src);
        CHECK(p.ps1Speech == "disc.cue" && p.ps1Movies == "disc.cue" && p.voicesDir == t.voicesDir && p.textUib.empty());
    }
    {
        // Русский ("ru", 0.0.6; "ru-ai" before): always offered with Russian text; text + fonts as Русский (перевод)
        // (+ the fixes overlay) or OpenD2K's own, the AI voice set (<pref>/Voices/ru-ai/GAMESFX/*.AUD) when present
        // else English speech, the dubbed movies.
        lang::Sources ai = src;
        ai.ps1Image.clear();
        ai.ps1Russian = false;
        ai.aiVoicesRoot = (root / "Voices" / "ru-ai").string();
        ai.aiVoicesDir = lang::findAiVoices(ai.aiVoicesRoot);
        CHECK(ai.aiVoicesDir.empty());
        const auto none = lang::availability(lang::Id::Russian, ai);
        // Without the voices: still offered (the translation's text here), complete (the voices are optional).
        CHECK(none.text && none.voices && none.movies && none.needs.empty());
        {   // ... and the English speech (not the Stream dub); Russian still counts as the voice language (the
            // Emperor's Russian lines, SoundBank).
            const lang::Resolved r = lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, ai);
            CHECK(r.sel.voices == lang::Id::Russian && r.voicesDir != t.voicesDir && r.sel.text == lang::Id::Russian);
            CHECK(fs::path(r.voicesDir).filename() == "GAMESFXEng" || r.voicesDir.empty());
        }
        {   // Nothing at all (no translation folder, no voices, no text_ru.tsv): not offered.
            lang::Sources bare;
            bare.dataDir = src.dataDir;
            CHECK(!lang::availability(lang::Id::Russian, bare).any());
            CHECK(lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, bare).sel.text == lang::Id::English);
        }
        writeFile(root / "Voices" / "ru-ai" / "GAMESFX" / "ZEROSIZE.AUD", "");  // empty files don't count
        CHECK(lang::findAiVoices(ai.aiVoicesRoot).empty());
        writeFile(root / "Voices" / "ru-ai" / "GAMESFX" / "AI_ATACK.AUD", "x");
        writeFile(root / "Voices" / "ru-ai" / "manifest.tsv", "x");
        ai.aiVoicesDir = lang::findAiVoices(ai.aiVoicesRoot);
        CHECK(fs::path(ai.aiVoicesDir).filename() == "GAMESFX");
        CHECK(lang::findAiVoices((root / "Voices" / "ru-ai" / "GAMESFX").string()) == (root / "Voices" / "ru-ai" / "GAMESFX").string());
        CHECK(lang::findAiVoices((root / "nothing").string()).empty());
        const auto a = lang::availability(lang::Id::Russian, ai);
        CHECK(a.text && a.voices && a.movies && a.needs.empty());
        // The code "ru"; "ru-ai" (the Russian AI-voices entry before 0.0.6) is its alias, so saved settings keep working.
        CHECK(lang::fromCode("ru") == lang::Id::Russian && std::string(lang::code(lang::Id::Russian)) == "ru");
        CHECK(lang::fromCode("ru-ai") == lang::Id::Russian && lang::fromCode("RU-AI") == lang::Id::Russian);
        CHECK(lang::codepageOf(lang::Id::Russian) == 1251);
        CHECK(lang::isRussian(lang::Id::Russian) && !lang::isRussian(lang::Id::Spanish));
        CHECK(lang::displayName(lang::Id::Russian, 1251) == "\xD0\xF3\xF1\xF1\xEA\xE8\xE9");  // "Русский"
        CHECK(lang::displayName(lang::Id::Russian, 1252) == "Russian");
        CHECK(lang::kAll[4] == lang::Id::Russian);  // listed before the entries that need the player's files
        ai.ruFixesDir = lang::findRuFixes({(root / "artpacks").string()});
        lang::Selection sel{lang::Id::Russian, lang::Id::Russian, lang::Id::Russian};
        const lang::Resolved r = lang::resolve(sel, ai);
        const lang::Resolved pc = lang::resolve({lang::Id::RussianPc, lang::Id::RussianPc, lang::Id::RussianPc}, ai);
        CHECK(r.codepage == 1251 && r.textUib == pc.textUib && r.fontFnt == pc.fontFnt && r.fontBin == pc.fontBin && r.uiR16 == pc.uiR16);
        CHECK(!r.textOverlayUib.empty() && r.textOverlayUib == pc.textOverlayUib);
        CHECK(r.voicesDir == ai.aiVoicesDir && r.voicesDir != t.voicesDir && r.ps1Speech.empty());
        CHECK(r.movieDirs.size() == 1 && r.movieDirs[0] == t.moviesDir && r.movieLetter == 'e' && r.ps1Movies.empty());
        sel.ruText = lang::RuText::Fargus;
        CHECK(lang::resolve(sel, ai).textOverlayUib.empty());
        // Voices only (no translation folder, no text_ru.tsv: a build without its assets): offered, English text.
        lang::Sources vo = ai;
        vo.translation = {};
        const auto av = lang::availability(lang::Id::Russian, vo);
        CHECK(av.voices && !av.text && !av.movies && !av.needs.empty());
        const lang::Resolved rv = lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, vo);
        CHECK(rv.sel.text == lang::Id::English && rv.codepage == 1252 && rv.voicesDir == ai.aiVoicesDir && rv.movieDirs.empty());
        // OpenD2K's own text (text_ru.tsv) with the voices and no translation folder: Russian text, English fonts.
        vo.ruOwnText = (root / "assets" / "lang" / "ru" / "text_ru.tsv").string();
        const auto ao = lang::availability(lang::Id::Russian, vo);
        CHECK(ao.voices && ao.text && !ao.movies && ao.needs.empty());
        CHECK(lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, vo).voicesDir == ai.aiVoicesDir);
        {
            // The streamer's case (2026-12-08): only the game's own text_ru.tsv - no translation folder, no PS1 disc,
            // no AI voices. Русский is offered (Russian text, English speech and cutscenes); the other two Russian
            // entries are not (they need their files), and a saved choice of one of them keeps Russian text.
            lang::Sources own;
            own.dataDir = src.dataDir;
            own.ruOwnText = vo.ruOwnText;
            const auto ar = lang::availability(lang::Id::Russian, own);
            CHECK(ar.text && ar.voices && !ar.movies && ar.needs.empty());
            CHECK(!lang::availability(lang::Id::RussianPc, own).any() && !lang::availability(lang::Id::RussianPs1, own).any());
            const lang::Resolved r = lang::resolve({lang::Id::Russian, lang::Id::Russian, lang::Id::Russian}, own);
            CHECK(r.sel.text == lang::Id::Russian && r.codepage == 1251 && r.ownTextTsv == own.ruOwnText && !r.bitmapCyrillic);
            CHECK(r.sel.voices == lang::Id::Russian && r.ps1Speech.empty() && r.movieDirs.empty() && r.ps1Movies.empty());
            CHECK(r.ruText == lang::RuText::OpenD2K && r.fontFnt.empty() && !r.uiR16.empty());
            const lang::Resolved stale = lang::resolve({lang::Id::RussianPc, lang::Id::RussianPc, lang::Id::RussianPc}, own);
            CHECK(stale.sel.text == lang::Id::Russian && stale.ownTextTsv == own.ruOwnText && stale.sel.voices == lang::Id::English);
            // The existing entries are unchanged with their files: the translation folder / the PS1 disc.
            lang::Sources withPc = own;
            withPc.translation = t;
            CHECK(lang::availability(lang::Id::RussianPc, withPc).voices && lang::availability(lang::Id::RussianPc, withPc).text);
            lang::Sources withPs1 = own;
            withPs1.ps1Image = "disc.cue";
            withPs1.ps1Russian = true;
            const auto p1 = lang::availability(lang::Id::RussianPs1, withPs1);
            CHECK(p1.text && p1.voices && p1.movies && p1.needs.empty());
        }
        lang::Selection os{lang::Id::Russian, lang::Id::Russian, lang::Id::Russian};  // (default: Fixes -> OpenD2K)
        const lang::Resolved ro = lang::resolve(os, vo);
        CHECK(ro.sel.text == lang::Id::Russian && ro.codepage == 1251 && ro.ruText == lang::RuText::OpenD2K);
        CHECK(ro.ownTextTsv == vo.ruOwnText && ro.textUib.empty() && ro.textOverlayUib.empty() && ro.fontFnt.empty() && !ro.bitmapCyrillic);
        // (Graphics: Original keeps this text too: the game's fonts get OpenD2K's own Cyrillic glyphs, loadGameFont.)
        // With the translation folder: the chosen source; OpenD2K's text keeps the Fargus fonts (Original works).
        lang::Sources both = ai;
        both.ruOwnText = vo.ruOwnText;
        os.ruText = lang::RuText::OpenD2K;
        const lang::Resolved rb = lang::resolve(os, both);
        CHECK(rb.ruText == lang::RuText::OpenD2K && !rb.ownTextTsv.empty() && rb.textUib.empty() && rb.bitmapCyrillic);
        CHECK(rb.sel.text == lang::Id::Russian && !rb.fontFnt.empty());
        os.ruText = lang::RuText::Fargus;
        const lang::Resolved rf = lang::resolve(os, both);
        CHECK(rf.ruText == lang::RuText::Fargus && rf.ownTextTsv.empty() && !rf.textUib.empty() && rf.textOverlayUib.empty());
        os.ruText = lang::RuText::OpenD2K;  // chosen but not found: the Fargus text (+ fixes)
        const lang::Resolved rn = lang::resolve(os, ai);
        CHECK(rn.ruText == lang::RuText::Fixes && !rn.textUib.empty() && rn.ownTextTsv.empty());
        CHECK(lang::ruTextFromCode("opend2k") == lang::RuText::OpenD2K && lang::ruTextFromCode("FARGUS") == lang::RuText::Fargus);
        CHECK(!lang::ruTextFromCode("x") && std::string(lang::ruTextCode(lang::RuText::Fixes)) == "fixes");
    }
    {
        using lang::Id;
        // Advanced: French text, Dutch voices, German movies. Emperor speech follows the voices selection
        // even before the optional pack is installed; the stock lines come from English in that case.
        lang::Sources nl = src;
        nl.nlOwnText = "text_nl.tsv";
        const lang::Selection sel{Id::French, Id::Dutch, Id::German};
        const fs::path english = root / "data" / "GAMESFXEng";
        writeFile(english / "AI_ATACK.AUD", "x");
        const auto fallback = lang::resolve(sel, nl);
        CHECK(fallback.sel.voices == Id::Dutch && fs::path(fallback.voicesDir) == english);
        const fs::path pack = root / "Voices" / "nl-ai";
        writeFile(pack / "GAMESFX" / "AI_ATACK.AUD", "x");
        nl.nlVoicesDir = lang::findAiVoices(pack.string());
        const auto installed = lang::resolve(sel, nl);
        CHECK(installed.sel.voices == Id::Dutch && fs::path(installed.voicesDir) == pack / "GAMESFX");
        CHECK(installed.sel.text == Id::French && installed.movieLetter == 'g');
        CHECK(fs::path(lang::resolve({Id::Dutch, Id::English, Id::English}, nl).voicesDir) == english);
    }
    {
        using lang::Id;
        // The optional Polish voice pack works independently of the text language and of the movies.
        lang::Sources pl = src;
        const lang::Selection sel{Id::French, Id::Polish, Id::German};
        const fs::path english = root / "data" / "GAMESFXEng";
        const fs::path pack = root / "Voices" / "pl-ai";
        const auto fallback = lang::resolve(sel, pl);
        CHECK(fallback.sel.voices == Id::English && fs::path(fallback.voicesDir) == english);
        writeFile(pack / "Emperor" / "BUILDING.AUD", "x");
        pl.plEmperorDir = lang::findAiVoices((pack / "Emperor").string());
        const auto emperor = lang::resolve(sel, pl);
        CHECK(emperor.sel.voices == Id::Polish && fs::path(emperor.voicesDir) == english);
        CHECK(fs::path(emperor.emperorVoicesDir) == pack / "Emperor");
        writeFile(pack / "GAMESFX" / "AI_ATACK.AUD", "x");
        pl.plVoicesDir = lang::findAiVoices(pack.string());
        const auto installed = lang::resolve(sel, pl);
        CHECK(installed.sel.voices == Id::Polish && fs::path(installed.voicesDir) == pack / "GAMESFX");
        CHECK(installed.sel.text == Id::French && installed.movieLetter == 'g');
        const auto off = lang::resolve({Id::Polish, Id::English, Id::Polish}, pl);
        CHECK(fs::path(off.voicesDir) == english && off.emperorVoicesDir.empty() && off.sel.movies == Id::English);
        pl.plMovieDir = (pack / "Movies").string();
        const auto movies = lang::resolve({Id::English, Id::English, Id::Polish}, pl);
        CHECK(movies.sel.movies == Id::Polish && movies.movieLetter == 'e' && movies.movieVoiceDir == pl.plMovieDir);
        CHECK(lang::resolve(sel, pl).movieVoiceDir.empty());
        d2k::formats::MovieVoice overlay;
        d2k::formats::AudClip a{10000, 1, std::vector<std::int16_t>(10000, 0)};
        a.samples[5000] = 1000;
        CHECK(!overlay.prepare(a, "600 300", 10000, 1000));
        CHECK(!overlay.prepare(a, "300 600", 22050, 1000));
        CHECK(!overlay.prepare(a, "300 600", 10000, 3000));
        CHECK(overlay.prepare(a, "300\t600\n", 10000, 1000));
        std::vector<std::int16_t> pcm(20000, 10000);
        overlay.mix(std::span(pcm).first(4000), 2);
        overlay.mix(std::span(pcm).subspan(4000), 2);
        CHECK(pcm.front() == 10000 && pcm.back() == 10000 && pcm[6000] == 320);
        CHECK(pcm[10000] == 1320 && pcm[10001] == 1320);
        pl.plEmperorDir.clear();
        const auto stock = lang::resolve(sel, pl);
        CHECK(stock.sel.voices == Id::Polish && stock.emperorVoicesDir.empty());
    }
    std::error_code ec;
    fs::remove_all(root, ec);
}

// Each available language with the real data: known keys / fonts / voices resolve.
// A French / German / Spanish retail CD (GitHub #101, willow3100): plain Text.UIB / GAMESFX / FONT.FNT in that language,
// ui_<LNG>.r16 next to UI_ENG.R16 (docs/languages.md "Non-English CDs"). Synthetic folders with invented sentences.
void testStockLanguageCd() {
    namespace lang = d2k::formats::lang;
    namespace fs = std::filesystem;
    using d2k::formats::StringTable;
    auto table = [](const std::vector<std::pair<std::string, std::string>>& e) {
        const auto b = uibBytes(e);
        return d2k::formats::parseUib({reinterpret_cast<const std::uint8_t*>(b.data()), b.size()});
    };
    // Sentences built from each language's common words (repeated: a real table has hundreds of values).
    auto sentences = [](const char* s, int n) {
        std::vector<std::pair<std::string, std::string>> e;
        for (int i = 0; i < n; ++i) e.emplace_back("K" + std::to_string(i), s);
        return e;
    };
    const char* kEn = "Take the base and send your troops to the north of the map with the new tanks";
    const char* kFr = "Prenez la base et envoyez vos troupes vers le nord avec les chars et des renforts du sud, votre mission est simple";
    const char* kDe = "Nehmen Sie die Basis und schicken Sie der Armee mit den Panzern, das ist nicht leicht und der Feind kommt";
    const char* kEs = "Tome la base y lleve los tanques del norte por el camino para el ataque, su mision es simple y las tropas esperan";
    CHECK(lang::textLanguageByWords(table(sentences(kEn, 20))) == lang::Id::English);
    CHECK(lang::textLanguageByWords(table(sentences(kFr, 20))) == lang::Id::French);
    CHECK(lang::textLanguageByWords(table(sentences(kDe, 20))) == lang::Id::German);
    CHECK(lang::textLanguageByWords(table(sentences(kEs, 20))) == lang::Id::Spanish);
    CHECK(lang::textLanguageByWords(table(sentences(kFr, 2))) == lang::Id::English);  // too few words: no decision
    // The "Language" value decides (case and blanks ignored), the words only without it.
    auto withLang = [&](const char* value, const char* s) {
        auto e = sentences(s, 20);
        if (value) e.emplace_back("Language", value);
        return table(e);
    };
    CHECK(lang::stockTextLanguage(withLang("FRE", kEn)) == lang::Id::French);
    CHECK(lang::stockTextLanguage(withLang("ger ", kEn)) == lang::Id::German);
    CHECK(lang::stockTextLanguage(withLang("SPA", kEn)) == lang::Id::Spanish);
    CHECK(lang::stockTextLanguage(withLang("ENG", kFr)) == lang::Id::English);
    CHECK(lang::stockTextLanguage(withLang(nullptr, kFr)) == lang::Id::French);
    CHECK(lang::stockTextLanguage(withLang("XYZ", kDe)) == lang::Id::German);
    CHECK(lang::stockTextLanguage(withLang(nullptr, kEn)) == lang::Id::English);
    CHECK(lang::stockTextLanguage(StringTable{}) == lang::Id::English);
    // A Russian repack (CP1251) is never a Latin CD.
    CHECK(lang::stockTextLanguage(withLang("FRE", "\xC7\xE0\xE3\xF0\xF3\xE7\xE8\xF2\xFC \xE1\xE0\xE7\xF3")) == lang::Id::English);

    // Data folders: the sidebar art ui_<LNG>.r16 must be there too.
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_stock_language");
    struct Cd { const char* lng; const char* text; lang::Id id; char movie; };
    const Cd cds[] = {{"FRE", kFr, lang::Id::French, 'f'}, {"GER", kDe, lang::Id::German, 'g'}, {"SPA", kEs, lang::Id::Spanish, 's'}};
    for (const Cd& cd : cds) {
        const fs::path data = tmp / cd.lng / "Dune 2000" / "data";
        auto e = sentences(cd.text, 20);
        e.emplace_back("Language", cd.lng);
        writeFile(data / "UI_DATA" / "text.uib", uibBytes(e));
        writeFile(data / "UI_ENG.R16", "x");
        writeFile(data / "FONT.FNT", "x");
        writeFile(data / "GAMESFX" / "A_ATTACK.AUD", "x");
        writeFile(data.parent_path() / "movies" / (std::string("intro_") + cd.movie + ".vqa"), "x");
        const StringTable stock = d2k::formats::loadUib((data / "UI_DATA" / "text.uib").string());
        CHECK(lang::stockLanguage(stock, data.string()) == lang::Id::English);  // no ui_<LNG>.r16 yet
        writeFile(data / (std::string("ui_") + cd.lng + ".r16"), "x");
        CHECK(lang::stockLanguage(stock, data.string()) == cd.id);

        lang::Sources src;
        src.dataDir = data.string();
        src.movieDirs.push_back((data.parent_path() / "movies").string());
        // Before detection (as before this change): only English.
        CHECK(!lang::availability(cd.id, src).text);
        src.stockLanguage = cd.id;
        const lang::Availability a = lang::availability(cd.id, src);
        CHECK(a.text && a.voices && a.movies && a.needs.empty());
        const lang::Resolved r = lang::resolve({cd.id, cd.id, cd.id}, src);
        CHECK(r.sel.text == cd.id && r.sel.voices == cd.id && r.sel.movies == cd.id);
        CHECK(r.codepage == 1252 && r.textUib.empty() && r.fontFnt.empty() && r.fontBin.empty());  // the plain files
        CHECK(fs::path(r.uiR16).filename() == std::string("ui_") + cd.lng + ".r16");
        CHECK(fs::path(r.voicesDir).filename() == "GAMESFX");
        CHECK(r.movieLetter == cd.movie);
        CHECK(lang::campaignSuffix(r.sel.text) == std::string(lang::code(cd.id)));
        // English stays offered (it keeps the CD's text and voices; the hint says so) with the English sidebar art.
        CHECK(lang::availability(lang::Id::English, src).text && !lang::availability(lang::Id::English, src).needs.empty());
        const lang::Resolved en = lang::resolve({lang::Id::English, lang::Id::English, lang::Id::English}, src);
        CHECK(en.uiR16.empty() && en.movieLetter == 'e' && en.sel.text == lang::Id::English);
        // The other CD languages are not available from this folder.
        for (const Cd& other : cds)
            if (other.id != cd.id) CHECK(!lang::availability(other.id, src).text);
    }
    // An English data folder (US CD / Gruntmods Text.UIB says ENG): English, as before.
    {
        const fs::path data = tmp / "ENG" / "data";
        auto e = sentences(kEn, 20);
        e.emplace_back("Language", "ENG");
        writeFile(data / "UI_DATA" / "Text.UIB", uibBytes(e));
        writeFile(data / "UI_ENG.R16", "x");
        writeFile(data / "ui_FRE.r16", "x");  // (Gruntmods has every ui_<LNG>.r16)
        CHECK(lang::stockLanguage(d2k::formats::loadUib((data / "UI_DATA" / "Text.UIB").string()), data.string()) == lang::Id::English);
    }
    std::error_code ec;
    fs::remove_all(tmp, ec);

    // A real French CD v1.02 import: D2K_TEST_FRENCH_CD=<its Dune 2000/data folder> (skipped when unset).
    const char* fr = std::getenv("D2K_TEST_FRENCH_CD");
    const std::string frData = fr && *fr ? fr : "";
    if (!frData.empty() && fs::is_directory(frData, ec)) {
        const std::string text = d2k::formats::findFileNoCase(d2k::formats::findFileNoCase(frData, "UI_DATA"), "Text.UIB");
        const StringTable stock = d2k::formats::loadUib(text);
        CHECK(lang::stockTextLanguage(stock) == lang::Id::French);
        CHECK(lang::textLanguageByWords(stock) == lang::Id::French);  // the words agree with Language=FRE
        CHECK(lang::stockLanguage(stock, frData) == lang::Id::French);
        lang::Sources src;
        src.dataDir = frData;
        src.stockLanguage = lang::Id::French;
        const lang::Resolved r = lang::resolve({lang::Id::French, lang::Id::French, lang::Id::French}, src);
        CHECK(r.sel.text == lang::Id::French && r.sel.voices == lang::Id::French && !r.uiR16.empty() && !r.voicesDir.empty());
        std::printf("french CD: %s detected as French\n", text.c_str());
    }
}

void testLanguageData(const std::string& data) {
    namespace lang = d2k::formats::lang;
    namespace fs = std::filesystem;
    lang::Sources src;
    src.dataDir = data;
    src.translation = lang::scanTranslation((fs::path(data).parent_path().parent_path() / "ru-pc").string());
    const auto base = d2k::formats::loadUib(data + "/UI_DATA/Text.UIB");
    // lo2mis2.uil (Ordos mission 2 briefing) asks for "B_raider": only the case-insensitive GetTextID lookup
    // (OriginalUi::text) finds the Raider description "B_Raider" (Discord, Luca).
    CHECK(!base.find("B_raider") && base.findNoCase("B_raider") && base.findNoCase("B_raider") == base.find("B_Raider"));
    struct Want { lang::Id id; const char* ready; };
    const Want wants[] = {{lang::Id::English, "READY"}, {lang::Id::French, "PRET"}, {lang::Id::German, "BEREIT"},
                          {lang::Id::Spanish, "LISTO"}, {lang::Id::RussianPc, "\xC3\xCE\xD2\xCE\xC2\xCE"}};  // ГОТОВО
    for (const Want& w : wants) {
        const lang::Availability a = lang::availability(w.id, src);
        if (!a.text) continue;  // e.g. no ru-pc folder next to the game
        const lang::Resolved r = lang::resolve({w.id, w.id, w.id}, src);
        CHECK(!d2k::render::skirmishCreditsOverride(r));  // Stock text and Fargus keep the label from their UIB.
        d2k::formats::StringTable t = base;
        if (!r.textUib.empty()) t = lang::mergeTranslation(base, base, d2k::formats::loadUib(r.textUib));
        CHECK(t.find("Ready") && *t.find("Ready") == w.ready);
        CHECK(t.entries.size() >= base.entries.size() && t.entries[0].first == base.entries[0].first);
        CHECK(*t.find("VersionNumber") == *base.find("VersionNumber"));
        const std::string fnt = r.fontFnt.empty() ? data + "/FONT.FNT" : r.fontFnt;
        const std::string bin = r.fontBin.empty() ? data + "/bin/FONT.BIN" : r.fontBin;
        const auto font = d2k::formats::loadFont(fnt, bin);
        CHECK(font.textWidth(*t.find("Ready")) > 20);
        if (r.codepage == 1251) {
            // Cyrillic glyphs, distinct from the Latin look-alikes; a Gruntmods-only key stays English.
            CHECK(font.glyphFor(0xC3) && font.glyphFor(0xC3) != font.glyphFor('G') && font.glyphFor(0xFF));
            CHECK(t.find("Survival") && base.find("Survival") && *t.find("Survival") == *base.find("Survival"));
        }
        const std::string voices = r.voicesDir.empty() ? data + "/GAMESFXEng" : r.voicesDir;
        const std::string atack = d2k::formats::findFileNoCase(voices, "AI_ATACK.AUD");
        CHECK(!atack.empty() && d2k::formats::loadAud(atack).samples.size() > 1000);
        if (w.id != lang::Id::English) CHECK(r.sel.voices == w.id);
    }
}

// ---- OpenD2K's own missions (formats/mission_ini.hpp findBuiltinMission; docs/emperor-campaign.md) ----

// Synthetic: a built-in mission folder holds <stem>.ini + <stem>.MIS; the map is the BaseMap of the
// data folder and never a path. Built-in missions form their own campaign.
void testBuiltinMissionsSynthetic() {
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / uniqueName("d2k_builtin_missions");
    const std::string data = (root / "data").string(), camp = (root / "campaigns" / "demo").string();
    writeFile(root / "data" / "maps" / "BASE1.MAP", "map");
    writeFile(root / "data" / "Missions" / "Other.map", "map");
    writeFile(root / "campaigns" / "demo" / "X1.ini", "[Basic]\nName=Demo - Mission 1\nSideId=3\nBaseMap=base1\n");
    writeFile(root / "campaigns" / "demo" / "X1.MIS", "mis");
    writeFile(root / "campaigns" / "demo" / "X2.ini", "[Basic]\nName=Demo - Mission 2\nBaseMap=NotThere.MAP\n");
    writeFile(root / "campaigns" / "demo" / "X2.MIS", "mis");
    writeFile(root / "campaigns" / "demo" / "X3.ini", "[Basic]\nName=Demo - Mission 3\nBaseMap=../Missions/Other\n");
    CHECK(parseMissionIni(parseIni("[Basic]\nBaseMap=H5V1\n")).baseMap == "H5V1");
    CHECK(parseMissionIni(parseIni("[Basic]\nName=x\n")).baseMap.empty());
    std::error_code ec;
    const MissionFiles x1 = findBuiltinMission(data, {camp}, "x1");  // stems are case-insensitive
    CHECK(x1.builtin() && x1.dir == camp && x1.baseMap == "base1");
    CHECK(fs::equivalent(x1.ini, root / "campaigns" / "demo" / "X1.ini", ec) && fs::equivalent(x1.mis, root / "campaigns" / "demo" / "X1.MIS", ec));
    CHECK(fs::equivalent(x1.map, root / "data" / "maps" / "BASE1.MAP", ec));  // the player's own map
    const MissionFiles x2 = findBuiltinMission(data, {camp}, "X2");
    CHECK(x2.builtin() && x2.baseMap == "NotThere" && x2.map.empty());  // that map is not in this data
    const MissionFiles x3 = findBuiltinMission(data, {camp}, "X3");
    CHECK(x3.builtin() && x3.map.empty() && x3.mis.empty());  // BaseMap is a name, never a path
    CHECK(!findBuiltinMission(data, {camp}, "Other").builtin() && !findBuiltinMission(data, {}, "X1").builtin());
    CHECK(fs::equivalent(findDataMap(data, "other.MAP"), root / "data" / "Missions" / "Other.map", ec));
    CHECK(findDataMap(data, "X1.MAP").empty());
    fs::remove_all(root, ec);

    // Grouping: our missions make their own campaign with a fixed id, also next to community
    // missions of the same series name, and also with a single mission; AllMissionsOpen unlocks.
    const std::vector<CommunityMissionRef> refs = {
        {"E5V1", "The Hidden Hand - Mission 5: Port of Call", "OpenD2K", 3, "", "emperor"},
        {"E2V1", "The Hidden Hand - Mission 2a: No Witnesses", "OpenD2K", 3, "", "emperor"},
        {"E2V2", "The Hidden Hand - Mission 2b: No Witnesses", "OpenD2K", 3, "", "emperor"},
        {"HH8", "The Hidden Hand - Mission 8", "Someone", 0, "", ""},
        {"HH9", "The Hidden Hand - Mission 9", "Someone", 0, "", ""},
        {"S1", "Solo - Mission 1", "OpenD2K", 3, "", "solo"},
    };
    const auto camps = buildCommunityCampaigns(refs, "");
    CHECK(camps.size() == 3);
    const CommunityCampaign* ours = nullptr;
    for (const auto& c : camps) {
        if (c.builtin == "emperor") ours = &c;
        if (c.builtin.empty()) CHECK(c.id == "the_hidden_hand" && c.steps.size() == 2 && c.steps[0].stems.front() == "HH8");
        if (c.builtin == "solo") CHECK(c.steps.size() == 1 && c.id == "opend2k_solo");
    }
    CHECK(ours && ours->id == "opend2k_emperor" && ours->name == "The Hidden Hand" && ours->side == 3 && ours->steps.size() == 2);
    if (ours && ours->steps.size() == 2) {
        CHECK((ours->steps[0].stems == std::vector<std::string>{"E2V1", "E2V2"}) && ours->steps[0].label == "Mission 2");
        CHECK(ours->steps[1].stems == std::vector<std::string>{"E5V1"} && ours->steps[1].label == "Mission 5");
        CommunityCampaign c = *ours;
        const CommunityProgress none;
        CHECK(communityStepUnlocked(c, 0, none) && !communityStepUnlocked(c, 1, none));
        c.allOpen = true;
        CHECK(communityStepUnlocked(c, 1, none) && communityNextStep(c, none) == 0);
    }
}

// The mission compiler (tools/mission/mis_tool.py) against original .MIS files, read with our
// loader: decompile to the text spec, compile it again - the same bytes and the same MisFile.
// Needs the game data and Python (skipped otherwise). No original bytes are kept anywhere.
void testMissionCompiler(const std::string& data) {
#if defined(D2K_PYTHON) && defined(D2K_MISSION_TOOL)
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / uniqueName("d2k_mis_compiler");
    std::error_code ec;
    fs::create_directories(tmp, ec);
    auto tool = [&](const std::string& args) {
        std::string cmd = std::string("\"") + D2K_PYTHON + "\" -I \"" + D2K_MISSION_TOOL + "\" " + args;
#ifdef _WIN32
        cmd = "\"" + cmd + "\" > NUL";  // cmd.exe strips one pair of quotes
#else
        cmd += " > /dev/null";
#endif
        return std::system(cmd.c_str()) == 0;
    };
    int done = 0;
    const std::pair<const char*, const char*> files[] = {{"maps", "_A2V1.MIS"}, {"maps", "_H5V1.MIS"}, {"maps", "_O9V2.MIS"},
                                                         {"Missions", "_FEYS01V1.MIS"}};
    for (const auto& [dir, name] : files) {
        const std::string src = findFileNoCase(data + "/" + dir, name);
        if (src.empty()) continue;
        const std::string spec = (tmp / (std::string(name) + ".txt")).string(), out = (tmp / name).string();
        if (!tool("decompile \"" + src + "\" \"" + spec + "\"")) {
            std::puts("mission compiler: Python could not run tools/mission/mis_tool.py, skipping");
            break;
        }
        CHECK(tool("compile \"" + spec + "\" \"" + out + "\""));
        if (!fs::exists(out, ec)) continue;
        const auto a = readFile(src), b = readFile(out);
        CHECK(a == b);
        const MisFile ma = loadMis(src), mb = loadMis(out);
        CHECK(ma.techLevel == mb.techLevel && ma.startingMoney == mb.startingMoney && ma.houseId == mb.houseId);
        CHECK(ma.allegiance == mb.allegiance && ma.aiSegments == mb.aiSegments && ma.timeLimit == mb.timeLimit);
        CHECK(ma.events == mb.events && ma.conditions == mb.conditions && ma.tileset == mb.tileset);
        CHECK(ma.tileAttributes == mb.tileAttributes && ma.extended == mb.extended);
        CHECK(ma.extEvents == mb.extEvents && ma.extConditions == mb.extConditions);
        // The spec is text a person can read: named sides and typed events, not a hex dump.
        const auto text = readFile(spec);
        const std::string s(text.begin(), text.end());
        CHECK(s.find("side 1 house=") != std::string::npos && s.find("\nevent ") != std::string::npos);
        ++done;
    }
    fs::remove_all(tmp, ec);
    if (done) std::printf("mission compiler: %d original .MIS files identical after decompile + compile\n", done);
#else
    (void)data;
    std::puts("mission compiler: no Python at configure time, skipping the round trip");
#endif
}

// The shipped campaign folders: our own work only - .ini / .mis.txt / .MIS and, for a mission on a
// map of our own, .map.txt (the layout) / .MAP (built from it by tools/mission/map_tool.py); a
// mission without its own map names a BaseMap of the player's data. Never an original map. Every
// mission is an extended .MIS and has the text of every message it shows; no [Vars] (the campaign
// runs on the stock rules).
void testLocalizedIniSynthetic() {
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / uniqueName("d2k_localized_ini");
    const std::string base = (root / "M1.ini").string();
    writeFile(root / "M1.ini", "[Basic]\nName=Demo - Mission 1: Harbour\nSideId=3\nBriefing=One.__Two.\n[Text]\n9001=Hello\n9002=Bye\n");
    // Partial overlay (UTF-8): Name and message 9001 only; the briefing and 9002 fall back to the base file.
    writeFile(root / "M1.de.ini", "[Basic]\nName=Demo - Mission 1: Hafen \xC3\xBC" "ber\nSideId=7\n[Text]\n9001=Hallo\n");
    writeFile(root / "M1.ru.ini", "[Basic]\nBriefing=\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82.__\xD0\x94\xD0\xB2\xD0\xB0.\n");
    CHECK(isLocalizedIniName("E5V1.de.ini") && isLocalizedIniName("e5v1.RU.INI") && isLocalizedIniName("E5V1.zh-CN.ini") &&
          !isLocalizedIniName("E5V1.ini") &&
          !isLocalizedIniName("campaign.ini") && !isLocalizedIniName("E5V1.de.MIS"));
    CHECK(!localizedIniPath(base, "de").empty() && localizedIniPath(base, "fr").empty() && localizedIniPath(base, "").empty());
    const MissionIni en = loadMissionIni(base, "");
    CHECK(en.name == "Demo - Mission 1: Harbour" && en.text.at(9001) == "Hello");
    const MissionIni fr = loadMissionIni(base, "fr");  // no French file: the English one
    CHECK(fr.name == en.name && fr.briefing == en.briefing && fr.text == en.text);
    const MissionIni de = loadMissionIni(base, "de");
    CHECK(de.codepage == lang::kUtf8 && de.name == "Demo - Mission 1: Hafen \xC3\xBC" "ber" && de.briefing == "One.__Two." &&
          de.text.at(9001) == "Hallo" && de.text.at(9002) == "Bye" && de.sideId == 3);
    const MissionIni ru = loadMissionIni(base, "ru");
    CHECK(ru.name == en.name && ru.briefing == "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82.__\xD0\x94\xD0\xB2\xD0\xB0." && ru.text == en.text);
    CHECK(missionBriefingUtf8(parseMissionIni(parseIni("[Basic]\nBriefing=守住前哨。¬等待援军。__援军已到。\n"))) ==
          "守住前哨。\n等待援军。\n\n援军已到。");
    CHECK(missionBriefingUtf8(parseMissionIni(parseIni("[Basic]\nBriefing=\xAC\nTextUibBriefingKey=Brief\n"))).empty());
    // The base file in Latin-1 stays right next to a UTF-8 overlay.
    writeFile(root / "M2.ini", "[Basic]\nName=Caf\xE9 - Mission 1\n[Text]\n9001=Gr\xE2" "ce\n9002=ok\n");
    writeFile(root / "M2.fr.ini", "[Text]\n9002=d'accord \xC3\xA9\n");
    const MissionIni m2 = loadMissionIni((root / "M2.ini").string(), "fr");
    CHECK(m2.codepage == lang::kUtf8 && m2.name == "Caf\xC3\xA9 - Mission 1" && m2.text.at(9001) == "Gr\xC3\xA2" "ce" &&
          m2.text.at(9002) == "d'accord \xC3\xA9");
    // The language names and the suffix of each.
    CHECK(std::string(lang::campaignSuffix(lang::Id::English)).empty() && std::string(lang::campaignSuffix(lang::Id::French)) == "fr" &&
          std::string(lang::campaignSuffix(lang::Id::German)) == "de" && std::string(lang::campaignSuffix(lang::Id::Spanish)) == "es");
    for (lang::Id id : {lang::Id::RussianPs1, lang::Id::RussianPc, lang::Id::Russian}) CHECK(std::string(lang::campaignSuffix(id)) == "ru");
    // Translated mission names still group: "Mission" in Spanish / Russian.
    CHECK(parseCommunityMissionName("La Mano Oculta - Misi\xC3\xB3n 5: Escala").valid &&
          parseCommunityMissionName("La Mano Oculta - Misi\xC3\xB3n 5: Escala").number == 5);
    CHECK(parseCommunityMissionName("\xD0\xA1\xD0\xBA\xD1\x80\xD1\x8B\xD1\x82\xD0\xB0\xD1\x8F - \xD0\x9C\xD0\xB8\xD1\x81\xD1\x81\xD0\xB8\xD1\x8F 7: X").number == 7);
    const auto zh = parseCommunityMissionName("幕后之手 - 任务 7：试炼");
    CHECK(zh.valid && zh.series == "幕后之手" && zh.number == 7);
    std::error_code ec;
    fs::remove_all(root, ec);
}

void testCampaignFolders() {
#ifdef D2K_CAMPAIGNS_DIR
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const fs::path root = D2K_CAMPAIGNS_DIR;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        std::puts("campaigns/ not found, skipping the campaign folder checks");
        return;
    }
    int missions = 0;
    std::map<std::string, int> localized;
    for (const auto& dir : fs::directory_iterator(root, ec)) {
        if (!dir.is_directory(ec)) continue;
        for (const auto& e : fs::directory_iterator(dir.path(), ec)) {
            const std::string name = e.path().filename().string();
            if (e.is_directory(ec)) {
                // voice/: OpenD2K's own generated speech (the announcer, tools/voice/emperor_announcer.py, and the unit
                // replies VSELn / VCONFn / ISELn / ICONFn, tools/voice/emperor_unit_radio.py), Westwood AUD files named
                // by event. Each translated folder contains a subset of the English events.
                CHECK(name == "voice");
                std::set<std::string> english;
                auto checkVoice = [&](const fs::path& folder, bool translated) {
                    int lines = 0;
                    for (const auto& v : fs::directory_iterator(folder, ec)) {
                        const std::string vn = v.path().filename().string();
                        if (!translated && v.is_directory(ec)) {
                            CHECK(vn == "ru" || vn == "de" || vn == "fr" || vn == "es" || vn == "uk" || vn == "zh-CN" || vn == "nl");
                            continue;
                        }
                        CHECK(v.is_regular_file(ec) && vn.ends_with(".AUD") && vn.size() > 4);
                        for (char ch : vn.substr(0, vn.size() - 4)) CHECK((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'));
                        if (translated) CHECK(english.count(vn) == 1);
                        else english.insert(vn);
                        const AudClip clip = loadAud(v.path().string());
                        CHECK(clip.sampleRate == 22050 && clip.channels == 1 && !clip.samples.empty());
                        ++lines;
                    }
                    CHECK(lines > 0);
                    std::printf("campaign voice: %d generated lines in %s\n", lines, folder.string().c_str());
                    return lines;
                };
                checkVoice(e.path(), false);
                for (const char* sub : {"ru", "de", "fr", "es"})
                    if (fs::is_directory(e.path() / sub, ec)) checkVoice(e.path() / sub, true);
                if (dir.path().filename() == "emperor")
                    CHECK(checkVoice(e.path() / "nl", true) == 69);  // 47 announcements, 12 replies and 10 territory-map lines
                continue;
            }
            std::string low = name;
            for (auto& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (isLocalizedIniName(name)) {
                // <stem>.<fr|de|es|ru>.ini: UTF-8 texts with exactly the keys of the English <stem>.ini, per [Basic] /
                // [Text] (docs/campaign-localization.md); the merged file is a valid mission name.
                const std::string stem0 = e.path().stem().stem().string();
                const std::string suffix = e.path().stem().extension().string().substr(1);
                const std::string basePath = findFileNoCase(dir.path().string(), stem0 + ".ini");
                CHECK(!basePath.empty());
                if (basePath.empty()) continue;
                const IniFile en = readIni(basePath), tr = readIni(e.path().string());
                const std::string trRaw = [&] {
                    std::ifstream f(e.path(), std::ios::binary);
                    return std::string(std::istreambuf_iterator<char>(f), {});
                }();
                // UTF-8 (a Dutch file may have no accent at all: plain ASCII is UTF-8 too).
                const bool ascii = std::all_of(trRaw.begin(), trRaw.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
                CHECK((ascii || lang::isUtf8(trRaw)) && trRaw.find('\r') == std::string::npos);
                CHECK(!tr.count("vars") && !tr.count("data") && !tr.count("sides"));
                // [Basic]: Name and Briefing, and CoopBriefing (0.0.7) when the English file has one (the rest - side,
                // music, map - is the English file's).
                const IniSection* tb = iniSection(tr, "Basic");
                const bool coop = !iniGet(en, "Basic", "CoopBriefing").empty();
                CHECK(tb && tb->size() == (coop ? 3u : 2u) && (*tb)[0].first == "Name" && (*tb)[1].first == "Briefing" &&
                      (!coop || (*tb)[2].first == "CoopBriefing"));
                const std::string enBrief = iniGet(en, "Basic", "Briefing"), trBrief = iniGet(tr, "Basic", "Briefing");
                auto count = [](const std::string& hay, const std::string& needle) {
                    int n = 0;
                    for (std::size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + needle.size())) ++n;
                    return n;
                };
                CHECK(!trBrief.empty() && count(trBrief, "__") == count(enBrief, "__"));
                {
                    std::string t = trBrief;  // only "__" paragraph breaks: a single '_' is a line break to the game
                    for (std::size_t p = t.find("__"); p != std::string::npos; p = t.find("__")) t.erase(p, 2);
                    CHECK(t.find('_') == std::string::npos);
                }
                // [Text]: the same ids, in the same order, none empty.
                const IniSection* et = iniSection(en, "Text");
                const IniSection* tt = iniSection(tr, "Text");
                CHECK(et && tt && et->size() == tt->size());
                if (et && tt && et->size() == tt->size())
                    for (std::size_t i = 0; i < et->size(); ++i) CHECK((*et)[i].first == (*tt)[i].first && !(*tt)[i].second.empty());
                // The merged mission name still parses as "<campaign> - Mission <n>: <title>" with the same number.
                const MissionIni merged = loadMissionIni(basePath, suffix);
                const MissionIni plain = loadMissionIni(basePath);
                CHECK(merged.name != plain.name && merged.briefing != plain.briefing && merged.sideId == plain.sideId);
                CHECK(parseCommunityMissionName(lang::sourceToUtf8(merged.name, merged.codepage)).valid);
                CHECK(parseCommunityMissionName(lang::sourceToUtf8(merged.name, merged.codepage)).number ==
                      parseCommunityMissionName(plain.name).number);
                CHECK(merged.text.size() == plain.text.size() && (ascii || merged.codepage == lang::kUtf8));
                // The loader gives the translated file's own briefing and messages.
                CHECK(merged.briefing == trBrief && merged.name == iniGet(tr, "Basic", "Name"));
                CHECK(tt && !tt->empty() && merged.text.at(std::atoi((*tt)[0].first.c_str())) == (*tt)[0].second);
                ++localized[suffix];
                continue;
            }
            const bool ini = low.ends_with(".ini"), spec = low.ends_with(".mis.txt"), mis = low.ends_with(".mis");
            // A .MAP here is a map of our own: it must have its layout spec (<stem>.map.txt, the
            // source map_tool.py builds it from) next to it - never an original map.
            const bool mapSpec = low.ends_with(".map.txt"), map = low.ends_with(".map");
            CHECK(ini || spec || mis || mapSpec || map);
            if (map) CHECK(!findFileNoCase(dir.path().string(), e.path().stem().string() + ".map.txt").empty());
            if (!ini || low == "campaign.ini") continue;
            const std::string stem = e.path().stem().string();
            const MissionIni mi = loadMissionIni(e.path().string());
            const bool ownMap = !findFileNoCase(dir.path().string(), stem + ".MAP").empty();
            CHECK(mi.present && (ownMap != !mi.baseMap.empty()) && mi.sideId == 3 && !mi.briefing.empty() && mi.vars.empty());
            CHECK(parseCommunityMissionName(mi.name).valid);
            const std::string misPath = findFileNoCase(dir.path().string(), stem + ".MIS");
            CHECK(!misPath.empty() && !findFileNoCase(dir.path().string(), stem + ".mis.txt").empty());
            if (misPath.empty()) continue;
            CHECK(fs::file_size(misPath, ec) == 143014);
            const MisFile m = loadMis(misPath);
            CHECK(m.extended && !m.tileset.empty() && !m.tileAttributes.empty() && m.houseId[3] == 3);
            for (const auto& ev : m.extEvents) {
                if (ev[13] != 17) continue;  // Show Message: its text id (data + 21) must be in [Text]
                std::uint32_t id = 0;
                std::memcpy(&id, ev.data() + 47 + 21, 4);
                CHECK(mi.text.count(static_cast<int>(id)) == 1);
            }
            ++missions;
        }
    }
    CHECK(missions >= 2);
    // The Emperor campaign is translated into every game language, mission by mission.
    for (const char* lg : {"fr", "de", "es", "ru", "uk", "zh-CN", "nl", "pl"}) CHECK(localized[lg] == localized["fr"] && localized[lg] >= 9);
    std::printf("campaign folders: %d missions, our own scripts, text and maps only; translations fr %d de %d es %d ru %d uk %d zh-CN %d nl %d pl %d\n",
                missions, localized["fr"], localized["de"], localized["es"], localized["ru"], localized["uk"], localized["zh-CN"],
                localized["nl"], localized["pl"]);
#endif
}

// Rule and animation have separate hover text. Only the animation owns
// the looping demonstration. Both lookups use the localised row label.
void testPlacementHelp() {
    using namespace d2k::render;
    for (const char* locale : {"en", "fr", "de", "es", "ru-pc", "uk", "zh-CN", "nl", "pl"}) {
        setUiLanguage(locale);
        const auto* rule = optionHelp(tr("Building placement"));
        const auto* visual = optionHelp(tr("Building animation"));
        CHECK(rule && *rule->text && !*rule->clip);
        CHECK(visual && *visual->text && std::string(visual->clip) == "building-placement");
        CHECK(rule && visual && std::string(rule->text) != visual->text);
    }
    setUiLanguage("en");
}

// Українська (docs/languages.md "Ukrainian"): OpenD2K's own text only (text_uk.tsv over the English Text.UIB, CP1251),
// English voices (the Emperor announcer in Ukrainian) and cutscenes, English in Graphics: Original (no bitmap font has its letters).
// Both front ends share these controls. The Mac modifier, batch size and the
// distinction between ongoing production and choosing a producer should remain discoverable.
void testSharedOptionsHelp() {
    using namespace d2k::render;
    for (const char* locale : {"en", "fr", "de", "es", "ru-pc", "uk", "zh-CN", "nl", "pl"}) {
        setUiLanguage(locale);
        for (const char* label : {"Factory queues", "Production queue", "Music preview", "Menu style"}) {
            const auto* entry = optionHelp(tr(label));
            CHECK(entry && *entry->text);
            if (!entry || !entry->text) continue;
            const std::string info = entry->text;
            if (std::string(label) == "Production queue") {
                CHECK(info.find("Option") != std::string::npos && info.find("10") != std::string::npos);
                CHECK(std::string(entry->clip) == "production-queue");
            }
            if (std::string(label) == "Factory queues") CHECK(std::string(entry->clip) == "factory-queues");
        }
    }
    setUiLanguage("en");
}

void testUkrainian() {
    namespace lang = d2k::formats::lang;
    using lang::Id;
    lang::Sources s;
    CHECK(!lang::availability(Id::Ukrainian, s).any() && !lang::availability(Id::Ukrainian, s).needs.empty());
    CHECK(lang::resolve({Id::Ukrainian, Id::Ukrainian, Id::Ukrainian}, s).sel.text == Id::English);
    s.ukOwnText = "text_uk.tsv";
    const lang::Availability a = lang::availability(Id::Ukrainian, s);
    CHECK(a.text && a.voices && !a.movies && a.needs.empty());
    lang::Selection sel{Id::Ukrainian, Id::Ukrainian, Id::Ukrainian};
    const lang::Resolved r = lang::resolve(sel, s);
    CHECK(r.sel.text == Id::Ukrainian && r.codepage == 1251 && r.ownTextTsv == "text_uk.tsv" && r.textUib.empty());
    CHECK(r.fontFnt.empty() && r.uiR16.empty() && !r.bitmapCyrillic);
    CHECK(r.sel.voices == Id::Ukrainian && r.voicesDir.empty() && r.movieLetter == 'e' && r.movieDirs.empty());
    // A bitmap font without Cyrillic: Ukrainian by the national transliteration, word-start forms, all caps kept.
    {
        const std::string uk = lang::toCodepage("Ґанок Їжак Київ, згода й щука; ПРЯНОЩІ - Юрій з'їв яєць. Б'ємося!", 1251);
        lang::setTranslitUkrainian(true);
        CHECK(lang::recode(uk, 1251, 1252) == "Ganok Yizhak Kyiv, zghoda y shchuka; PRIANOSHCHI - Yurii z'iv yaiets. B'iemosia!");
        lang::setTranslitUkrainian(false);
        CHECK(lang::recode(lang::toCodepage("Щука", 1251), 1251, 1252) == "Shchuka");  // Russian table unchanged
    }
    s.ukVoicesDir = "uk-ai/GAMESFX";  // the Ukrainian AI voices, when generated
    CHECK(lang::resolve(sel, s).voicesDir == "uk-ai/GAMESFX");
    s.ukVoicesDir.clear();
    // Graphics: Original keeps Ukrainian too (OpenD2K's own Cyrillic bitmap glyphs, formats/cyrillic_font.hpp).
    const lang::Resolved o = lang::resolve(sel, s);
    CHECK(o.sel.text == Id::Ukrainian && o.codepage == 1251);
    CHECK(lang::fromCode("uk") == Id::Ukrainian && std::string(lang::code(Id::Ukrainian)) == "uk");
    CHECK(std::string(lang::campaignSuffix(Id::Ukrainian)) == "uk" && !lang::isRussian(Id::Ukrainian));
    CHECK(lang::displayName(Id::Ukrainian, 1251) == "\xD3\xEA\xF0\xE0\xBF\xED\xF1\xFC\xEA\xE0");  // "Українська"
    CHECK(lang::displayName(Id::Ukrainian, 1252) == "Ukrainian");
    CHECK(lang::fromCode("ua") == Id::Ukrainian && lang::fromCode("UA") == Id::Ukrainian);  // the alias
    const std::string letters = "\xD1\x97\xD0\xB6\xD0\xB0\xD0\xBA \xD2\x91 \xD1\x94 \xD1\x96 \xD0\x87\xD0\x84\xD0\x86\xD2\x90";  // "їжак ґ є і ЇЄІҐ"
    CHECK(lang::encodable(letters, 1251) && lang::toUtf8(lang::toCodepage(letters, 1251), 1251) == letters);
    // The Enhanced / 3D interface (render/ui_text_uk.inc): every English label and hover description has a Ukrainian
    // row, and no row is left over from a renamed key.
    {
        const std::vector<std::string> gaps = d2k::render::ukrainianCoverageGaps();
        for (const std::string& g : gaps) std::fprintf(stderr, "Ukrainian UI text missing: %s\n", g.c_str());
        CHECK(gaps.empty());
    }
#ifdef D2K_CAMPAIGNS_DIR
    // The shipped text: every value converts to CP1251 as is, and it covers the keys of OpenD2K's Russian text.
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(D2K_CAMPAIGNS_DIR).parent_path() / "assets" / "lang";
    auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    const std::string uk = read(dir / "uk" / "text_uk.tsv"), ru = read(dir / "ru" / "text_ru.tsv");
    if (uk.empty() || ru.empty()) {
        std::puts("assets/lang not found, skipping the Ukrainian text checks");
        return;
    }
    const lang::OwnText ut = lang::parseOwnText(uk), rt = lang::parseOwnText(ru);
    // Every Russian key, in the Russian order; Ukrainian may add more (the briefings the Russian text lacks).
    std::size_t ri = 0;
    for (const auto& u : ut.entries) {
        CHECK(!u.value.empty() && lang::encodable(u.value, 1251));
        if (ri < rt.entries.size() && u.key == rt.entries[ri].key && u.occurrence == rt.entries[ri].occurrence) {
            CHECK(u.value.find_first_not_of(' ') == rt.entries[ri].value.find_first_not_of(' '));  // leading spaces kept
            ++ri;
        }
    }
    CHECK(ri == rt.entries.size());
    std::printf("Ukrainian text: %zu values (%zu beyond the Russian text)\n", ut.entries.size(), ut.entries.size() - ri);
#endif
}

// 简体中文 (docs/languages.md "Simplified Chinese"): OpenD2K's own UTF-8 text (text_zh-CN.tsv over the English Text.UIB),
// English voices and cutscenes; the Enhanced / 3D interface rows (render/ui_text_zh_cn.inc + the option descriptions in
// ui_text_option_help_zh_cn.inc) cover every English label and description, with no row left over from a renamed key.
void testChinese() {
    namespace lang = d2k::formats::lang;
    using lang::Id;
    lang::Sources s;
    CHECK(!lang::availability(Id::ChineseSimplified, s).any());
    CHECK(lang::resolve({Id::ChineseSimplified, Id::ChineseSimplified, Id::ChineseSimplified}, s).sel.text == Id::English);
    s.zhOwnText = "text_zh-CN.tsv";
    const lang::Resolved r = lang::resolve({Id::ChineseSimplified, Id::ChineseSimplified, Id::ChineseSimplified}, s);
    CHECK(r.sel.text == Id::ChineseSimplified && r.codepage == lang::kUtf8 && r.ownTextTsv == "text_zh-CN.tsv");
    // Speech: Chinese (the Emperor's Chinese lines; the original speech from the zh-ai set, else English).
    CHECK(r.fontFnt.empty() && r.uiR16.empty() && r.sel.voices == Id::ChineseSimplified && r.movieLetter == 'e');
    CHECK(lang::fromCode("zh-CN") == Id::ChineseSimplified && lang::fromCode("ZH-cn") == Id::ChineseSimplified);
    CHECK(lang::fromCode("uk") == Id::Ukrainian && lang::fromCode("ua") == Id::Ukrainian);  // (the Ukrainian alias stays)
    CHECK(std::string(lang::campaignSuffix(Id::ChineseSimplified)) == "zh-CN" && lang::codepageOf(Id::Ukrainian) == 1251);
    const std::vector<std::string> gaps = d2k::render::coverageGaps("zh-CN");
    for (const std::string& g : gaps) std::fprintf(stderr, "Chinese UI text missing: %s\n", g.c_str());
    CHECK(gaps.empty());
}

void testPolish() {
    namespace lang = d2k::formats::lang;
    using lang::Id;
    lang::Sources s;
    const lang::Selection pl{Id::Polish, Id::Polish, Id::Polish};
    CHECK(lang::fromCode("PL") == Id::Polish && std::string(lang::code(Id::Polish)) == "pl");
    CHECK(std::string(lang::nativeName(Id::Polish)) == "Polski" && std::string(lang::campaignSuffix(Id::Polish)) == "pl");
    CHECK(!lang::availability(Id::Polish, s).any() && lang::resolve(pl, s).sel.text == Id::English);
    s.plOwnText = "text_pl.tsv";
    const auto a = lang::availability(Id::Polish, s);
    CHECK(a.text && !a.voices && !a.movies);
    const auto r = lang::resolve(pl, s);
    CHECK(r.sel.text == Id::Polish && r.codepage == lang::kUtf8 && r.ownTextTsv == s.plOwnText && r.textUib.empty());
    CHECK(r.sel.voices == Id::English && r.sel.movies == Id::English && r.movieLetter == 'e');
    CHECK(lang::upper("Zażółć gęślą jaźń", r.codepage) == "ZAŻÓŁĆ GĘŚLĄ JAŹŃ");
    CHECK(lang::upper("Ukryta ręka", r.codepage) == "UKRYTA RĘKA");
    CHECK(lang::expandUibBreaks("Zbuduj¬rafinerię", r.codepage) == "Zbuduj\nrafinerię");
    d2k::render::UiLanguageScope scope;
    d2k::render::setUiLanguage("pl");
    CHECK(std::string(d2k::render::tr("Language")) == "Język");
    CHECK(std::string(d2k::render::tr("Save game")) == "Zapisz grę");
    const auto gaps = d2k::render::coverageGaps("pl");
    for (const auto& g : gaps) std::fprintf(stderr, "Polish UI: %s\n", g.c_str());
    CHECK(gaps.empty());
#ifdef D2K_CAMPAIGNS_DIR
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(D2K_CAMPAIGNS_DIR).parent_path() / "assets" / "lang";
    auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    const auto raw = read(dir / "pl" / "text_pl.tsv");
    if (!fs::is_directory(dir)) return;
    CHECK(lang::isUtf8(raw));
    const auto polish = lang::parseOwnText(raw), reference = lang::parseOwnText(read(dir / "nl" / "text_nl.tsv"));
    CHECK(!polish.entries.empty() && polish.entries.size() == reference.entries.size());
    for (std::size_t i = 0; i < polish.entries.size() && i < reference.entries.size(); ++i) {
        const auto& p = polish.entries[i];
        const auto& n = reference.entries[i];
        CHECK(p.key == n.key && p.occurrence == n.occurrence);
        CHECK(!p.value.empty() && p.value.find_first_not_of(' ') == n.value.find_first_not_of(' '));
    }
    std::printf("Polish text: %zu values\n", polish.entries.size());
#endif
}

// Nederlands (docs/languages.md "Nederlands (Dutch)"): OpenD2K's own text (text_nl.tsv over the English Text.UIB,
// CP1252), Dutch speech, English cutscenes and the English bitmap fonts (with the Latin-1 accents) in Graphics: Original;
// the Enhanced / 3D interface rows (render/ui_text_nl.inc) cover every English label and description.
void testDutch() {
    namespace lang = d2k::formats::lang;
    using lang::Id;
    lang::Sources s;
    CHECK(!lang::availability(Id::Dutch, s).any() && !lang::availability(Id::Dutch, s).needs.empty());
    CHECK(lang::resolve({Id::Dutch, Id::Dutch, Id::Dutch}, s).sel.text == Id::English);
    s.nlOwnText = "text_nl.tsv";
    const lang::Availability a = lang::availability(Id::Dutch, s);
    CHECK(a.text && a.voices && !a.movies && a.needs.empty());
    const lang::Resolved r = lang::resolve({Id::Dutch, Id::Dutch, Id::Dutch}, s);
    CHECK(r.sel.text == Id::Dutch && r.codepage == 1252 && r.ownTextTsv == "text_nl.tsv" && r.textUib.empty());
    CHECK(r.fontFnt.empty() && r.uiR16.empty() && !r.bitmapCyrillic);
    CHECK(r.sel.voices == Id::Dutch && r.voicesDir.empty() && r.sel.movies == Id::Dutch && r.movieLetter == 'e' && r.movieDirs.empty());
    CHECK(lang::fromCode("nl") == Id::Dutch && lang::fromCode("NL") == Id::Dutch && std::string(lang::code(Id::Dutch)) == "nl");
    CHECK(std::string(lang::campaignSuffix(Id::Dutch)) == "nl" && !lang::isRussian(Id::Dutch) && lang::codepageOf(Id::Dutch) == 1252);
    CHECK(lang::displayName(Id::Dutch, 1252) == "Nederlands" && lang::displayName(Id::Dutch, 1251) == "Nederlands");
    CHECK(lang::toCodepage("financi\xC3\xAB" "le re\xC3\xAB" "el", 1252) == "financi\xEB" "le re\xEB" "el");  // ë in CP1252
    {
        const std::vector<std::string> gaps = d2k::render::coverageGaps("nl");
        for (const std::string& g : gaps) std::fprintf(stderr, "Dutch UI text missing: %s\n", g.c_str());
        CHECK(gaps.empty());
    }
#ifdef D2K_CAMPAIGNS_DIR
    // The shipped text: the keys of the Ukrainian text in its order, every value in CP1252, leading spaces kept; with the
    // game data, every character it uses has a glyph in the English bitmap font (Graphics: Original).
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(D2K_CAMPAIGNS_DIR).parent_path() / "assets" / "lang";
    auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    const std::string nl = read(dir / "nl" / "text_nl.tsv"), uk = read(dir / "uk" / "text_uk.tsv");
    if (nl.empty() || uk.empty()) {
        std::puts("assets/lang not found, skipping the Dutch text checks");
        return;
    }
    const lang::OwnText nt = lang::parseOwnText(nl), ut = lang::parseOwnText(uk);
    CHECK(nt.entries.size() == ut.entries.size());
    std::string used;
    for (std::size_t i = 0; i < nt.entries.size() && i < ut.entries.size(); ++i) {
        const auto& n = nt.entries[i];
        const auto& u = ut.entries[i];
        CHECK(n.key == u.key && n.occurrence == u.occurrence);
        CHECK(!n.value.empty() && lang::encodable(n.value, 1252));
        CHECK(n.value.find_first_not_of(' ') == u.value.find_first_not_of(' '));
        used += lang::toCodepage(n.value, 1252);
    }
    std::printf("Dutch text: %zu values\n", nt.entries.size());
    const fs::path data = fs::path(D2K_CAMPAIGNS_DIR).parent_path() / "game" / "Dune 2000" / "data";
    if (fs::exists(data / "FONT.FNT") && fs::exists(data / "bin" / "FONT.BIN")) {
        const auto font = d2k::formats::loadFont((data / "FONT.FNT").string(), (data / "bin" / "FONT.BIN").string());
        int missing = 0;
        for (const unsigned char c : used)
            if (c >= 0x80 && c != 0xAC && !font.glyphFor(c)) ++missing;  // (0xAC = the Text.UIB line break)
        if (missing) std::fprintf(stderr, "Dutch text: %d accented characters without a glyph in FONT.FNT\n", missing);
        CHECK(missing == 0);
    }
#endif
}

// forEachDirEntry never throws: a missing folder and an unreadable one visit nothing (the range-for over
// fs::directory_iterator(dir, ec) used to throw filesystem_error from operator++).
void testDirIterationNeverThrows() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base = fs::temp_directory_path(ec) / "d2k_dir_iter_test";
    fs::remove_all(base, ec);
    fs::create_directories(base / "ok" / "sub", ec);
    std::ofstream(base / "ok" / "a.txt") << "x";
    std::ofstream(base / "ok" / "sub" / "b.txt") << "y";
    int n = 0;
    d2k::formats::forEachDirEntry(base / "ok", [&](const fs::directory_entry&) { ++n; });
    CHECK(n == 2);
    n = 0;
    d2k::formats::forEachDirEntry(base / "ok", [&](const fs::directory_entry&) { ++n; return true; });  // stops early
    CHECK(n == 1);
    n = 0;
    d2k::formats::forEachDirEntryRecursive(base / "ok", [&](const fs::directory_entry&) { ++n; });
    CHECK(n == 3);
    n = 0;
    bool threw = false;
    try {
        d2k::formats::forEachDirEntry(base / "missing", [&](const fs::directory_entry&) { ++n; });
        d2k::formats::forEachDirEntryRecursive(base / "missing", [&](const fs::directory_entry&) { ++n; });
        d2k::formats::forEachDirEntry(base / "ok" / "a.txt", [&](const fs::directory_entry&) { ++n; });  // not a folder
#ifndef _WIN32
        fs::create_directories(base / "locked", ec);
        std::ofstream(base / "locked" / "c.txt") << "z";
        fs::permissions(base / "locked", fs::perms::none, ec);
        d2k::formats::forEachDirEntry(base / "locked", [&](const fs::directory_entry&) { ++n; });
        d2k::formats::forEachDirEntryRecursive(base / "locked", [&](const fs::directory_entry&) { ++n; });
        fs::permissions(base / "locked", fs::perms::owner_all, ec);
#endif
    } catch (...) {
        threw = true;
    }
    CHECK(!threw);
    // (root can read a chmod 000 folder; everywhere else nothing is visited)
#ifndef _WIN32
    CHECK(n == 0 || ::geteuid() == 0);
#else
    CHECK(n == 0);
#endif
    fs::remove_all(base, ec);
}

// Free player colours: ramp generation and the distinctness rule (formats/colour_ramp.hpp).
void testColourRamp(const std::string& data) {
    using namespace d2k::formats;
    auto Lstar = [](Rgba c) { return rgbToLab(rgbaToRgb(c)).L; };
    // Any base colour: shade 8 is the base, the lightness never goes down from shade 0 to 15.
    for (std::uint32_t base : {0x2850D0u, 0xD03030u, 0x30A040u, 0xE0C020u, 0xA040C0u, 0x40C8C8u, 0xF08020u, 0x7A7A7Au, 0x483010u}) {
        const auto r = makeColourRamp(base);
        CHECK(r[8] == rgbToRgba(base));
        for (int k = 1; k < 16; ++k) CHECK(Lstar(r[std::size_t(k)]) >= Lstar(r[std::size_t(k - 1)]) - 0.5);
        CHECK(Lstar(r[0]) < Lstar(r[8]) && Lstar(r[15]) > Lstar(r[8]));
    }
    // The distance rule: blue and sky blue are both fine, near-identical reds are not.
    const std::uint32_t blue = 0x2850D0, sky = 0x6EC0F0, red = 0xD03030, red2 = 0xD43634, crimson = 0xDC1C3C;
    std::printf("  dE2000: blue/sky blue %.1f, red/near-red %.1f, red/crimson %.1f, Atreides/Ordos presets %.1f, green/lime %.1f\n", colourDistance(blue, sky),
                colourDistance(red, red2), colourDistance(red, crimson), colourDistance(presetRgb(0), presetRgb(2)), colourDistance(0x30A040, 0x80E040));
    CHECK(colourDistance(blue, sky) > 20);
    CHECK(colourDistance(red, red2) < 4);
    const std::uint32_t others[] = {blue, red};
    CHECK(checkCustomColour(sky, others).ok());
    CHECK(checkCustomColour(0x2C54D4, others).problem == ColourProblem::TooClose);
    const ColourVerdict nr = checkCustomColour(red2, others);
    CHECK(nr.problem == ColourProblem::TooClose && nr.closeTo == 1);
    CHECK(nr.suggestion != 0 && checkCustomColour(nr.suggestion, others).ok());
    CHECK(colourDistance(red, crimson) < kMinColourDistance + 3);  // (crimson is the borderline case, noted in the docs)
    CHECK(checkCustomColour(0x050505, {}).problem == ColourProblem::TooDark);
    CHECK(checkCustomColour(0xF8F8F8, {}).problem == ColourProblem::TooPale);
    CHECK(checkCustomColour(0x808080, {}).problem == ColourProblem::TooGrey);
    const ColourVerdict dark = checkCustomColour(0x040410, {});
    CHECK(dark.suggestion != 0 && checkCustomColour(dark.suggestion, {}).ok());
    // HSV round trip.
    float h = 0, s = 0, v = 0;
    rgbToHsv(0x2850D0, h, s, v);
    CHECK(hsvToRgb(h, s, v) == 0x2850D0u);
    // The original ramps: the presets are shade 8 of COLOURS.BIN, and the generated ramp of each base lies close.
    if (!std::filesystem::exists(data + "/bin/COLOURS.BIN")) return;
    const HouseColours cols = loadColours(data + "/bin/COLOURS.BIN");
    double worst = 0;
    for (int hse = 0; hse < 8; ++hse) {
        CHECK(presetRgb(hse) == rgbaToRgb(cols[std::size_t(hse)][8]));
        if (hse == 4 || hse == 7) continue;  // the grey and the worm's brown-grey are not chromatic ramps
        const auto g = makeColourRamp(presetRgb(hse));
        double sum = 0;
        for (int k = 0; k < 16; ++k) sum += colourDistance(rgbaToRgb(g[std::size_t(k)]), rgbaToRgb(cols[std::size_t(hse)][std::size_t(k)]));
        std::printf("  ramp %d: mean dE2000 vs the original %.2f\n", hse, sum / 16);
        worst = std::max(worst, sum / 16);
    }
    CHECK(worst < 8.0);
}

static void testLargeMapDiscovery() {
    using namespace d2k::formats;
    namespace fs = std::filesystem;
    const auto path = fs::temp_directory_path() / uniqueName("d2k_overview");
    MapFile m;
    m.width = 1024;
    m.height = 513;
    m.cells.resize(std::size_t(m.width) * m.height);
    for (int i = 0; i < 9; ++i) m.cells[m.cells.size() - 1 - i * 8192].special = 0x17;
    auto bytes = writeMap(m);
    auto write = [&]() {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    };
    write();
    CHECK(mapStartPositions(path.string()) == 8);  // flags beyond the old 512^2 scanner
    bytes.resize(bytes.size() - 1);
    write();
    CHECK(mapStartPositions(path.string()) == 0);  // even a truncated map with eight flags
    bytes = {1, 4, 17, 0};
    write();
    const auto info = inspectMap(path.string(), false);
    CHECK(info.width == 1025 && info.height == 17 && !info.complete);
    CHECK(mapStartPositions(path.string()) == 0);
    fs::remove(path);
}

int main() {
    using namespace d2k::formats;

    // Synthetic: RGB555 conversion expands 5-bit channels to full range.
    CHECK(rgb555ToRgba(0x7FFF) == 0xFFFFFFFFu);
    CHECK(rgb555ToRgba(0x7C00) == 0xFF0000FFu);  // pure red -> R byte 0xFF
    testLargeMapDiscovery();
    testDirIterationNeverThrows();
    testCommunitySynthetic();
    testBuiltinMissionsSynthetic();
    testLocalizedIniSynthetic();
    testCampaignFolders();
    testPlacementHelp();
    testSharedOptionsHelp();
    testUkrainian();
    testChinese();
    testSkirmishCredits();
    testDutch();
    testPolish();
    testLanguageSynthetic();
    testRussianRepack();
    testStockLanguageCd();
    testPs1SpeechSynthetic();

    testNsisSynthetic();
    testBlast();
    testIs3Synthetic();
    testIso9660Synthetic();
    testCdImage(D2K_GAME_DATA_DIR);
    testFormat80();
    testSha256();
    testUtf8Bom();
    testUiLanguageScope();
    testLargeMapTexts();
    testArtPackManifest();
    testSetupGuide();
    testReleaseInfo();
    testZipReader();
    testFileList();
    testTarReader();
    testFsSafe();
    testColourRamp(D2K_GAME_DATA_DIR);

    const std::string data = D2K_GAME_DATA_DIR;
    if (!std::filesystem::exists(data + "/BLOXBASE.R16")) {
        std::puts("game data not found, skipping data tests");
        return failures ? 1 : 0;
    }

    auto blox = loadR16(data + "/BLOXBASE.R16");
    CHECK(blox.frames.size() == 800);
    CHECK(blox.frames[0].width == 32 && blox.frames[0].height == 32 && blox.frames[0].bpp == 16);

    auto sprites = loadR16(data + "/DATA.R16");
    CHECK(sprites.frames.size() == 6555);  // incl. 1450 empty entries
    CHECK(!sprites.palettes.empty());

    auto map = loadMap(data + "/maps/2PLAY1.MAP");
    CHECK(map.width == 64 && map.height == 64);
    for (const auto& c : map.cells) CHECK(c.tile < 800);

    // Skirmish maps take their tileset from _SPAWN.MIS; campaign missions have their own.
    auto spawn = loadMis(findFileNoCase(data + "/maps", "_SPAWN.MIS"));
    CHECK(spawn.tileset == "Bloxbgbs" && spawn.tileAttributes == "tileatr3");
    auto h5 = loadMis(findFileNoCase(data + "/maps", "_H5V1.MIS"));
    CHECK(h5.tileset == "BLOXICE");

    // Templates.bin: art tables must account for exactly every DATA.R16 frame.
    auto t = loadTemplates(data + "/bin/Templates.bin");
    const auto& b = t.bin;
    CHECK(b.unitCount == 30 && b.buildingCount == 62);
    CHECK(std::string(b.unitNames[0]) == "LIGHT INF");
    CHECK(std::string(b.buildingNames[0]) == "ATREIDES CONSTRUCTION YARD");
    CHECK(t.buildingAnimationFirstFrame[b.buildingCount - 1] + b.buildingAnimationFrames[b.buildingCount - 1] ==
          static_cast<int>(sprites.frames.size()));

    auto td = loadTileData(data + "/bin/TILEDATA.BIN");
    auto colours = loadColours(data + "/bin/COLOURS.BIN");
    CHECK((colours[0][15] >> 24) == 0xFF);
    (void)td;

    auto armour = loadArmour(data + "/bin/ARMOUR.BIN");
    CHECK(armour.warheadCount == 14 && armour.armourNames[5] == "HEAVY");
    auto speed = loadSpeed(data + "/bin/SPEED.BIN");
    CHECK(speed.speedTypeNames[0] == "Infantry" && speed.values[2][2] > 0.49f && speed.values[2][2] < 0.51f);

    auto ui = loadR16(data + "/UI_ENG.R16", R16Layout::Ui);
    CHECK(ui.frames.size() == 55);
    CHECK(fixUiArt(ui) == 0);  // the English banners are spelled right: nothing to fix
    if (const auto es = findFileNoCase(data, "ui_SPA.r16"); !es.empty()) {  // GitHub #74: "COMPLIDA" -> "CUMPLIDA"
        auto spa = loadR16(es, R16Layout::Ui);
        const auto before = spa.frames[49].pixels;
        CHECK(fixUiArt(spa) == 1);
        const auto& f = spa.frames[49];
        CHECK(f.pixels != before);
        // The O's top arc is gone (open U), its left stroke runs up to the cap row, the rest of the frame is untouched.
        CHECK(f.pixels[std::size_t(24 * f.width + 17)] == 0 && f.pixels[std::size_t(26 * f.width + 13)] != 0);
        int changed = 0, outside = 0;
        for (std::size_t i = 0; i < before.size(); ++i)
            if (before[i] != f.pixels[i]) {
                ++changed;
                const int x = int(i) % f.width, y = int(i) / f.width;
                if (x < 12 || x > 23 || y < 24 || y > 27) ++outside;
            }
        CHECK(changed > 10 && outside == 0);
        CHECK(fixUiArt(spa) == 0);  // applied once: the corrected frame no longer matches
    }

    auto font = loadFont(data + "/FONT.FNT", data + "/bin/FONT.BIN");
    CHECK(font.height == 14 && font.firstChar == 33 && font.glyphFor('A') != nullptr);
    CHECK(font.glyphFor(' ') == nullptr);
    {  // the game's Latin fonts get our Cyrillic glyphs (Graphics: Original with CP1251 text, no Fargus folder)
        auto ru = font;
        addOwnCyrillic(ru, false);
        CHECK(ru.glyphFor('A') == &ru.glyphs[std::size_t('A' - ru.firstChar)] && ru.textWidth("\xCF\xF0\xE8") > 10);
        CHECK(ru.glyphFor(0xC0) != ru.glyphFor(0xC1) && ru.glyphFor(0xB3) && ru.glyphFor(0xB3) != ru.glyphFor('i'));
    }

    auto rs = SoundArchive::load(data + "/GAMESFX/SOUND.RS");
    CHECK(rs.size() == 57);
    auto samples = loadUib(data + "/UI_DATA/samples.uib");
    CHECK(samples.entries.size() == 327 && samples.entries[1].first == "S_BAZOOKA");
    auto bazooka = rs.clip(samples.entries[1].second + ".wav");  // sample id 1 = S_BAZOOKA
    CHECK(bazooka.sampleRate > 0 && bazooka.samples.size() > 1000);

    auto clip = loadAud(data + "/GAMESFX/A_ESEL1.AUD");
    CHECK(clip.sampleRate == 22050 && clip.samples.size() > 20000);

    // Front-end page scripts (re/notes/campaign-flow.md).
    auto score1 = loadUil(data + "/UI_DATA/score_1.uil");
    const UilWidget* ourUnits = score1.find("ourUnitCasualty");
    CHECK(ourUnits && ourUnits->kind == "TEXTBOX" && ourUnits->suffix == "_L" && ourUnits->x == 375 && ourUnits->y == 40);
    CHECK(ourUnits && ourUnits->field(3) == "Red" && ourUnits->commands().size() == 1);
    const UilWidget* cont = score1.find("continue");
    CHECK(cont && cont->kind == "BUTTON" && cont->field(7) == "rBut4_up" && cont->commands().front() == "BackMenu");
    CHECK(score1.widgets.front().kind == "BACKGROUND" && score1.widgets.front().name == "scoreui");
    auto globe = loadUil(data + "/UI_DATA/Globe.uil");
    CHECK(globe.widgets.size() == 7);  // BACKGROUND, title, 5 buttons (the orphan GROUPBOX body is skipped)
    CHECK(globe.find("next") && globe.find("next")->commands().front() == "NextMission");
    auto menus = parseMenus(readFile(data + "/UI_DATA/menus.uib"));
    CHECK(menus["GLOBE"] == "Globe" && menus["SCORE_SINGLE"] == "score_1" && menus["MVE_ATREIDES1"] == "AMis1");
    auto uiColours = parseUiColours(readFile(data + "/UI_DATA/colours.uib"));
    CHECK(uiColours.size() == 51 && uiColours["JHighLightText"] == 0xcfa76fu && uiColours["White"] == 0xffffffu);

    testNsisInstaller(data);
    testVqaMovie(data);
    testPs1Movie(data);
    testPs1Speech(data);
    testPs1Models(data);

    testCommunityData(data);
    testLanguageData(data);
    testMissionCompiler(data);

    std::printf("%s\n", failures ? "FAILED" : "all format tests passed");
    return failures ? 1 : 0;
}
