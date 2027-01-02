#include "render3d/shader_blobs.hpp"

#include "render3d/cinematic_msl.hpp"
#include "render3d/clutter_msl.hpp"
#include "render3d/haze_msl.hpp"
#include "render3d/model_pbr_msl.hpp"
#include "render3d/models_msl.hpp"
#include "render3d/shaders_msl.hpp"
#include "render3d/ssao_msl.hpp"
#include "render3d/terrain_v2_msl.hpp"
#include "render3d/terrain_v3_msl.hpp"

#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <mutex>
#include <string>
#include <unordered_map>

namespace d2k::render3d {

namespace spirv {
#include "render3d/shaders_spirv.inc"
}
#if defined(D2K_HAVE_DXIL)
namespace dxil {
#include "shaders_dxil.inc"  // generated (cmake/CompileShadersDXIL.cmake)
}
#endif

namespace {

struct Blob {
    const unsigned char* code;
    std::size_t size;
};

struct Entry {
    const char* name;  // entry point (the same in every format)
    SDL_GPUShaderStage stage;
    const char* msl;   // MSL source holding it
    Blob spirv;
#if defined(D2K_HAVE_DXIL)
    Blob dxil;
#endif
};

#if defined(D2K_HAVE_DXIL)
#define D2K_SHADER(id, stage, msl)                                                                     \
    Entry { #id, stage, msl, {spirv::kSpirv_##id, sizeof spirv::kSpirv_##id}, {dxil::kDxil_##id, sizeof dxil::kDxil_##id} }
#else
#define D2K_SHADER(id, stage, msl) Entry { #id, stage, msl, {spirv::kSpirv_##id, sizeof spirv::kSpirv_##id} }
#endif

// terrain3_fs = everything of the designed terrain's source before its fragment function (the
// shared structs, noise, anti-tiled sampling, shadows) + the faithful body.
const char* terrain3Msl() {
    static const std::string src = [] {
        const char* head = msl::kTerrain2;
        const char* cut = std::strstr(head, msl::kTerrain2Main);
        return std::string(head, cut ? std::size_t(cut - head) : std::strlen(head)) + msl::kTerrain3Body + msl::kTerrain3Main;
    }();
    return src.c_str();
}

// Its two halves (render3d/ground_cache.*): the same source with one of them switched on.
const char* groundMsl(bool lit) {
    static const std::string src[2] = {std::string("#define GROUND_BAKE 1\n") + terrain3Msl(), std::string("#define GROUND_LIT 1\n") + terrain3Msl()};
    return src[lit ? 1 : 0].c_str();
}

// model_pbr_fs = the model pass's source (structs, helpers, light block) + the PBR fragment function.
const char* modelPbrMsl() {
    static const std::string src = std::string(msl::kModel) + msl::kModelPbr;
    return src.c_str();
}
// The two model shaders that cannot discard pixels.
const char* modelSolidMsl(bool pbr) {
    static const std::string src[2] = {std::string("#define MODEL_SOLID 1\n") + msl::kModel, std::string("#define MODEL_SOLID 1\n") + modelPbrMsl()};
    return src[pbr ? 1 : 0].c_str();
}

// haze2d_fs / haze3d_fs = the shared storm look (uniforms, noise, hazePattern, the edge's hazeFront / hazeOver) + the
// entry's own part.
const char* haze2dMsl() {
    static const std::string src = std::string(msl::kHazeCommon) + msl::kHaze2d;
    return src.c_str();
}
const char* haze3dMsl() {
    static const std::string src = std::string(msl::kHazeCommon) + msl::kHaze3d;
    return src.c_str();
}

// haze3dmap_fs / haze3dvol_fs / haze3dcomp_fs = the same + the 3D pass's helpers + the volumetric storm.
const char* haze3dVolMsl() {
    static const std::string src = std::string(msl::kHazeCommon) + msl::kHaze3d + msl::kHaze3dVol;
    return src.c_str();
}

// haze3dpuff_vs / _fs / haze3dpuffc_fs = the shared look + the 3D pass's helpers + the sand smoke.
const char* haze3dPuffMsl() {
    static const std::string src = std::string(msl::kHazeCommon) + msl::kHaze3d + msl::kHaze3dPuff;
    return src.c_str();
}

const Entry& entryFor(ShaderId id) {
    static const Entry kEntries[] = {
        D2K_SHADER(terrain_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kTerrain),
        D2K_SHADER(terrain_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTerrain),
        D2K_SHADER(sprite_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kSprite),
        D2K_SHADER(sprite_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kSprite),
        D2K_SHADER(model_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kModel),
        D2K_SHADER(model_shadow_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kModel),
        D2K_SHADER(model_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kModel),
        D2K_SHADER(shadow_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kModel),
        D2K_SHADER(terrain2_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTerrain2),
        D2K_SHADER(rock_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kRock),
        D2K_SHADER(rock_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kRock),
        D2K_SHADER(depth_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kDepth),
        D2K_SHADER(terrain3_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, terrain3Msl()),
        D2K_SHADER(tonemap_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTonemap),
        D2K_SHADER(fx_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kCinematic),
        D2K_SHADER(fx_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kCinematic),
        D2K_SHADER(fxc_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kCinematic),
        D2K_SHADER(fxc_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kCinematic),
        D2K_SHADER(model_pbr_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, modelPbrMsl()),
        D2K_SHADER(clutter_vs, SDL_GPU_SHADERSTAGE_VERTEX, msl::kClutter),
        D2K_SHADER(clutter_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kClutter),
        D2K_SHADER(ssao_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kSsao),
        D2K_SHADER(ssaoblur_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kSsao),
        D2K_SHADER(haze2d_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze2dMsl()),
        D2K_SHADER(haze3d_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dMsl()),
        D2K_SHADER(haze3dmap_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dVolMsl()),
        D2K_SHADER(haze3dvol_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dVolMsl()),
        D2K_SHADER(haze3dcomp_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dVolMsl()),
        D2K_SHADER(haze3dres_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dVolMsl()),
        D2K_SHADER(haze3dpuff_vs, SDL_GPU_SHADERSTAGE_VERTEX, haze3dPuffMsl()),
        D2K_SHADER(haze3dpuff_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dPuffMsl()),
        D2K_SHADER(haze3dpuffc_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dPuffMsl()),
        D2K_SHADER(haze3dsm_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dPuffMsl()),
        D2K_SHADER(haze3dpfz_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, haze3dPuffMsl()),
        D2K_SHADER(ground_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, groundMsl(true)),
        D2K_SHADER(groundbake_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, groundMsl(false)),
        D2K_SHADER(groundpack_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kGroundPack),
        D2K_SHADER(modelsolid_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, modelSolidMsl(false)),
        D2K_SHADER(modelpbrsolid_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, modelSolidMsl(true)),
        D2K_SHADER(silhouette_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kModel),
        D2K_SHADER(bloomdown_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTonemap),
        D2K_SHADER(sheetsmooth_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTonemap),
        D2K_SHADER(bloommix_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, msl::kTonemap),
        D2K_SHADER(haze2dslow_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, nullptr),
        D2K_SHADER(haze2dbody_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, nullptr),
        D2K_SHADER(haze2dfine_fs, SDL_GPU_SHADERSTAGE_FRAGMENT, nullptr),
    };
    return kEntries[static_cast<int>(id)];
}
#undef D2K_SHADER

// The shaders createShader made (for liteTwin): what to build again. A released shader's entry stays until its address
// is reused by a later createShader, which overwrites it (only live shaders are ever looked up).
struct Made {
    ShaderId id;
    Uint32 samplers, uniforms, storage;
    bool lite;
};
std::mutex gMadeMutex;
std::unordered_map<SDL_GPUShader*, Made> gMade;
bool gLite = [] {
    const char* e = std::getenv("D2K_MSL_LITE");
    return e && e[0] == '1';
}();

SDL_GPUShaderFormat pickFormat(SDL_GPUDevice* dev) {
    const SDL_GPUShaderFormat have = dev ? SDL_GetGPUShaderFormats(dev) & builtShaderFormats() : 0;
    for (SDL_GPUShaderFormat f : {SDL_GPU_SHADERFORMAT_MSL, SDL_GPU_SHADERFORMAT_DXIL, SDL_GPU_SHADERFORMAT_SPIRV})
        if (have & f) return f;
    return SDL_GPU_SHADERFORMAT_INVALID;
}

}  // namespace

SDL_GPUShaderFormat builtShaderFormats() {
    SDL_GPUShaderFormat f = SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_SPIRV;
#if defined(D2K_HAVE_DXIL)
    f |= SDL_GPU_SHADERFORMAT_DXIL;
#endif
    return f;
}

const char* builtinMslFor(const char* entry) {
    for (int i = 0; i <= static_cast<int>(ShaderId::Haze3dPfzFs); ++i)
        if (std::strcmp(entryFor(static_cast<ShaderId>(i)).name, entry) == 0) return entryFor(static_cast<ShaderId>(i)).msl;
    return nullptr;
}

bool deviceHasShaders(SDL_GPUDevice* dev) { return pickFormat(dev) != SDL_GPU_SHADERFORMAT_INVALID; }

bool mslLite() { return gLite; }

bool enableMslLite(const char* why) {
    if (gLite) return false;
    gLite = true;
    SDL_Log("3D: this GPU gets the lite MSL shader variants (%s)", why);
    return true;
}

namespace {

SDL_GPUShader* create(SDL_GPUDevice* dev, ShaderId id, Uint32 samplers, Uint32 uniforms, Uint32 storageBuffers, bool lite) {
    const Entry& e = entryFor(id);
    const SDL_GPUShaderFormat format = pickFormat(dev);
    std::string liteSrc;
    SDL_GPUShaderCreateInfo ci{};
    ci.entrypoint = e.name;
    ci.format = format;
    ci.stage = e.stage;
    ci.num_samplers = samplers;
    ci.num_uniform_buffers = uniforms;
    ci.num_storage_buffers = storageBuffers;
    if (format == SDL_GPU_SHADERFORMAT_MSL) {
        ci.code = reinterpret_cast<const Uint8*>(e.msl);
        ci.code_size = std::strlen(e.msl);
        lite = lite && std::strstr(e.msl, "D2K_LITE");
        if (lite) {
            liteSrc = std::string("#define D2K_LITE 1\n") + e.msl;
            ci.code = reinterpret_cast<const Uint8*>(liteSrc.c_str());
            ci.code_size = liteSrc.size();
        }
    } else if (format == SDL_GPU_SHADERFORMAT_SPIRV) {
        ci.code = e.spirv.code;
        ci.code_size = e.spirv.size;
#if defined(D2K_HAVE_DXIL)
    } else if (format == SDL_GPU_SHADERFORMAT_DXIL) {
        ci.code = e.dxil.code;
        ci.code_size = e.dxil.size;
#endif
    } else {
        SDL_Log("3D: no shader format for GPU driver %s", dev ? SDL_GetGPUDeviceDriver(dev) : "none");
        return nullptr;
    }
    SDL_GPUShader* s = SDL_CreateGPUShader(dev, &ci);
    if (!s) SDL_Log("3D: shader %s%s failed: %s", e.name, lite ? " (lite)" : "", SDL_GetError());
    if (s && format == SDL_GPU_SHADERFORMAT_MSL) {
        const std::lock_guard<std::mutex> lock(gMadeMutex);
        gMade[s] = Made{id, samplers, uniforms, storageBuffers, lite};
    }
    return s;
}

}  // namespace

SDL_GPUShader* createShader(SDL_GPUDevice* dev, ShaderId id, Uint32 samplers, Uint32 uniforms, Uint32 storageBuffers) {
    return create(dev, id, samplers, uniforms, storageBuffers, gLite);
}

SDL_GPUShader* liteTwin(SDL_GPUDevice* dev, SDL_GPUShader* shader) {
    Made m{};
    {
        const std::lock_guard<std::mutex> lock(gMadeMutex);
        const auto it = gMade.find(shader);
        if (it == gMade.end() || it->second.lite) return nullptr;
        m = it->second;
    }
    if (!std::strstr(entryFor(m.id).msl, "D2K_LITE")) return nullptr;
    return create(dev, m.id, m.samplers, m.uniforms, m.storage, true);
}

}  // namespace d2k::render3d
