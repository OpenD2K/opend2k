#include "render3d/ground_cache.hpp"

#include "render/frame_probe.hpp"
#include "render/mem_stats.hpp"
#include "render/soft_shroud.hpp"
#include "render3d/camera3d.hpp"
#include "render3d/gpu.hpp"
#include "render3d/surround.hpp"
#include "render3d/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace d2k::render3d {

namespace {

constexpr int kSize = GroundTiles::kSize, kInner = GroundTiles::kInner, kBorder = GroundTiles::kBorder;
constexpr int kPageW = GroundTiles::kPage, kPageH = GroundTiles::kPage * GroundTiles::kLevels;
constexpr float kBlock = float(Terrain::kBlockCells * 32);

// How a tile is baked and read, so that the picture has the detail of the old one (docs/3d-mode.md "Ground cache"):
// the texels per pixel, the pixel size the procedural detail fades by (in texels of the tile), the scans' footprint in the tile,
// the filter's footprint in the picture, and how much a tile is sharpened, because the picture filters it once more: sand seen
// from afar, sand close up (from level 2), rock and concrete. D2K_GROUND_LOOK="..." gives other numbers.
struct Look {
    float sharp = 1.0f, fade = 1.5f, scans = 0.7f, filter = 0.8f, sandFar = 0.05f, sandNear = 0.18f, rock = 0.34f;
};
const Look& look(const DesignedTerrain& t) {
    static const auto tuned = [](Look l) {
        if (const char* e = std::getenv("D2K_GROUND_LOOK"))
            std::sscanf(e, "%f,%f,%f,%f,%f,%f,%f", &l.sharp, &l.fade, &l.scans, &l.filter, &l.sandFar, &l.sandNear, &l.rock);
        return l;
    };
    static const Look fine = tuned({});
    // (Quality: Low has no anisotropic filter, its ground was always softer.)
    static const Look soft = tuned({.scans = 1.0f, .sandFar = 0.12f, .sandNear = 0, .rock = 0.4f});
    // A device without that filter (Direct3D 12, see createWindowAndRenderer) at any quality: the old ground read the scans by the
    // longer side of a pixel's slanted footprint, which a tile, baked from straight above, does not know.
    static const Look plain = tuned({.scans = 1.7f, .sandFar = 0.12f, .sandNear = 0, .rock = 0.4f});
    if (!gpuAnisotropy()) return plain;
    return t.aniso() > 1 ? fine : soft;
}

SDL_GPUTexture* makeTexture(SDL_GPUDevice* dev, SDL_GPUTextureFormat f, SDL_GPUTextureUsageFlags use, int w, int h, int layers) {
    SDL_GPUTextureCreateInfo ci{};
    ci.type = layers > 1 ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D;
    ci.format = f;
    ci.usage = use;
    ci.width = Uint32(w);
    ci.height = Uint32(h);
    ci.layer_count_or_depth = Uint32(layers);
    ci.num_levels = 1;
    SDL_GPUTexture* t = SDL_CreateGPUTexture(dev, &ci);
    if (!t) SDL_Log("3D: ground cache texture %dx%dx%d failed: %s", w, h, layers, SDL_GetError());
    return t;
}

bool visible(const GroundView& v, const GroundRect& r, float low, float high) {
    const float ex = 0.5f * (r.x1 - r.x0), ey = 0.5f * (high - low) + 1.0f, ez = 0.5f * (r.z1 - r.z0);
    const Vec3 c{r.x0 + ex - v.eye.x, 0.5f * (low + high) - v.eye.y, r.z0 + ez - v.eye.z};
    for (const Vec3& n : {v.right + v.fwd * v.tanX, v.right * -1.0f + v.fwd * v.tanX, v.up + v.fwd * v.tanY, v.up * -1.0f + v.fwd * v.tanY})
        if (dot(c, n) + std::fabs(n.x) * ex + std::fabs(n.y) * ey + std::fabs(n.z) * ez < 0) return false;
    return true;
}

using Range = std::pair<std::uint32_t, std::uint32_t>;
void addRange(std::vector<Range>& to, const Range& r) {
    if (!r.second) return;
    if (!to.empty() && to.back().first + to.back().second == r.first) to.back().second += r.second;
    else to.push_back(r);
}

}  // namespace

std::unique_ptr<GroundCache> GroundCache::create(SDL_GPUDevice* dev, DesignedTerrain& look) {
    std::unique_ptr<GroundCache> p(new GroundCache(dev, look));
    if (!p->init()) return nullptr;
    return p;
}

GroundCache::~GroundCache() {
    release();
    if (page_) SDL_ReleaseGPUTexture(dev_, page_);
    if (pageUp_) SDL_ReleaseGPUTransferBuffer(dev_, pageUp_);
    for (SDL_GPUSampler* p : {sampler_, nearest_})
        if (p) SDL_ReleaseGPUSampler(dev_, p);
    for (SDL_GPUGraphicsPipeline* p : packPipe_)
        if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
}

bool GroundCache::init() {
    const SDL_GPUTextureUsageFlags use = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (!SDL_GPUTextureSupportsFormat(dev_, fine_, SDL_GPU_TEXTURETYPE_2D, use) ||
        !SDL_GPUTextureSupportsFormat(dev_, fine_, SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREUSAGE_SAMPLER))
        fine_ = kCoarse;
    zero_ = fine_ == kCoarse ? 128.0f / 255.0f : 512.0f / 1023.0f;
    one_ = fine_ == kCoarse ? 127.0f / 255.0f : 511.0f / 1023.0f;
    if (SDL_GPUShader *vs = createShader(dev_, ShaderId::FxcVs, 0, 0), *fs = createShader(dev_, ShaderId::GroundPackFs, 2, 1); vs || fs) {
        for (int k = 0; vs && fs && k < 2; ++k) {
            SDL_GPUColorTargetDescription ctd{};
            ctd.format = k ? kCoarse : fine_;
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            packPipe_[k] = createPipeline(dev_, pi, "ground cache packPipe");
        }
        for (SDL_GPUShader* p : {vs, fs})
            if (p) SDL_ReleaseGPUShader(dev_, p);
    }
    if (!packPipe_[0] || !packPipe_[1] || !look_.ensureTiledPipelines(kRaw, kRaw)) {
        SDL_Log("3D: no ground cache (its shaders failed)");
        return false;
    }
    SDL_GPUSamplerCreateInfo si{};
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    si.enable_anisotropy = gpuAnisotropy();
    si.max_anisotropy = 8;
    sampler_ = SDL_CreateGPUSampler(dev_, &si);
    si.enable_anisotropy = false;
    si.max_anisotropy = 0;
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
    nearest_ = SDL_CreateGPUSampler(dev_, &si);
    page_ = makeTexture(dev_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, kPageW, kPageH, 1);
    SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(kPageW * kPageH * 4), 0};
    pageUp_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
    return sampler_ && nearest_ && page_ && pageUp_;
}

void GroundCache::release() {
    if (tiles_.slots()) render::mem::add(render::mem::Cat::TerrainTextures, -std::int64_t(tiles_.slots()) * bytesPerTile());
    for (SDL_GPUTexture** t : {&pool_[0], &pool_[1], &raw_[0], &raw_[1], &packed_[0], &packed_[1]}) {
        if (*t) SDL_ReleaseGPUTexture(dev_, *t);
        *t = nullptr;
    }
    tiles_.reset(0);
}

// As many tiles as most views of that size show. The views that need more get more (growPool): how many a view needs changes by
// a factor of two between one level and the next, and a low camera sees twice as many as the usual one.
bool GroundCache::ensurePool(SDL_GPUCommandBuffer* cmd, int w, int h) {
    static const int fixed = [] {
        const char* e = std::getenv("D2K_GROUND_TILES");
        return e ? std::clamp(std::atoi(e), 8, 1024) : 0;
    }();
    const float sharp = look(look_).sharp, px = float(w) * float(h) * sharp * sharp;
    // (128 tiles are 45 MB, 384 136 MB. 256 layers: what every Vulkan device has.)
    const int ram = SDL_GetSystemRAM(), room = ram < 6000 ? 128 : ram < 12000 || gpuAndroidLimits() ? 256 : 384;
    most_ = std::min(limit_, fixed ? fixed : room);
    const int want = std::min(most_, fixed ? fixed : std::max(48, int(px * 3.0f / float(kInner * kInner)) + 24)), have = tiles_.slots();
    if (have >= want && have <= 4 * want) return true;
    if (have && have < want) {  // (a larger window: what is there stays)
        growPool(cmd, want);
        return true;
    }
    if (want == failed_) return false;
    release();
    const SDL_GPUTextureUsageFlags use = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    for (int k = 0; k < 2; ++k) {
        pool_[k] = makeTexture(dev_, k ? kCoarse : fine_, SDL_GPU_TEXTUREUSAGE_SAMPLER, kSize >> k, kSize >> k, want);
        raw_[k] = makeTexture(dev_, kRaw, use, kSize * kSlotsX, kSize * kSlotsY, 1);
        packed_[k] = makeTexture(dev_, k ? kCoarse : fine_, use, (kSize * kSlotsX) >> k, (kSize * kSlotsY) >> k, 1);
    }
    if (!pool_[0] || !pool_[1] || !raw_[0] || !raw_[1] || !packed_[0] || !packed_[1]) {
        release();
        failed_ = want;
        return false;
    }
    tiles_.reset(want);
    render::mem::add(render::mem::Cat::TerrainTextures, std::int64_t(want) * bytesPerTile());
    SDL_Log("3D: ground cache: %d tiles of %d x %d texels, %.0f MB", want, kSize, kSize, double(want) * double(bytesPerTile()) / 1048576.0);
    return true;
}

void GroundCache::growPool(SDL_GPUCommandBuffer* cmd, int want) {
    const int had = tiles_.slots();
    SDL_GPUTexture* more[2] = {};
    for (int k = 0; k < 2; ++k) more[k] = makeTexture(dev_, k ? kCoarse : fine_, SDL_GPU_TEXTUREUSAGE_SAMPLER, kSize >> k, kSize >> k, want);
    if (!more[0] || !more[1]) {
        for (SDL_GPUTexture* t : more)
            if (t) SDL_ReleaseGPUTexture(dev_, t);
        limit_ = most_ = had;
        return;
    }
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    for (int k = 0; k < 2; ++k) {
        for (int i = 0; i < had; ++i) {
            if (!tiles_.used(i)) continue;
            const SDL_GPUTextureLocation from{pool_[k], 0, Uint32(i), 0, 0, 0}, to{more[k], 0, Uint32(i), 0, 0, 0};
            SDL_CopyGPUTextureToTexture(cp, &from, &to, Uint32(kSize >> k), Uint32(kSize >> k), 1, false);
        }
        SDL_ReleaseGPUTexture(dev_, pool_[k]);
        pool_[k] = more[k];
    }
    SDL_EndGPUCopyPass(cp);
    tiles_.grow(want);
    recorded_ = true;
    render::mem::add(render::mem::Cat::TerrainTextures, std::int64_t(want - had) * bytesPerTile());
    SDL_Log("3D: ground cache: %d tiles now, %.0f MB", want, double(want) * double(bytesPerTile()) / 1048576.0);
}

void GroundCache::invalidate(const GroundRect& r) {
    tiles_.invalidate(r);
    heightsDirty_.push_back(r);
    // The land beyond the map mirrors its edge: the same change shows there.
    const float w = float(cw_ * 32), h = float(ch_ * 32), m = Surround::margin();
    for (int k = 1; k < 9; ++k) {
        const int kx = k % 3, ky = k / 3;
        GroundRect q = r;
        if (kx == 1) q.x0 = -r.x1, q.x1 = -r.x0;
        if (kx == 2) q.x0 = 2 * w - r.x1, q.x1 = 2 * w - r.x0;
        if (ky == 1) q.z0 = -r.z1, q.z1 = -r.z0;
        if (ky == 2) q.z0 = 2 * h - r.z1, q.z1 = 2 * h - r.z0;
        if (q.overlaps({-m, -m, w + m, h + m})) tiles_.invalidate(q);
    }
}

void GroundCache::measureHeights(const Meshes& m) {
    const Terrain& t = *m.terrain;
    const int bx = t.blocksX(), by = t.blocksY();
    if (heightsOf_ != &t || cw_ != t.cellsW() || ch_ != t.cellsH() || cellY_.empty()) {
        heightsOf_ = &t;
        cw_ = t.cellsW();
        ch_ = t.cellsH();
        cellY_.assign(std::size_t(cw_) * std::size_t(ch_), {0.0f, 0.0f});
        blockY_.assign(std::size_t(bx) * std::size_t(by), {0.0f, 0.0f});
        heightsDirty_.assign(1, {0, 0, float(cw_ * 32), float(ch_ * 32)});
    }
    if (heightsDirty_.empty()) return;
    const auto& v = t.vertices();
    const int sub = t.sub(), gw = t.gridW();
    constexpr int kB = Terrain::kBlockCells;
    for (const GroundRect& r : heightsDirty_) {
        const int x0 = std::clamp(int(r.x0 / 32), 0, cw_ - 1), x1 = std::clamp(int(r.x1 / 32), 0, cw_ - 1);
        const int y0 = std::clamp(int(r.z0 / 32), 0, ch_ - 1), y1 = std::clamp(int(r.z1 / 32), 0, ch_ - 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                float lo = 1e30f, hi = -1e30f;
                for (int j = 0; j <= sub; ++j)
                    for (int i = 0; i <= sub; ++i) {
                        const float h = v[std::size_t(y * sub + j) * std::size_t(gw) + std::size_t(x * sub + i)].y;
                        lo = std::min(lo, h), hi = std::max(hi, h);
                    }
                cellY_[std::size_t(y) * std::size_t(cw_) + std::size_t(x)] = {lo, hi};
            }
        for (int j = y0 / kB; j <= std::min(by - 1, y1 / kB); ++j)
            for (int i = x0 / kB; i <= std::min(bx - 1, x1 / kB); ++i) {
                std::pair<float, float> b{1e30f, -1e30f};
                for (int y = j * kB; y < std::min(ch_, (j + 1) * kB); ++y)
                    for (int x = i * kB; x < std::min(cw_, (i + 1) * kB); ++x) {
                        const auto& c = cellY_[std::size_t(y) * std::size_t(cw_) + std::size_t(x)];
                        b = {std::min(b.first, c.first), std::max(b.second, c.second)};
                    }
                blockY_[std::size_t(j) * std::size_t(bx) + std::size_t(i)] = b;
            }
    }
    heightsDirty_.clear();
    low_ = 0;
    high_ = m.surround ? m.surround->top() : 0.0f;
    for (const auto& b : blockY_) low_ = std::min(low_, b.first), high_ = std::max(high_, b.second);
}

bool GroundCache::update(SDL_GPUCommandBuffer* cmd, const Update& u) {
    usable_ = false;
    const Terrain& t = *u.meshes.terrain;
    if (!cmd || !t.blocksX() || !u.meshes.vb || !u.meshes.ib || !ensurePool(cmd, u.maxW, u.maxH)) return false;
    render::FrameProbe::Scope probe("3dGround");
    measureHeights(u.meshes);
    const Camera3D& c = *u.camera;
    GroundTiles::Params p;
    p.view.eye = c.eye();
    p.view.fwd = c.forward();
    p.view.right = c.right();
    p.view.up = c.up();
    const float tanY = float(c.viewH()) * 0.5f / c.pixelsPerUnit(1.0f);
    p.view.tanX = tanY * float(c.viewW()) / float(std::max(1, c.viewH())) * (1.0f + u.marginNdc);
    p.view.tanY = tanY;
    p.view.ppu = c.pixelsPerUnit(1.0f) * float(u.renderH) / float(std::max(1, c.viewH()));
    p.sharp = look(look_).sharp;
    const float mapW = float(cw_ * 32), mapH = float(ch_ * 32), m = u.meshes.surround ? Surround::margin() : 0.0f;
    p.domain = {-m, -m, mapW + m, mapH + m};
    p.budget = u.budget >= 0 ? u.budget : std::clamp(int(float(u.renderW) * float(u.renderH) * 0.2f), (u.soft ? 2 : 4) * kSize * kSize, (u.soft ? 3 : 12) * kSize * kSize);
    p.soft = u.soft;
    // The spice's fine relief and the rock's slopes know the sun: another one every couple of degrees.
    if (dot(sun_, u.map.sun) < 0.9994f) {
        sun_ = u.map.sun;
        ++stamp_;
    }
    p.stamp = stamp_;
    // The minimap dragged about: every frame another place, nothing baked would be seen twice.
    const Vec3 at{p.view.eye.x, p.view.eye.y, p.view.eye.z};
    p.hold = lastValid_ && !u.sync && length(at - lastAt_) > 0.12f * p.view.eye.y;
    lastAt_ = at;
    lastValid_ = true;
    if (u.sync) p.budget = 1 << 30;

    if (tiles_.tight() > 10 && tiles_.slots() < most_) growPool(cmd, std::min(most_, tiles_.slots() * 3 / 2));

    const float top = u.meshes.surround ? std::max(high_, u.meshes.surround->top()) : high_;
    const auto heights = [&](const GroundRect& r) -> std::pair<float, float> {
        if (r.x0 < -1 || r.z0 < -1 || r.x1 > mapW + 1 || r.z1 > mapH + 1) return {low_, top};
        const bool fine = r.x1 - r.x0 <= kBlock;
        const float s = fine ? 32.0f : kBlock;
        const int w = fine ? cw_ : t.blocksX(), h = fine ? ch_ : t.blocksY();
        const auto& from = fine ? cellY_ : blockY_;
        std::pair<float, float> b{1e30f, -1e30f};
        for (int y = std::clamp(int(r.z0 / s), 0, h - 1); y <= std::clamp(int(r.z1 / s), 0, h - 1); ++y)
            for (int x = std::clamp(int(r.x0 / s), 0, w - 1); x <= std::clamp(int(r.x1 / s), 0, w - 1); ++x) {
                const auto& e = from[std::size_t(y) * std::size_t(w) + std::size_t(x)];
                b = {std::min(b.first, e.first), std::max(b.second, e.second)};
            }
        return b;
    };
    const auto lit = [&](const GroundRect& r) {
        if (!u.shroud) return true;
        if (r.x0 < mapW && r.z0 < mapH && r.x1 > 0 && r.z1 > 0 && u.shroud->anyLit(r.x0, r.z0, r.x1, r.z1)) return true;
        if (r.x0 >= 0 && r.z0 >= 0 && r.x1 <= mapW && r.z1 <= mapH) return false;
        if (u.beyondAll) return true;
        // (lights_msl.hpp shroudAt: the edge's own light, blurred 80 px along it, reaches 224 px out at most)
        const float dx = std::max({-r.x1, r.x0 - mapW, 0.0f}), dz = std::max({-r.z1, r.z0 - mapH, 0.0f});
        if (dx * dx + dz * dz > 230.0f * 230.0f) return false;
        return u.shroud->anyLit(std::clamp(r.x0, 0.0f, mapW) - 96, std::clamp(r.z0, 0.0f, mapH) - 96, std::clamp(r.x1, 0.0f, mapW) + 96,
                                std::clamp(r.z1, 0.0f, mapH) + 96);
    };
    tiles_.update(p, heights, lit);
    view_ = p.view;
    if (!record(cmd, u)) {
        tiles_.jobsLost();
        return false;
    }
    recorded_ = true;
    u_[0][0] = p.view.fwd.x, u_[0][1] = p.view.fwd.y, u_[0][2] = p.view.fwd.z, u_[0][3] = -dot(p.view.fwd, p.view.eye);
    u_[1][0] = p.view.ppu * p.sharp * tiles_.bias();
    u_[1][1] = look(look_).filter;
    u_[1][2] = zero_;
    u_[1][3] = one_;
    if (render::FrameProbe::get().on) {
        render::FrameProbe::get().add("groundBaked", Uint64(tiles_.jobs().size()) * 1000000);
        render::FrameProbe::get().add("groundWanted", Uint64(tiles_.wanted()) * 1000000);
        render::FrameProbe::get().add("groundBias", Uint64(tiles_.bias() * 1000000.0f));
    }
    usable_ = true;
    return true;
}

bool GroundCache::record(SDL_GPUCommandBuffer* cmd, const Update& u) {
    if (tiles_.takePageDirty()) {
        void* to = SDL_MapGPUTransferBuffer(dev_, pageUp_, true);
        if (!to) return false;
        std::memcpy(to, tiles_.page().data(), std::size_t(kPageW * kPageH * 4));
        SDL_UnmapGPUTransferBuffer(dev_, pageUp_);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureTransferInfo src{pageUp_, 0, Uint32(kPageW), Uint32(kPageH)};
        SDL_GPUTextureRegion reg{};
        reg.texture = page_;
        reg.w = Uint32(kPageW);
        reg.h = Uint32(kPageH);
        reg.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &reg, true);
        SDL_EndGPUCopyPass(cp);
    }
    const auto& jobs = tiles_.jobs();
    const Terrain& t = *u.meshes.terrain;
    DesignedTerrain::GroundTiled tiled;
    tiled.u[1][0] = look(look_).fade;
    tiled.u[1][1] = look(look_).scans;
    std::vector<Range> ranges;
    for (std::size_t first = 0; first < jobs.size(); first += kSlotsX * kSlotsY) {
        const std::size_t n = std::min(jobs.size() - first, std::size_t(kSlotsX * kSlotsY));
        SDL_GPUColorTargetInfo ct[2] = {};
        ct[0].texture = raw_[0];
        ct[1].texture = raw_[1];
        for (auto& c : ct) {
            c.load_op = SDL_GPU_LOADOP_CLEAR;
            c.store_op = SDL_GPU_STOREOP_STORE;
        }
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, ct, 2, nullptr);
        if (!pass) return false;
        for (int part = 0; part < (u.meshes.surround ? 2 : 1); ++part) {  // the map, then the land beyond it
            DesignedTerrain::Frame f = part ? u.beyond : u.map;
            f.bake = true;  // no shroud, no edge
            f.lights = nullptr;
            f.lightGrid = nullptr;
            if (!look_.bindGround(pass, cmd, f, DesignedTerrain::GroundPass::Bake, &tiled)) {
                SDL_EndGPURenderPass(pass);
                return false;
            }
            const SDL_GPUBufferBinding vb{part ? u.meshes.surroundVb : u.meshes.vb, 0}, ib{part ? u.meshes.surroundIb : u.meshes.ib, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            for (std::size_t k = 0; k < n; ++k) {
                const GroundTiles::Job& j = jobs[first + k];
                const float d = GroundTiles::density(j.tile.level), b = float(kBorder) / d;
                GroundRect r = GroundTiles::rectOf(j.tile);
                r = {r.x0 - b, r.z0 - b, r.x1 + b, r.z1 + b};
                ranges.clear();
                if (!part) {
                    for (int by = std::max(0, int(std::floor(r.z0 / kBlock))); by <= std::min(t.blocksY() - 1, int(std::floor(r.z1 / kBlock))); ++by)
                        for (int bx = std::max(0, int(std::floor(r.x0 / kBlock))); bx <= std::min(t.blocksX() - 1, int(std::floor(r.x1 / kBlock))); ++bx)
                            addRange(ranges, t.blockRange(bx, by, false));
                } else {
                    const float mw = float(cw_ * 32), mh = float(ch_ * 32), m = Surround::margin() - 32;
                    if (r.x0 >= 0 && r.z0 >= 0 && r.x1 <= mw && r.z1 <= mh) continue;
                    if (r.x0 < -m || r.z0 < -m || r.x1 > mw + m || r.z1 > mh + m) ranges.push_back(u.meshes.surround->apronRange());
                    for (const Surround::Block& s : u.meshes.surround->blocks())
                        if (r.overlaps({float(s.bx) * kBlock, float(s.by) * kBlock, float(s.bx + 1) * kBlock, float(s.by + 1) * kBlock})) {
                            addRange(ranges, s.rest);
                            addRange(ranges, s.edgeNear);
                        }
                }
                if (ranges.empty()) continue;
                const int sx = int(k % kSlotsX) * kSize, sy = int(k / kSlotsX) * kSize;
                const SDL_GPUViewport vp{float(sx), float(sy), float(kSize), float(kSize), 0, 1};
                SDL_SetGPUViewport(pass, &vp);
                // (two texels more round a part: the sharpening looks at its neighbours)
                const int ex0 = std::max(0, j.x0 - 2), ey0 = std::max(0, j.y0 - 2), ex1 = std::min(kSize, j.x1 + 2), ey1 = std::min(kSize, j.y1 + 2);
                const SDL_Rect sc{sx + ex0, sy + ey0, ex1 - ex0, ey1 - ey0};
                SDL_SetGPUScissor(pass, &sc);
                constexpr float kEye = 4000.0f;
                const Mat4 view = orthoRH(r.x0, r.x1, -r.z1, -r.z0, kEye - high_ - 512, kEye + 512) * lookAt(Vec3{0, kEye, 0}, Vec3{0, 0, 0}, Vec3{0, 0, -1});
                SDL_PushGPUVertexUniformData(cmd, 0, view.m, sizeof view.m);
                for (const Range& q : ranges) SDL_DrawGPUIndexedPrimitives(pass, q.second, 1, q.first, 0, 0);
            }
        }
        SDL_EndGPURenderPass(pass);
        for (int half = 0; half < 2; ++half) {
            SDL_GPUColorTargetInfo pt{};
            pt.texture = packed_[half];
            pt.load_op = SDL_GPU_LOADOP_DONT_CARE;
            pt.store_op = SDL_GPU_STOREOP_STORE;
            pass = SDL_BeginGPURenderPass(cmd, &pt, 1, nullptr);
            if (!pass) return false;
            SDL_BindGPUGraphicsPipeline(pass, packPipe_[half]);
            const SDL_GPUTextureSamplerBinding sb[2] = {{raw_[0], nearest_}, {raw_[1], nearest_}};
            SDL_BindGPUFragmentSamplers(pass, 0, sb, 2);
            for (std::size_t k = 0; k < n; ++k) {
                const GroundTiles::Job& j = jobs[first + k];
                const Look& l = look(look_);
                const float k8[8] = {l.sandFar + (l.sandNear - l.sandFar) * std::clamp(0.5f * float(j.tile.level), 0.0f, 1.0f), float(half), zero_, one_, l.rock};
                SDL_PushGPUFragmentUniformData(cmd, 0, k8, sizeof k8);
                const SDL_Rect sc{(int(k % kSlotsX) * kSize + j.x0) >> half, (int(k / kSlotsX) * kSize + j.y0) >> half, (j.x1 - j.x0) >> half, (j.y1 - j.y0) >> half};
                SDL_SetGPUScissor(pass, &sc);
                SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            }
            SDL_EndGPURenderPass(pass);
        }
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        for (std::size_t k = 0; k < n; ++k) {
            const GroundTiles::Job& j = jobs[first + k];
            for (int h = 0; h < 2; ++h) {
                const SDL_GPUTextureLocation src{packed_[h], 0, 0, Uint32((int(k % kSlotsX) * kSize + j.x0) >> h), Uint32((int(k / kSlotsX) * kSize + j.y0) >> h), 0};
                const SDL_GPUTextureLocation dst{pool_[h], 0, Uint32(j.slot), Uint32(j.x0 >> h), Uint32(j.y0 >> h), 0};
                SDL_CopyGPUTextureToTexture(cp, &src, &dst, Uint32((j.x1 - j.x0) >> h), Uint32((j.y1 - j.y0) >> h), 1, false);
            }
        }
        SDL_EndGPUCopyPass(cp);
    }
    return true;
}

void GroundCache::finish(bool submitted) {
    if (recorded_ && !submitted) clear();  // (the page table did not arrive either)
    recorded_ = false;
}

bool GroundCache::inView(const Meshes& m, Ranges& map, Ranges& beyond) const {
    map.clear();
    beyond.clear();
    if (!usable_ || !m.terrain) return false;
    const Terrain& t = *m.terrain;
    for (int by = 0; by < t.blocksY(); ++by)
        for (int bx = 0; bx < t.blocksX(); ++bx) {
            const GroundRect r{float(bx) * kBlock, float(by) * kBlock, float(bx + 1) * kBlock, float(by + 1) * kBlock};
            const auto& y = blockY_[std::size_t(by) * std::size_t(t.blocksX()) + std::size_t(bx)];
            if (visible(view_, r, y.first, y.second)) addRange(map, t.blockRange(bx, by, m.far));
        }
    addRange(map, t.bridgeRange(m.far));
    if (!m.surround) return true;
    addRange(beyond, m.surround->apronRange());
    for (const Surround::Block& s : m.surround->blocks()) {
        const GroundRect r{float(s.bx) * kBlock, float(s.by) * kBlock, float(s.bx + 1) * kBlock, float(s.by + 1) * kBlock};
        if (!visible(view_, r, low_, std::max(high_, m.surround->top()))) continue;
        addRange(beyond, s.rest);
        addRange(beyond, m.far ? s.edgeFar : s.edgeNear);
    }
    return true;
}

int GroundCache::draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const Meshes& m, const DesignedTerrain::Frame& map, const DesignedTerrain::Frame& beyond) {
    const Terrain& t = *m.terrain;
    DesignedTerrain::GroundTiled tiled{pool_[0], pool_[1], page_, sampler_, {}};
    std::memcpy(tiled.u, u_, sizeof u_);
    std::vector<Range> lit, direct;
    int calls = 0;
    const auto drawRanges = [&](const std::vector<Range>& ranges, const DesignedTerrain::Frame& f, DesignedTerrain::GroundPass how, SDL_GPUBuffer* vb, SDL_GPUBuffer* ib,
                                const TerrainPatch* patch = nullptr) {
        if ((ranges.empty() && !patch) || !vb || !ib || !look_.bindGround(pass, cmd, f, how, &tiled)) return;
        const SDL_GPUBufferBinding v{vb, 0}, i{ib, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
        SDL_BindGPUIndexBuffer(pass, &i, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        for (const Range& r : ranges) SDL_DrawGPUIndexedPrimitives(pass, r.second, 1, r.first, 0, 0);
        calls += int(ranges.size()) + (patch ? patch->draw(pass) : 0);
    };
    for (int by = 0; by < t.blocksY(); ++by)
        for (int bx = 0; bx < t.blocksX(); ++bx) {
            const GroundRect r{float(bx) * kBlock, float(by) * kBlock, float(bx + 1) * kBlock, float(by + 1) * kBlock};
            const auto& y = blockY_[std::size_t(by) * std::size_t(t.blocksX()) + std::size_t(bx)];
            if (visible(view_, r, y.first, y.second)) addRange(tiles_.missing(r) ? direct : lit, t.blockRange(bx, by, m.far));
        }
    drawRanges(lit, map, DesignedTerrain::GroundPass::Lit, m.vb, m.ib);
    addRange(direct, t.bridgeRange(m.far));
    drawRanges(direct, map, DesignedTerrain::GroundPass::Direct, m.vb, m.ib, map.patch.count ? &map.patch : nullptr);
    if (!m.surround) return calls;
    lit.clear();
    direct.clear();
    for (const Surround::Block& s : m.surround->blocks()) {
        const GroundRect r{float(s.bx) * kBlock, float(s.by) * kBlock, float(s.bx + 1) * kBlock, float(s.by + 1) * kBlock};
        if (!visible(view_, r, low_, std::max(high_, m.surround->top()))) continue;
        auto& to = tiles_.missing(r) ? direct : lit;
        addRange(to, s.rest);
        addRange(to, m.far ? s.edgeFar : s.edgeNear);
    }
    // The flat desert outside the ring of tiles, when a corner of the picture reaches it.
    const float in = Surround::margin() - 16, mw = float(cw_ * 32), mh = float(ch_ * 32);
    for (int k = 0; k < 4; ++k) {
        const Vec3 d = view_.fwd + view_.right * ((k & 1) ? view_.tanX : -view_.tanX) + view_.up * ((k & 2) ? view_.tanY : -view_.tanY);
        const float z = d.y < -1e-4f ? (view_.eye.y + 1.0f) / -d.y : 1e6f;
        const float x = view_.eye.x + d.x * z, y = view_.eye.z + d.z * z;
        if (x < -in || y < -in || x > mw + in || y > mh + in) {
            direct.push_back(m.surround->apronRange());
            break;
        }
    }
    drawRanges(lit, beyond, DesignedTerrain::GroundPass::Lit, m.surroundVb, m.surroundIb);
    drawRanges(direct, beyond, DesignedTerrain::GroundPass::Direct, m.surroundVb, m.surroundIb);
    return calls;
}

}  // namespace d2k::render3d
