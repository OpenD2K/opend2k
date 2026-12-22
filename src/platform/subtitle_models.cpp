#include "platform/subtitle_models.hpp"

#include "formats/sha256.hpp"
#include "platform/http_client.hpp"
#include "platform/safe_fs.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <cstdlib>
#include <fstream>
#include <memory>

namespace d2k::platform::captions {
namespace fs = std::filesystem;
namespace {
struct Model {
    const char* file;
    const char* path;
    std::uint64_t size;
    const char* digest;
};
constexpr Model kModels[]{{kVoice, "ggml-org/whisper-vad/resolve/9ffd54a1e1ee413ddf265af9913beaf518d1639b/", 885098,
                           "2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987"},
                          {kSpeech, "ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/", 487601967,
                           "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"},
                          {kTranslation, "unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/",
                           2497281120ULL, "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"}};
std::span<const Model> requested(bool translation) {
    return {kModels, translation ? 3u : 2u};
}

fs::path configured(const char* setting) {
    if (auto* p = std::getenv(setting); p && *p) {
        auto path = safefs::u8(p);
        if (path.is_absolute()) return path;
    }
    return {};
}
fs::path program(const char* overridePath, std::string name) {
    if (auto path = configured(overridePath); !path.empty()) return safefs::isFile(path) ? path : fs::path{};
    // Only installed tools or an explicit absolute path supplied by the
    // player. Never run a file from a mod, movie or current directory.
    std::vector<fs::path> roots;
    if (auto* app = SDL_GetBasePath(); app && *app) roots.push_back(safefs::u8(app));
#ifdef _WIN32
    name += ".exe";
#else
    roots.insert(roots.end(), {"/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"});
#endif
    for (const auto& root : roots)
        if (root.is_absolute() && safefs::isFile(root / name)) return root / name;
    return {};
}
bool rightSize(const fs::path& path, const Model& model) {
    std::uintmax_t n = 0;
    return safefs::isFile(path) && safefs::fileSize(path, n) && n == model.size;
}
Problem check(const fs::path& path, const Model& model, const std::atomic<bool>& cancel) {
    if (!rightSize(path, model)) return Problem::Verify;
    std::ifstream in(path, std::ios::binary);
    if (!in) return Problem::Folder;
    formats::Sha256 sha;
    std::vector<char> buf(256 * 1024);
    while (in && !cancel) {
        in.read(buf.data(), std::streamsize(buf.size()));
        if (in.gcount() > 0) sha.update(buf.data(), std::size_t(in.gcount()));
    }
    if (cancel || !in.eof() || sha.finishHex() != model.digest) return Problem::Verify;
    return Problem::None;
}

Problem install(const fs::path& path, const Model& model, const std::atomic<bool>& cancel,
                const std::function<void(std::uint64_t)>& progress) {
    if (!http::available()) return Problem::Offline;
    auto part = path;
    part += "." + std::to_string(SDL_GetTicksNS()) + ".part";
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code e;
            fs::remove(path, e);
        }
    } cleanup{part};
    std::ofstream out(part, std::ios::binary);
    if (!out) return Problem::Folder;
    std::uint64_t bytes = 0;
    bool full = false;
    http::Callbacks cb;
    cb.onStart = [&](int code, bool partial, std::int64_t n) {
        return !cancel && code == 200 && !partial && (n < 0 || std::uint64_t(n) == model.size);
    };
    cb.onData = [&](const void* block, std::size_t n) {
        if (cancel || n > model.size - bytes) return false;
        if (!out.write(static_cast<const char*>(block), std::streamsize(n))) {
            full = true;
            return false;
        }
        bytes += n;
        progress(bytes);
        return true;
    };
    http::Request req;
    req.url = std::string("https://huggingface.co/") + model.path + model.file;
    const auto response = http::get(req, cb, cancel);
    out.close();
    if (full || !out) return Problem::Space;
    if (!response.ok || response.status != 200 || bytes != model.size || cancel) return Problem::Offline;
    // Read back and verify the bytes on disk before the file can be used.
    if (auto error = check(part, model, cancel); error != Problem::None) return error;
    if (cancel) return Problem::Offline;
    if (safefs::exists(path)) return check(path, model, cancel);
    std::error_code ec;
    fs::rename(part, path, ec);
    return ec ? Problem::Folder : Problem::None;
}
} // namespace

Tools tools(const fs::path& folder) {
    Tools result;
    result.models = configured("D2K_SUBTITLE_MODEL_DIR");
    if (result.models.empty() && !folder.empty()) result.models = folder / "models";
    result.whisper = program("D2K_WHISPER_CLI", "whisper-cli");
    result.llama = program("D2K_LLAMA_COMPLETION", "llama-completion");
    return result;
}
std::uint64_t neededBytes(const Tools& tools, bool translation) {
    std::uint64_t n = 0;
    for (const Model& m : requested(translation))
        if (tools.models.empty() || !rightSize(tools.models / m.file, m)) n += m.size;
    return n;
}
Problem verifyModels(const fs::path& dir, bool translation, bool fetch, const std::atomic<bool>& cancel, const Transfer& progress) {
    if (dir.empty()) return Problem::Models;
    const auto list = requested(translation);
    std::uint64_t expected = 0, done = 0;
    for (const auto& m : list) {
        const auto dest = dir / m.file;
        if (!safefs::exists(dest))
            expected += m.size;
        else if (!rightSize(dest, m))
            return Problem::Verify;
    }
    if (expected && !fetch) return Problem::Models;
    if (expected) {
        if (!safefs::ensureDir(dir)) return Problem::Folder;
        std::error_code error;
        const auto free = fs::space(dir, error);
        if (!error && free.available < expected + 128 * 1024 * 1024) return Problem::Space;
    }
    for (const auto& m : list) {
        if (cancel) return Problem::Offline;
        const auto path = dir / m.file;
        if (safefs::exists(path)) {
            progress(Phase::Checking, done, expected);
            if (auto err = check(path, m, cancel); err != Problem::None) return err;
        } else {
            if (!fetch) return Problem::Models;
            progress(Phase::Fetching, done, expected);
            auto received = [&](std::uint64_t n) { progress(Phase::Fetching, done + n, expected); };
            if (auto err = install(path, m, cancel, received); err != Problem::None) return err;
            done += m.size;
        }
    }
    return Problem::None;
}
} // namespace d2k::platform::captions
