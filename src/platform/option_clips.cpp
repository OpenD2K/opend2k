#include "platform/option_clips.hpp"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <sstream>
#include <vector>

// stb_image's JPEG decoder (public domain / MIT, third_party/stb): a private copy, like formats/zip_reader.cpp.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_FAILURE_STRINGS
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../../third_party/stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace d2k::platform {

namespace fs = std::filesystem;

namespace {

struct Clip {
    SDL_Texture* texture = nullptr;  // null: missing
    OptionClips::Meta meta;
    Uint64 lastUse = 0;  // SDL_GetTicksNS of the last frame() (the least recently used sheet is freed first)
};

// Sheets kept as textures at once: a clip sheet is up to ~4000 x 4000 pixels (16 MB+ of texture), so only the few
// last hovered stay loaded; an older one is freed and loads again when hovered.
constexpr int kMaxLoaded = 3;

std::map<std::string, Clip> gClips;
SDL_Renderer* gRenderer = nullptr;
std::string gDirectory;

std::string readFile(const std::string& path) {
    std::size_t n = 0;
    void* p = SDL_LoadFile(path.c_str(), &n);  // SDL_IOFromFile: also an Android APK asset
    if (!p) return {};
    std::string s(static_cast<const char*>(p), n);
    SDL_free(p);
    return s;
}

// The places a clip may be, tried in order: the override, next to the program (up to 6 folders up: a build tree or
// a bundle's Resources), the working directory, the APK's assets.
std::vector<std::string> searchDirs() {
    std::vector<std::string> d;
    if (!gDirectory.empty()) d.push_back(gDirectory);
    if (const char* env = std::getenv("D2K_OPTION_CLIPS"); env && *env) d.emplace_back(env);
    std::error_code ec;
    if (const char* base = SDL_GetBasePath()) {
        fs::path p = fs::path(base).lexically_normal();
        if (p.filename().empty()) p = p.parent_path();
        for (int up = 0; up < 6 && !p.empty(); ++up) {
            if (fs::is_directory(p / "assets" / "option-clips", ec)) d.push_back((p / "assets" / "option-clips").string());
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    if (const fs::path c = fs::current_path(ec) / "assets" / "option-clips"; fs::is_directory(c, ec)) d.push_back(c.string());
#ifdef SDL_PLATFORM_ANDROID
    d.emplace_back("option-clips");
#endif
    return d;
}

Clip load(SDL_Renderer* renderer, const std::string& key) {
    Clip c;
    if (key.empty() || key.find_first_of("/\\.") != std::string::npos) return c;
    for (const std::string& dir : searchDirs()) {
        const std::string side = readFile(dir + "/" + key + ".txt");
        if (side.empty()) continue;
        if (!OptionClips::parseMeta(side, c.meta)) {
            SDL_Log("Option clip %s: bad sidecar", key.c_str());
            return Clip{};
        }
        const std::string jpg = readFile(dir + "/" + key + ".jpg");
        int w = 0, h = 0, n = 0;
        stbi_uc* px = jpg.empty() || jpg.size() > INT_MAX
                          ? nullptr
                          : stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(jpg.data()), int(jpg.size()), &w, &h, &n, 4);
        if (!px) {
            SDL_Log("Option clip %s: the sheet cannot be read", key.c_str());
            return Clip{};
        }
        const int rows = (c.meta.frames + c.meta.cols - 1) / c.meta.cols;
        if (w < c.meta.cols * c.meta.w || h < rows * c.meta.h) {
            SDL_Log("Option clip %s: the sheet (%d x %d) is smaller than the sidecar says", key.c_str(), w, h);
            stbi_image_free(px);
            return Clip{};
        }
        if (SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h)) {
            SDL_UpdateTexture(t, nullptr, px, w * 4);
            SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            c.texture = t;
        }
        stbi_image_free(px);
        return c;
    }
    return c;
}

}  // namespace

bool OptionClips::parseMeta(const std::string& text, Meta& m) {
    Meta r;
    std::istringstream in(text);
    std::string tok;
    while (in >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq);
        const int v = std::atoi(tok.c_str() + eq + 1);
        if (k == "frames") r.frames = v;
        else if (k == "cols") r.cols = v;
        else if (k == "w") r.w = v;
        else if (k == "h") r.h = v;
        else if (k == "fps") r.fps = v;
    }
    if (r.frames < 1 || r.frames > 400 || r.cols < 1 || r.w < 8 || r.h < 8 || r.w > 2048 || r.h > 2048 || r.fps < 1 || r.fps > 60) return false;
    r.cols = std::min(r.cols, r.frames);
    m = r;
    return true;
}

OptionClipFrame OptionClips::frame(SDL_Renderer* renderer, const std::string& key, Uint64 nowNs) {
    if (!renderer || key.empty()) return {};
    if (renderer != gRenderer) {
        release();
        gRenderer = renderer;
    }
    auto it = gClips.find(key);
    if (it == gClips.end()) {
        int loaded = 0;
        for (const auto& [k, c] : gClips) loaded += c.texture != nullptr;
        while (loaded >= kMaxLoaded) {  // free the least recently used sheet (its entry goes: a later hover reloads it)
            auto oldest = gClips.end();
            for (auto i = gClips.begin(); i != gClips.end(); ++i)
                if (i->second.texture && (oldest == gClips.end() || i->second.lastUse < oldest->second.lastUse)) oldest = i;
            if (oldest == gClips.end()) break;
            SDL_DestroyTexture(oldest->second.texture);
            gClips.erase(oldest);
            --loaded;
        }
        it = gClips.emplace(key, load(renderer, key)).first;
    }
    Clip& c = it->second;
    c.lastUse = nowNs;
    if (!c.texture) return {};
    const Uint64 step = Uint64(double(nowNs) * double(c.meta.fps) / 1e9);
    const int f = int(step % Uint64(c.meta.frames));
    OptionClipFrame out;
    out.texture = c.texture;
    out.src = SDL_FRect{float((f % c.meta.cols) * c.meta.w), float((f / c.meta.cols) * c.meta.h), float(c.meta.w), float(c.meta.h)};
    out.aspect = float(c.meta.w) / float(c.meta.h);
    out.width = float(c.meta.w);
    return out;
}

void OptionClips::release() {
    for (auto& [k, c] : gClips)
        if (c.texture) SDL_DestroyTexture(c.texture);
    gClips.clear();
    gRenderer = nullptr;
}

void OptionClips::setDirectory(const std::string& dir) {
    gDirectory = dir;
    release();
}

}  // namespace d2k::platform
