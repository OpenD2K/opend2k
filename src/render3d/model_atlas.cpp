#include "render3d/model_atlas.hpp"

#include "game/world.hpp"
#include "render/frame_probe.hpp"
#include "render/lighting.hpp"
#include "render/map_renderer.hpp"
#include "render/mod_art.hpp"
#include "render/side_colour.hpp"
#include "render3d/gpu.hpp"
#include "render3d/lights.hpp"
#include "render3d/shader_blobs.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>

namespace d2k::render3d {
namespace {
constexpr auto kColour = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

SDL_GPUTexture* target(SDL_GPUDevice* dev, int w, int h, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage,
                       SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1) {
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = format;
    ci.usage = usage;
    ci.width = Uint32(w);
    ci.height = Uint32(h);
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = samples;
    return SDL_CreateGPUTexture(dev, &ci);
}
}  // namespace

ModelAtlas::ModelAtlas(SDL_Renderer* r, SDL_GPUDevice* dev, const formats::Templates& t,
                             const formats::HouseColours& colours)
    : renderer_(r), dev_(dev), models_(t, colours) {}

ModelAtlas::~ModelAtlas() {
    freeTargets();
    whole_.free(dev_);
    bench_.free(dev_);
    if (smooth_) SDL_ReleaseGPUGraphicsPipeline(dev_, smooth_);
    if (linear_) SDL_ReleaseGPUSampler(dev_, linear_);
    if (comparison_) SDL_ReleaseGPUSampler(dev_, comparison_);
    if (dummyShadow_) SDL_ReleaseGPUTexture(dev_, dummyShadow_);
}

bool ModelAtlas::initTargets(int samples) {
    const auto usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    for (auto format : {SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D16_UNORM})
        if (SDL_GPUTextureSupportsFormat(dev_, format, SDL_GPU_TEXTURETYPE_2D, usage)) {
            depthFormat_ = format;
            break;
        }
    if (depthFormat_ == SDL_GPU_TEXTUREFORMAT_INVALID ||
        !SDL_GPUTextureSupportsFormat(dev_, kColour, SDL_GPU_TEXTURETYPE_2D,
                                      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)) return false;
#if defined(__ANDROID__) || defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_TVOS)
    (void)samples;
    limit_ = 512;
#else
    for (auto quality : {SDL_GPU_SAMPLECOUNT_4, SDL_GPU_SAMPLECOUNT_2})
        if (samples >= (1 << int(quality)) && SDL_GPUTextureSupportsSampleCount(dev_, kColour, quality) &&
            SDL_GPUTextureSupportsSampleCount(dev_, depthFormat_, quality)) {
            samples_ = quality;
            break;
        }
#endif
    // model_fs binds a depth sampler even when its shadow-map branch is disabled.
    dummyShadow_ = target(dev_, 1, 1, depthFormat_, usage);
    SDL_GPUSamplerCreateInfo si{};
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    si.enable_compare = true;
    si.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    comparison_ = SDL_CreateGPUSampler(dev_, &si);
    if (!dummyShadow_ || !comparison_) return false;
    return true;
}

void ModelAtlas::freeTargets() {
    if (texture_) SDL_DestroyTexture(texture_);
    texture_ = nullptr;
    if (colour_) SDL_ReleaseGPUTexture(dev_, colour_);
    colour_ = nullptr;
    allocated_ = 0;
    cells_.clear();
}

void ModelAtlas::Targets::free(SDL_GPUDevice* dev) {
    for (auto* tex : {msaa, depth, resolved})
        if (tex) SDL_ReleaseGPUTexture(dev, tex);
    *this = {};
}

bool ModelAtlas::Targets::make(SDL_GPUDevice* dev, int h, SDL_GPUTextureFormat depthFormat, SDL_GPUSampleCount samples, bool own) {
    if (h == size) return true;
    free(dev);
    depth = target(dev, 2 * h, h, depthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, samples);
    if (samples != SDL_GPU_SAMPLECOUNT_1) msaa = target(dev, 2 * h, h, kColour, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, samples);
    if (own) resolved = target(dev, 2 * h, h, kColour, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (!depth || (samples != SDL_GPU_SAMPLECOUNT_1 && !msaa) || (own && !resolved)) {
        free(dev);
        return false;
    }
    size = h;
    return true;
}

bool ModelAtlas::allocate(int size) {
    if (size <= allocated_) return true;
    freeTargets();
    // Keep an atlas across frames and grow it in small increments as more objects enter view.
    const int h = ((size + 127) / 128) * 128, w = 2 * h;
    colour_ = target(dev_, w, h, kColour, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    if (!colour_) return false;
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, colour_);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    texture_ = SDL_CreateTextureWithProperties(renderer_, props);
    SDL_DestroyProperties(props);
    // Resolving multisampled coverage against transparent black premultiplies the edges.
    if (!texture_ || !SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
        !SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_LINEAR)) return false;
    allocated_ = h;
    return true;
}

bool ModelAtlas::smoothPipeline() {
    if (triedSmooth_) return smooth_ && linear_;
    triedSmooth_ = true;
    SDL_GPUShader* vs = createShader(dev_, ShaderId::FxcVs, 0, 0);
    SDL_GPUShader* fs = createShader(dev_, ShaderId::SheetSmoothFs, 1, 1);
    if (vs && fs) {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = kColour;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.color_target_descriptions = &ctd;
        pi.target_info.num_color_targets = 1;
        smooth_ = createPipeline(dev_, pi, "sheet tile smoothing");
        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        linear_ = SDL_CreateGPUSampler(dev_, &si);
    }
    for (SDL_GPUShader* s : {vs, fs})
        if (s) SDL_ReleaseGPUShader(dev_, s);
    return smooth_ && linear_;
}

bool ModelAtlas::keepTiles(const ModelFrame& f, const render::ModelSheet& sheet) {
    static const bool off = std::getenv("D2K_SHEET_REDRAW") != nullptr;  // check: every tile in every frame, as before
    std::uint64_t look = 0xcbf29ce484222325ull;
    const auto mix = [](std::uint64_t h, std::uint64_t x) {
        h = (h ^ x) * 0x9e3779b97f4a7c15ull;
        return h ^ h >> 32;
    };
    for (const int x : {sheet.grid, sheet.pitch, sheet.edge, f.aniso}) look = mix(look, std::uint32_t(x));
    for (const float x : {sheet.cellSpan, sheet.pivot, sheet.castHeight, sheet.castX, sheet.castY, sheet.sine, f.lamps})
        look = mix(look, std::bit_cast<std::uint32_t>(x));
    look = mix(look, models_.lookEpoch_);
    const std::size_t cells = std::size_t(sheet.grid) * std::size_t(sheet.grid);
    live_ = effectsLive();
    const bool fresh = off || look != sheetLook_ || cells_.size() != cells;
    sheetLook_ = look;
    if (fresh) cells_.assign(cells, -1);
    if (tiles_.size() < cells) tiles_.resize(cells);

    auto& draws = models_.draws_;
    for (auto& t : tiles_) t.wanted = t.stale = false, t.now.clear();
    for (std::size_t i = 0; i < draws.size(); ++i) {
        Tile& t = tiles_[std::size_t(draws[i].tile)];
        t.wanted = true;
        t.now.push_back(int(i));
    }
    const float still = kStill * sheet.cellSpan / float(sheet.pitch);
    const float soon = kSoon * sheet.cellSpan / float(sheet.pitch);
    const float* palette = models_.paletteData_.data();
    int wanted = 0, stale = 0;
    for (std::size_t at = 0; at < cells; ++at) {
        Tile& t = tiles_[at];
        if (!t.wanted) continue;
        ++wanted;
        const int side = std::max(1, draws[std::size_t(t.now.front())].tileCells);
        bool same = !(live_ && side > 1) && side == t.cells && t.now.size() == t.draws.size();
        for (int y = 0; same && y < side; ++y)
            for (int x = 0; same && x < side; ++x) same = cells_[at + std::size_t(y * sheet.grid + x)] == int(at);
        std::size_t joints = 0;
        bool stirred = false;
        float gear = 0;
        for (std::size_t k = 0; same && k < t.now.size(); ++k) {
            const auto& d = draws[std::size_t(t.now[k])];
            const float apart = models_.drawnApart(d, palette + std::ptrdiff_t(std::max(0, d.palette)) * 16, t.draws[k], t.joints.data() + joints, gear);
            same = apart <= soon;
            stirred |= std::max(apart, gear) > still;
            joints += models_.jointCount(d) * 16;
        }
        if (same && (!stirred || ++t.waited <= 1)) continue;
        t.waited = 0;
        ++stale;
        t.stale = true;
        t.cells = side;
        t.draws.clear();
        t.joints.clear();
        for (const int i : t.now) {
            const auto& d = draws[std::size_t(i)];
            t.draws.push_back(d);
            if (const auto n = std::ptrdiff_t(models_.jointCount(d)) * 16)
                t.joints.insert(t.joints.end(), palette + std::ptrdiff_t(d.palette) * 16, palette + std::ptrdiff_t(d.palette) * 16 + n);
        }
        // What of the tile the models can reach (a texel and a half more: the smoothing and the filter look around).
        const float size = sheet.cellSpan * float(side), rim = 1.f / float(sheet.pitch * side);
        const float cx = float(int(at) % sheet.grid) * sheet.cellSpan, cy = float(int(at) / sheet.grid) * sheet.cellSpan;
        for (const bool shadow : {false, true}) {
            float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
            bool known = !(live_ && side > 1);  // (sparks fly all over a workshop's)
            for (const int i : t.now) known = known && models_.sheetBounds(draws[std::size_t(i)], shadow, lo, hi);
            const auto texel = [&](float v, float from, float more) {
                return std::clamp((std::floor((v - from) / size / rim) + more) * rim, 0.f, 1.f);
            };
            t.part[shadow] = {};
            if (known) t.part[shadow] = {texel(lo[0], cx, -2), texel(lo[1], cy, -2), texel(hi[0], cx, 3), texel(hi[1], cy, 3)};
        }
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) cells_[at + std::size_t(y * sheet.grid + x)] = int(at);
    }
    if (render::FrameProbe::get().on) {
        render::FrameProbe::get().add("obj:tiles", Uint64(wanted) * 1000000);
        render::FrameProbe::get().add("obj:tilesDrawn", Uint64(stale) * 1000000);
    }
    if (fresh || stale == wanted) return false;
    all_.swap(draws);
    draws.clear();
    for (const auto& d : all_)
        if (tiles_[std::size_t(d.tile)].stale) draws.push_back(d);
    return true;
}

bool ModelAtlas::draw(const ModelFrame& f, const render::ModelSheet& sheet) {
    const int edge = sheet.edge;
    if (!allocate(edge)) return false;
    const bool keep = keepTiles(f, sheet);
    // The list goes back to what the frame holds, whatever happens below; a sheet that failed shows nothing for sure.
    struct Restore {
        ModelAtlas& a;
        bool on, done = false;
        ~Restore() {
            if (on) a.models_.draws_.swap(a.all_);
            if (!done) a.cells_.clear();
        }
    } restore{*this, keep};
    if (keep && models_.draws_.empty()) return restore.done = true;
    SDL_GPUCommandBuffer* cmd = gpuAcquire(dev_, "Enhanced models");
    if (!cmd) return false;
    if (!models_.uploadPalette(cmd)) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }
    const int drawn = drawApart(cmd, f, sheet);
    if (drawn < 0) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }
    return restore.done = submit(cmd) && drawn > 0;
}

bool ModelAtlas::submit(SDL_GPUCommandBuffer* cmd) {
    if (!gpuSync3dFence()) return gpuSubmit(cmd, "Enhanced models");
    auto* fence = gpuSubmitWithFence(cmd, "Enhanced models");
    if (!fence) return false;
    const bool ok = SDL_WaitForGPUFences(dev_, true, &fence, 1);
    SDL_ReleaseGPUFence(dev_, fence);
    return ok;
}

// The changed tiles are drawn side by side on a small target of their own (the bench), in as many rounds as it takes, and go to
// their places in the sheet from there. Why: a multisampled target is resolved as a whole, however little of it was drawn,
// which took a slow graphics chip longer than the units themselves; and the sheet needs neither samples nor depth this way,
// 100 MB and more at its full size. Without multisampling the edges are smoothed on the way (sheetsmooth_fs).
// While sparks fly, all the workshops are drawn in the first round, with the sparks, on a bench large enough for them.
int ModelAtlas::drawApart(SDL_GPUCommandBuffer* cmd, const ModelFrame& f, const render::ModelSheet& sheet) {
    if (whole_.size && ++wholeIdle_ > 300) whole_.free(dev_);  // (the last sparks are long gone: its memory back)
    struct Moved {
        int from, to, cells;
    };
    std::vector<int> left;
    int most = 1;
    for (std::size_t i = 0; i < tiles_.size(); ++i)
        if (tiles_[i].stale) left.push_back(int(i)), most = std::max(most, tiles_[i].cells);
    std::stable_sort(left.begin(), left.end(), [&](int a, int b) { return tiles_[std::size_t(a)].cells > tiles_[std::size_t(b)].cells; });
    Targets& on = live_ ? whole_ : bench_;
    if (live_) wholeIdle_ = 0;
    const auto shops = std::count_if(left.begin(), left.end(), [&](int i) { return tiles_[std::size_t(i)].cells > 1; });
    const int across = live_ ? most * int(std::ceil(std::sqrt(double(std::max<std::ptrdiff_t>(1, shops))))) : most;
    if (!on.make(dev_, std::max({kBench, on.size, (across * sheet.pitch + 127) / 128 * 128}), depthFormat_, samples_, true)) return -1;
    const bool smooth = samples_ == SDL_GPU_SAMPLECOUNT_1 && smoothPipeline();

    render::ModelSheet bench = sheet;
    bench.grid = on.size / sheet.pitch;
    bench.edge = bench.grid * sheet.pitch;
    auto& draws = models_.draws_;
    const std::vector<ModelRenderer::Draw> frame = draws;
    const render::ModelSheet* const own = models_.sheet_;
    struct Back {
        ModelRenderer& m;
        const std::vector<ModelRenderer::Draw>& draws;
        const render::ModelSheet* sheet;
        ~Back() { m.draws_ = draws, m.sheet_ = sheet; }
    } back{models_, frame, own};
    models_.sheet_ = &bench;
    ModelFrame lit = f;
    lookAt(lit, bench);
    PointLightsU lights = *f.lights;
    lit.lights = &lights;
    ModelFrame plain = lit;  // the later rounds: without the sparks' light
    plain.lights = f.lights;

    int calls = 0;
    bool first = true;
    std::vector<char> taken;
    std::vector<int> to(tiles_.size());
    std::vector<Moved> moved;
    while (!left.empty()) {
        taken.assign(std::size_t(bench.grid) * std::size_t(bench.grid), 0);
        std::fill(to.begin(), to.end(), -1);
        moved.clear();
        std::erase_if(left, [&](int from) {
            const int n = tiles_[std::size_t(from)].cells;
            for (int y = 0; y + n <= bench.grid; ++y)
                for (int x = 0; x + n <= bench.grid; ++x) {
                    bool free = true;
                    for (int k = 0; free && k < n * n; ++k) free = !taken[std::size_t((y + k / n) * bench.grid + x + k % n)];
                    if (!free) continue;
                    for (int k = 0; k < n * n; ++k) taken[std::size_t((y + k / n) * bench.grid + x + k % n)] = 1;
                    to[std::size_t(from)] = y * bench.grid + x;
                    moved.push_back({from, y * bench.grid + x, n});
                    return true;
                }
            return false;
        });
        if (moved.empty()) return -1;
        if (first) {
            moveEffects(to, sheet, bench);
            prepareEffects(cmd, lit, lights);
        }
        draws.clear();
        for (ModelRenderer::Draw d : frame) {
            const int at = to[std::size_t(d.tile)];
            if (at < 0) continue;
            const float x = float(at % bench.grid - d.tile % sheet.grid) * sheet.cellSpan;
            const float z = sheet.groundZ(float(at / bench.grid - d.tile / sheet.grid) * sheet.cellSpan);
            for (auto* m : {&d.bodyM, &d.turretM, &d.shadowM}) m->m[12] += x, m->m[14] += z;
            d.tile = at;
            draws.push_back(d);
        }
        SDL_GPUColorTargetInfo colour{};
        colour.texture = on.msaa ? on.msaa : on.resolved;
        colour.load_op = SDL_GPU_LOADOP_CLEAR;
        colour.store_op = on.msaa ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
        colour.resolve_texture = on.msaa ? on.resolved : nullptr;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = on.depth;
        depth.clear_depth = 1;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
        if (!pass) return -1;
        const SDL_GPUViewport vp{0, 0, 2.f * float(bench.edge), float(bench.edge), 0, 1};
        SDL_SetGPUViewport(pass, &vp);
        calls += models_.draw(pass, cmd, first ? lit : plain);
        if (live_ && first) {
            const SDL_Rect bodies{0, 0, bench.edge, bench.edge};
            SDL_SetGPUScissor(pass, &bodies);
            drawEffects(pass, cmd);
        }
        SDL_EndGPURenderPass(pass);
        first = false;
        if (smooth) {
            SDL_GPUColorTargetInfo into{};
            into.texture = colour_;
            into.load_op = SDL_GPU_LOADOP_LOAD;
            into.store_op = SDL_GPU_STOREOP_STORE;
            pass = SDL_BeginGPURenderPass(cmd, &into, 1, nullptr);
            if (!pass) return -1;
            SDL_BindGPUGraphicsPipeline(pass, smooth_);
            const SDL_GPUTextureSamplerBinding from{on.resolved, linear_};
            SDL_BindGPUFragmentSamplers(pass, 0, &from, 1);
            for (const Moved& m : moved)
                for (const bool shadow : {false, true}) {
                    const auto a = bench.source(m.to, shadow), b = sheet.source(m.from, shadow);
                    const float u[4] = {float(a.x - b.x), float(a.y - b.y), .5f / float(on.size), 1.f / float(on.size)};
                    SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof u);
                    const auto& part = tiles_[std::size_t(m.from)].part[shadow];
                    const int whole = sheet.pitch * m.cells;
                    const int x0 = std::max(0, int(std::lround(part.x0 * float(whole))) - 1), y0 = std::max(0, int(std::lround(part.y0 * float(whole))) - 1);
                    const int x1 = std::min(whole, int(std::lround(part.x1 * float(whole))) + 1), y1 = std::min(whole, int(std::lround(part.y1 * float(whole))) + 1);
                    if (x1 <= x0 || y1 <= y0) continue;
                    const SDL_Rect r{b.x + x0, b.y + y0, x1 - x0, y1 - y0};
                    SDL_SetGPUScissor(pass, &r);
                    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
                }
            SDL_EndGPURenderPass(pass);
            continue;
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) return -1;
        for (const Moved& m : moved)
            for (const bool shadow : {false, true}) {
                const auto a = bench.source(m.to, shadow), b = sheet.source(m.from, shadow);
                SDL_GPUTextureLocation src{}, dst{};
                src.texture = on.resolved, src.x = Uint32(a.x), src.y = Uint32(a.y);
                dst.texture = colour_, dst.x = Uint32(b.x), dst.y = Uint32(b.y);
                const Uint32 size = Uint32(sheet.pitch * m.cells);
                SDL_CopyGPUTextureToTexture(copy, &src, &dst, size, size, 1, false);
            }
        SDL_EndGPUCopyPass(copy);
    }
    return calls;
}

void ModelAtlas::frame(ModelFrame& f, PointLightsU& lights, const game::World& world, int playerSide, float phase, float dt) {
    f.world = &world;
    f.time = double(world.gameTicks()) / 20.0;
    f.frameDt = dt;
    f.playerSide = playerSide;
    f.colorFormat = kColour;
    f.depthFormat = depthFormat_;
    f.samples = samples_;
    f.shadowMap = dummyShadow_;
    f.shadowSampler = comparison_;
    const float warm[] = {1.36f, 1.32f, 1.23f};
    const float shade[] = {.90f, .96f, 1.02f};
    lights.setScene(warm, shade, warm, 1.16f);
    f.lights = &lights;
    f.ambient = .43f;
    f.diffuse = .77f;
    f.eye = {0, 100000.f * models_.sheet_->sine, 100000.f * models_.sheet_->cosine};
    f.sun = normalize(Vec3{-.67f, .78f, .29f});
    f.fogStart = 500000.f;
    f.fogEnd = 600000.f;
    f.shroudOn = false;
    models_.setTickPhase(phase);
}

void ModelAtlas::lookAt(ModelFrame& f, const render::ModelSheet& sheet) {
    // Fixed orthographic view, north at the top. Slots are laid out on the
    // ground plane. The right half is reserved for the silhouettes, drawn first.
    const float inv = 1.f / (sheet.grid * sheet.cellSpan);
    f.viewProj.m[0] = inv;
    f.viewProj.m[5] = 2 * inv * sheet.cosine;
    f.viewProj.m[9] = -2 * inv * sheet.sine;
    f.viewProj.m[6] = -.37f * inv * sheet.sine;
    f.viewProj.m[10] = -.37f * inv * sheet.cosine;
    f.viewProj.m[12] = -1;
    f.viewProj.m[13] = 1;
    f.viewProj.m[14] = .8f;
    f.mapW = f.mapH = 2.f / inv;
}

bool ModelAtlas::renderTiles(ModelFrame& f, render::ModelSheet& sheet, const render::SpriteShadowWarp& shadows) {
    sheet.castX = shadows.active ? shadows.sx * shadows.cast : .585f;
    sheet.castY = shadows.active ? shadows.sy * shadows.cast : .151f;
    lookAt(f, sheet);
    if (!draw(f, sheet)) {
        failed_ = true;
        SDL_Log("Enhanced models: using pack frames after a GPU failure: %s", SDL_GetError());
        return false;
    }
    sheet.texture = texture_;
    sheet.parts.resize(tiles_.size());
    for (std::size_t i = 0; i < tiles_.size(); ++i) sheet.parts[i] = tiles_[i].part;
    return true;
}

}  // namespace d2k::render3d
