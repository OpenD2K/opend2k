#include "render3d/gpu_probe.hpp"

#include "render3d/shader_blobs.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace d2k::render3d {

namespace {

std::string trimmed(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, sep)) out.push_back(trimmed(part));
    return out;
}

// "@" = the built-in source holding the entry, else a file next to the spec.
bool loadSource(const std::string& src, const std::string& entry, const std::filesystem::path& dir, std::string& out) {
    if (src == "@") {
        const char* s = builtinMslFor(entry.c_str());
        if (!s) return false;
        out = s;
        return true;
    }
    std::ifstream f(dir / src, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

SDL_GPUShader* makeShader(SDL_GPUDevice* dev, const std::string& code, const std::string& entry, SDL_GPUShaderStage stage,
                          const std::string& res) {
    const std::vector<std::string> r = split(res, ',');
    SDL_GPUShaderCreateInfo ci{};
    ci.code = reinterpret_cast<const Uint8*>(code.c_str());
    ci.code_size = code.size();
    ci.entrypoint = entry.c_str();
    ci.format = SDL_GPU_SHADERFORMAT_MSL;
    ci.stage = stage;
    ci.num_samplers = r.size() > 0 ? Uint32(std::stoi(r[0])) : 0;
    ci.num_uniform_buffers = r.size() > 1 ? Uint32(std::stoi(r[1])) : 0;
    ci.num_storage_buffers = r.size() > 2 ? Uint32(std::stoi(r[2])) : 0;
    return SDL_CreateGPUShader(dev, &ci);
}

}  // namespace

int runGpuProbe(SDL_GPUDevice* dev, const std::string& specPath) {
    std::ifstream f(specPath);
    if (!f || !dev) {
        SDL_Log("GPU probe: cannot read %s (or no GPU device)", specPath.c_str());
        return -1;
    }
    if (!(SDL_GetGPUShaderFormats(dev) & SDL_GPU_SHADERFORMAT_MSL)) {
        SDL_Log("GPU probe: the device takes no MSL (driver %s)", SDL_GetGPUDeviceDriver(dev));
        return -1;
    }
    const std::filesystem::path dir = std::filesystem::path(specPath).parent_path();
    int failed = 0, total = 0;
    std::string line;
    while (std::getline(f, line)) {
        line = trimmed(line);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> v = split(line, '|');
        if (v.size() < 7) {
            SDL_Log("GPU probe: bad line: %s", line.c_str());
            continue;
        }
        ++total;
        const std::string& name = v[0];
        const auto field = [&](std::size_t i, const char* def) { return i < v.size() && !v[i].empty() ? v[i] : std::string(def); };
        const bool blend = field(7, "1") == "1";
        const int msaa = std::stoi(field(8, "1"));
        const bool stencil = field(9, "0") == "1";
        const std::string layout = field(10, "model");
        const bool half = field(11, "8") == "16f";
        std::string vsCode, fsCode;
        if (!loadSource(v[1], v[2], dir, vsCode) || !loadSource(v[4], v[5], dir, fsCode)) {
            SDL_Log("GPU probe: %s: SOURCE MISSING", name.c_str());
            ++failed;
            continue;
        }
        const Uint64 t0 = SDL_GetTicksNS();
        SDL_GPUShader* vs = makeShader(dev, vsCode, v[2], SDL_GPU_SHADERSTAGE_VERTEX, v[3]);
        if (!vs) SDL_Log("GPU probe: %s: VS FAILED: %s", name.c_str(), SDL_GetError());
        SDL_GPUShader* fs = makeShader(dev, fsCode, v[5], SDL_GPU_SHADERSTAGE_FRAGMENT, v[6]);
        if (!fs) SDL_Log("GPU probe: %s: FS FAILED: %s", name.c_str(), SDL_GetError());
        const Uint64 t1 = SDL_GetTicksNS();
        SDL_GPUGraphicsPipeline* p = nullptr;
        if (vs && fs) {
            // The model pass's vertex layout (render3d/models.cpp VertexLayout).
            SDL_GPUVertexBufferDescription vbd{0, 100, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
            SDL_GPUVertexAttribute at[10] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
                                            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12},
                                            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 24},
                                            {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32},
                                            {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 48},
                                            {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 64},
                                            {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 72},
                                            {7, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 76},
                                            {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 80},
                                            {9, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 96}};
            SDL_GPUColorTargetDescription ctd{};
            ctd.format = half ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            if (blend) {
                ctd.blend_state.enable_blend = true;
                ctd.blend_state.color_blend_op = ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
                ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
                ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
                ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            } else {
                ctd.blend_state.enable_color_write_mask = true;
                ctd.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
            }
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            if (layout == "model") pi.vertex_input_state = {&vbd, 1, at, 10};
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.rasterizer_state.enable_depth_clip = true;
            pi.multisample_state.sample_count =
                msaa >= 4 ? SDL_GPU_SAMPLECOUNT_4 : msaa >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
            pi.depth_stencil_state.enable_depth_test = true;
            pi.depth_stencil_state.enable_depth_write = true;
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            if (stencil) {
                SDL_GPUStencilOpState st{};
                st.fail_op = st.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
                st.pass_op = SDL_GPU_STENCILOP_REPLACE;
                st.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
                pi.depth_stencil_state.enable_stencil_test = true;
                pi.depth_stencil_state.front_stencil_state = pi.depth_stencil_state.back_stencil_state = st;
                pi.depth_stencil_state.compare_mask = pi.depth_stencil_state.write_mask = 0xFF;
            }
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
            pi.target_info.has_depth_stencil_target = true;
            p = SDL_CreateGPUGraphicsPipeline(dev, &pi);
        }
        const Uint64 t2 = SDL_GetTicksNS();
        if (p) {
            SDL_Log("GPU probe: %s: OK (shaders %.0f ms, pipeline %.0f ms)", name.c_str(), double(t1 - t0) / 1e6, double(t2 - t1) / 1e6);
            SDL_ReleaseGPUGraphicsPipeline(dev, p);
        } else {
            ++failed;
            if (vs && fs) SDL_Log("GPU probe: %s: PIPELINE FAILED after %.0f ms: %s", name.c_str(), double(t2 - t1) / 1e6, SDL_GetError());
        }
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
    }
    SDL_Log("GPU probe: done, %d of %d failed", failed, total);
    return failed;
}

void dumpBuiltinMsl(const std::string& dir) {
    std::filesystem::create_directories(dir);
    for (const char* e : {"model_vs", "model_fs", "model_pbr_fs", "terrain_vs", "terrain_fs", "terrain2_fs", "terrain3_fs", "rock_vs",
                          "rock_fs", "sprite_fs", "depth_fs", "clutter_fs", "ssao_fs", "fx_fs", "fxc_fs", "haze3d_fs", "haze3dvol_fs",
                          "haze3dpuff_fs", "tonemap_fs"}) {
        const char* s = builtinMslFor(e);
        if (!s) continue;
        std::ofstream(std::filesystem::path(dir) / (std::string(e) + ".metal"), std::ios::binary) << s;
    }
    SDL_Log("GPU probe: built-in MSL written to %s", dir.c_str());
}

}  // namespace d2k::render3d
