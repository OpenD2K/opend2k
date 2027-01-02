#include "render3d/models.hpp"

#include "meshoptimizer.h"

#include "render/decor_assets.hpp"
#include "render/decor_props.hpp"
#include "formats/io.hpp"
#include "render/side_colour.hpp"
#include "formats/utf8_bom.hpp"

#include "render3d/model_assembly.hpp"
#include "render3d/model_visibility.hpp"
#include "render3d/devastator_mesh.hpp"

#include "formats/ps1_disc.hpp"
#include "formats/ps1_models.hpp"
#include "game/world.hpp"
#include "render/art_pack.hpp"
#include "render/fog_fade.hpp"
#include "render/fog_view.hpp"
#include "render/buildup_fx.hpp"
#include "render/site_crane.hpp"
#include "render/death_hand_flight.hpp"
#include "render/effects.hpp"
#include "render/model_sheet.hpp"
#include "render/machinery_sheet.hpp"
#include "render/frame_probe.hpp"
#include "render/mem_stats.hpp"
#include "render/scene_lights.hpp"
#include "render/smooth_drive.hpp"
#include "render/soft_shroud.hpp"
#include "render/vehicle_motion.hpp"
#include "render3d/cargo_hang.hpp"
#include "render3d/flight.hpp"
#include "render3d/ab_test.hpp"
#include "render3d/gpu.hpp"
#include "render3d/model_anim.hpp"
#include "render3d/model_gltf.hpp"
#include "render3d/shader_blobs.hpp"
#include "render3d/visible_sides.hpp"

#include <cstddef>
#include <future>
#include <chrono>
#include <algorithm>
#include <tuple>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <atomic>
#include <map>
#include <set>
#include <thread>
#include <unordered_set>

namespace d2k::render3d {

namespace fs = std::filesystem;

namespace {

// Model foundations sit a little above their terrain to avoid depth fighting.
constexpr float kFoundationLift = .75f;

// DUNE.EXE's per-object light (re/notes/ps1-house-colour.md): the GTE back colour (ambient) per colour index, set before
// each object is drawn - buildings 0x80055dc0.. (minus 2000 per channel below half health; ours: at least 40 % kept), units 0x80057650.. (the
// building values x 1.6, no damage dimming); index 7 and other values: the default 512 (GsSetAmbient). The marker
// polygons drawn are the model's marker block of that index (6 -> 5). Custom colours (rows 8+, not on the PS1): an
// ambient from their COLOURS.BIN colour; their markers keep that colour.
void ps1Light(const formats::Model3D& m, int colour, bool building, bool damaged, float house[3], float amb[4]) {
    static constexpr int kBuildingBk[7][3] = {{1200, 800, 2300}, {1610, 600, 600},   {2000, 1700, 750}, {1600, 600, 1200},
                                              {1720, 890, 560},  {1930, 1600, 280},  {1000, 1000, 1000}};
    static constexpr int kUnitBk[7][3] = {{1920, 1280, 3680}, {2576, 960, 960},   {3200, 2720, 1200}, {2560, 960, 1920},
                                          {2752, 1424, 896},  {3088, 2560, 448},  {1600, 1600, 1600}};
    amb[3] = 1;
    if (colour >= 0 && colour < 7) {
        for (int k = 0; k < 3; ++k) {
            int v = building ? kBuildingBk[colour][k] : kUnitBk[colour][k];
            // DUNE.EXE: minus 2000 (to 0 for most houses: the shade went black). Ours keeps at least 40 % (owner:
            // "darker, never black").
            if (building && damaged) v = std::max(v * 2 / 5, v - 2000);
            amb[k] = float(v) / 4096.0f;
            house[k] = m.ps1Marker[std::min(colour, 5)][k];
        }
    } else if (colour >= 8) {
        for (int k = 0; k < 3; ++k) {
            amb[k] = (0.2f + 0.7f * house[k]) / (building ? 1.6f : 1.0f);
            if (building && damaged) amb[k] = std::max(amb[k] * 0.4f, amb[k] - 2000.0f / 4096.0f);
        }
    } else {
        amb[0] = amb[1] = amb[2] = 512.0f / 4096.0f;
    }
}

// One vertex as the GPU reads it (docs/performance.md "Packed vertices"): 64 bytes; as floats it was 100. The shaders
// see the same floats. b = the Assemble part or running gear (render3d/model_assembly.hpp, model_drive.hpp): pivot xyz
// + param, and 4 bytes (t0, dur, motion, direction; all 0 = not a part).
struct PackedVertex {
    float pos[3];
    std::int16_t nrm[4];    // SHORT4_NORM, w unused
    float uv[2];
    std::uint8_t rgba[4];
    std::uint16_t params[4];  // half floats: house (2 = solid), lit, textured, one-sided
    std::uint16_t pbr[2];     // half floats: gloss, metal
    std::uint8_t joint[4], weight[4];
    std::uint16_t part[4];    // half floats
    std::uint8_t partB[4];
};
static_assert(sizeof(PackedVertex) == 64);
constexpr float kTwoPi = 6.28318530717959f;
constexpr float kPoseFps = 24.0f;  // pose / frame-map times: frames at 24 fps (as Blender exports them)

// The Enhanced soldiers' levels of detail. A soldier of the pack has some 20 000 triangles at 20 world px, and the sheet
// draws each of them anew in every frame: far more triangles than pixels, which costs a slow graphics chip most of a
// millisecond a soldier. The pack has no levels for them (tools/models/model_levels.py leaves skinned models out), so they
// are made when the model is uploaded: the same corners, fewer triangles, off by at most so many world px. A level is drawn
// while that is no more than kSoldierPixels of a texel; closer up the full model stays.
constexpr float kSoldierError[] = {0.08f, 0.16f, 0.24f, 0.36f};
constexpr float kSoldierPixels = 0.46f;
// A joint that makes its part this much larger than in the rest pose, where the levels were made (GpuModel::growing).
bool jointGrown(const float* m) {
    for (int c = 0; c < 3; ++c, m += 4)
        if (m[0] * m[0] + m[1] * m[1] + m[2] * m[2] > 9) return true;  // (an ammunition belt is stretched a little: no matter)
    return false;
}

// model_vs / model_shadow_vs (one block layout for both, as the HLSL twin's cbuffer).
struct ModelVU {
    float viewProj[16];
    float model[16];
    float sun[4] = {};    // model_shadow_vs: towards the sun
    float plane[4] = {};  // model_shadow_vs: ground plane
    float skin[4] = {-1, 0, 0, 0};  // x = first palette entry, < 0 = not skinned
    float drive[4] = {};            // running gear (render3d/model_drive.hpp): 1 = on, odometer px, spin radians
};
using ShadowVU = ModelVU;

// The model vertex layout (both pipelines + the shadow depth pipeline).
struct VertexLayout {
    SDL_GPUVertexBufferDescription vbd{0, sizeof(PackedVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute at[10] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(PackedVertex, pos)},
                                    {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_SHORT4_NORM, offsetof(PackedVertex, nrm)},
                                    {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(PackedVertex, uv)},
                                    {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(PackedVertex, rgba)},
                                    {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, offsetof(PackedVertex, params)},
                                    {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF2, offsetof(PackedVertex, pbr)},
                                    {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(PackedVertex, joint)},
                                    {7, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(PackedVertex, weight)},
                                    {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, offsetof(PackedVertex, part)},
                                    {9, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(PackedVertex, partB)}};
    SDL_GPUVertexInputState state() const { return {&vbd, 1, at, 10}; }
};
struct ModelFU {
    float house[4];
    float sunDir[4];
    float light[4];
    float fogColor[4];
    float fog[4];
    float map[4];
    float lightVP[16];
    float shadow[4];
    float walk[4];      // walkable cells: x0, z0 of the footprint's top-left cell, cell mask, min height
    float walkMode[4];  // x: 0 everything, 1 all but the walkable cells' parts, 2 only them
    float gplane[4];    // the model's ground plane (Realistic grade: the sand dust over its foot)
    float dust[4];      // x = 1 / the foot band's height (px; 0 = none), y = the dust's share
    float ps1amb[4];    // PS1 disc models: rgb = the house ambient (GTE back colour / 4096), w = 1 on
};

std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

std::string underscored(std::string s) {
    for (char& c : s)
        if (c == ' ') c = '_';
    return s;
}

// models.ini: [NAME] scale= yaw= y= fit=contain|centre|off x= z= glow=blink anchor.fx_NAME= x y z [size [turret]]
// (docs/3d-models.md "models.ini").
std::map<std::string, GltfAdjust> readAdjust(const fs::path& file) {
    std::map<std::string, GltfAdjust> out;
    std::ifstream in(file);
    formats::skipUtf8Bom(in);
    std::string line, section;
    while (std::getline(in, line)) {
        if (const auto c = line.find_first_of(";#"); c != std::string::npos) line.erase(c);  // comments
        line = trim(line);
        if (line.empty()) continue;
        if (line[0] == '[') {
            section = trim(line.substr(1, line.find(']') - 1));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos || section.empty()) continue;
        const std::string k = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));
        const float v = std::strtof(val.c_str(), nullptr);
        GltfAdjust& a = out[section];
        if (k == "scale") a.scale = v;
        else if (k == "yaw") a.yawDeg = v;
        else if (k == "y") a.y = v;
        else if (k == "x") a.x = v;
        else if (k == "z") a.z = v;
        else if (k == "shrink") a.shrink = v != 0;
        else if (k == "glow") a.glowBlink = val == "blink" ? 1 : val == "pulse" ? 2 : 0;
        else if (k == "fit") {
            a.fit = val == "off" || val == "none" ? GltfAdjust::Fit::Off
                    : val == "centre" || val == "center" ? GltfAdjust::Fit::Centre
                                                         : GltfAdjust::Fit::Contain;
        } else if (k.rfind("anchor.", 0) == 0 && k.size() > 7) {
            GltfAdjust::Anchor an;
            an.name = k.substr(7);
            for (char& c : an.name) c = char(std::tolower(static_cast<unsigned char>(c)));
            char flag[16] = {};
            const int n = std::sscanf(val.c_str(), "%f %f %f %f %15s", &an.pos[0], &an.pos[1], &an.pos[2], &an.size, flag);
            an.onTurret = n >= 5 && std::string_view(flag) == "turret";
            if (n >= 3) a.anchors.push_back(an);
            else SDL_Log("3D models: models.ini [%s] %s: wants x y z [size [turret]]", section.c_str(), k.c_str());
        }
    }
    return out;
}

// Ground plan of a model (x / z bounds of its body, turret and house parts), world px.
bool planBounds(const formats::Model3D& m, float& x0, float& z0, float& x1, float& z1) {
    x0 = z0 = 1e30f;
    x1 = z1 = -1e30f;
    for (const auto* part : {&m.body, &m.turret, &m.house})
        for (std::size_t i = 0; i < part->corners(); ++i) {
            const float* v = part->pos(i);
            x0 = std::min(x0, v[0]);
            x1 = std::max(x1, v[0]);
            z0 = std::min(z0, v[2]);
            z1 = std::max(z1, v[2]);
        }
    return x1 >= x0;
}

// The corner of the bounding box can be empty, or even part of another
// foundation. Pick a cell on the levelled pad itself (4 by 4, row major).
constexpr int foundationCell(std::uint32_t mask) {
    mask &= 0xffffu;
    return mask ? std::countr_zero(mask) : -1;
}
static_assert(foundationCell(0x7772) == 1);  // the heavy factory leaves the top-left corner free
static_assert(foundationCell(0x330) == 4 && foundationCell(0x777) == 0 && foundationCell(0) == -1);

// The centre of a building's occupied cells (tilesOccupiedAll): the glTF building models' origin,
// in px from the template's top-left; and the occupied cells' bounding box.
void footprintOrigin(const formats::BuildingTemplate& t, float& ox, float& oz, int& cx0, int& cy0, int& cx1, int& cy1) {
    const int fw = std::max(1, int(t.artWidth) / 32), fh = std::max(1, int(t.artHeight) / 32);
    int n = 0, sx = 0, sy = 0;
    cx0 = cy0 = 4;
    cx1 = cy1 = -1;
    for (int k = 0; k < 16; ++k)
        if (t.tilesOccupiedAll & (1u << k)) {
            ++n, sx += k % 4, sy += k / 4;
            cx0 = std::min(cx0, k % 4);
            cy0 = std::min(cy0, k / 4);
            cx1 = std::max(cx1, k % 4);
            cy1 = std::max(cy1, k / 4);
        }
    if (!n) {
        cx0 = cy0 = 0;
        cx1 = fw - 1;
        cy1 = fh - 1;
    }
    ox = n ? (float(sx) / float(n) + 0.5f) * 32 : float(fw) * 16;
    oz = n ? (float(sy) / float(n) + 0.5f) * 32 : float(fh) * 16;
}

// Moves a building model so that it stands on its template's occupied cells (docs/3d-models.md
// "Placement"): the redesigned models are authored so that their 45-degree 2D render lands on the
// original sprite, which can put parts of them outside the footprint in 3D (the refinery's drums
// stand ~0.4 tiles north of its cells). Contain / Centre also scale a model down that would still
// reach past the cells' box or into one of its unoccupied cells (GltfAdjust::shrink), so adjacent
// buildings never intersect. Returns the shift (px, of the plan centre) and the scale.
// The plan similarity p' = (s x + tx, s y, s z + tz) applied to every vertex, pose, the skeleton's place matrix, the
// turret pivot and the anchors.
void applyFit(formats::Model3D& m, float s, float tx, float tz) {
    if (s == 1 && tx == 0 && tz == 0) return;
    auto apply = [&](float* p) {
        p[0] = s * p[0] + tx;
        p[1] = s * p[1];
        p[2] = s * p[2] + tz;
    };
    for (auto* part : {&m.body, &m.turret, &m.shadow, &m.house, &m.lodBody, &m.lodTurret, &m.lodHouse})
        for (auto& v : part->tris) apply(v.pos);
    for (auto& part : m.bodyPoses)
        for (auto& v : part.tris) apply(v.pos);
    float* pl = m.skeleton.place;  // place = S * place (column-major: rows 0..2 of every column)
    for (int c = 0; c < 4; ++c) {
        pl[c * 4 + 0] = s * pl[c * 4 + 0] + tx * pl[c * 4 + 3];
        pl[c * 4 + 1] = s * pl[c * 4 + 1];
        pl[c * 4 + 2] = s * pl[c * 4 + 2] + tz * pl[c * 4 + 3];
    }
    apply(m.turretPivot);
    for (auto& an : m.anchors) apply(an.pos);
}

// fit[3] (optional) = the similarity applied (scale, tx, tz): a damaged variant takes the same one.
void fitToFootprint(formats::Model3D& m, const formats::BuildingTemplate& t, const GltfAdjust& a, float& dx, float& dz,
                    float& scale, float* fit = nullptr) {
    if (fit) fit[0] = 1, fit[1] = 0, fit[2] = 0;
    dx = a.x * 32;
    dz = a.z * 32;
    scale = 1;
    float cx = 0, cz = 0;  // the scale's centre (plan centre)
    float x0, z0, x1, z1;
    if (a.fit != GltfAdjust::Fit::Off && planBounds(m, x0, z0, x1, z1)) {
        float ox, oz;
        int cx0, cy0, cx1, cy1;
        footprintOrigin(t, ox, oz, cx0, cy0, cx1, cy1);
        // The cells' box relative to the origin.
        const float f[4] = {float(cx0 * 32) - ox, float((cx1 + 1) * 32) - ox, float(cy0 * 32) - oz, float((cy1 + 1) * 32) - oz};
        constexpr float kSlack = 0.5f;  // px: overhangs below half a pixel stay
        auto axis = [&](float lo, float hi, float f0, float f1) {
            if (a.fit == GltfAdjust::Fit::Centre || hi - lo > f1 - f0) return 0.5f * (f0 + f1) - 0.5f * (lo + hi);
            if (lo < f0 - kSlack) return f0 - lo;
            if (hi > f1 + kSlack) return f1 - hi;
            return 0.0f;
        };
        cx = 0.5f * (x0 + x1);
        cz = 0.5f * (z0 + z1);
        if (a.shrink) {
            // Parts more than kLow px above the ground must stay out of the unoccupied cells of the
            // box (deeper than kTol: they may touch the edge), and nothing may stick out of the box
            // by more than kTol. The largest scale (steps of 0.5 %) that achieves both.
            constexpr float kTol = 1.0f, kLow = 2.0f;
            std::uint32_t freeMask = 0;
            for (int y = cy0; y <= cy1; ++y)
                for (int x = cx0; x <= cx1; ++x)
                    if (!(t.tilesOccupiedAll & (1u << (y * 4 + x)))) freeMask |= 1u << (y * 4 + x);
            std::vector<float> tall;  // x, y, z of the parts that must keep out of free cells
            if (freeMask)
                for (const auto* part : {&m.body, &m.turret, &m.house})
                    for (const auto& v : part->tris)
                        if (v.pos[1] > kLow) tall.insert(tall.end(), {v.pos[0], v.pos[1], v.pos[2]});
            auto fits = [&](float s) {
                const float lx = cx + s * (x0 - cx), hx = cx + s * (x1 - cx), lz = cz + s * (z0 - cz), hz = cz + s * (z1 - cz);
                if (hx - lx > f[1] - f[0] + 2 * kTol || hz - lz > f[3] - f[2] + 2 * kTol) return false;
                const float sx = axis(lx, hx, f[0], f[1]), sz = axis(lz, hz, f[2], f[3]);
                for (std::size_t i = 0; i + 2 < tall.size(); i += 3) {
                    if (tall[i + 1] * s <= kLow) continue;
                    const float px = cx + s * (tall[i] - cx) + sx + ox, pz = cz + s * (tall[i + 2] - cz) + sz + oz;  // art box px
                    const int gx = int(std::floor(px / 32)), gz = int(std::floor(pz / 32));
                    if (gx < 0 || gz < 0 || gx > 3 || gz > 3 || !(freeMask & (1u << (gz * 4 + gx)))) continue;
                    const float ix = px - float(gx * 32), iz = pz - float(gz * 32);
                    if (std::min({ix, 32 - ix, iz, 32 - iz}) > kTol) return false;
                }
                return true;
            };
            while (scale > 0.6f && !fits(scale)) scale -= 0.005f;
            scale = std::max(scale, 0.6f);
        }
        dx += axis(cx + scale * (x0 - cx), cx + scale * (x1 - cx), f[0], f[1]);
        dz += axis(cz + scale * (z0 - cz), cz + scale * (z1 - cz), f[2], f[3]);
    }
    if (dx == 0 && dz == 0 && scale == 1) return;
    // p' = c + s (p - c) + d in plan, y' = s y: one similarity for the vertices, the poses, the
    // skeleton's place matrix (the palette follows the moved vertices), the turret pivot and anchors.
    const float s = scale, tx = cx * (1 - s) + dx, tz = cz * (1 - s) + dz;
    if (fit) fit[0] = s, fit[1] = tx, fit[2] = tz;
    applyFit(m, s, tx, tz);
}

// D2K_MODEL_FIT_REPORT=1: per building model, how far its geometry reaches past its occupied cells
// (px, per side; "tall" = only parts more than 2 px above the ground) and the height of anything
// standing on a cell of the art box the building does not occupy.
void footprintReport(const formats::Model3D& m, const formats::BuildingTemplate& t, const std::string& key) {
    float ox, oz;
    int cx0, cy0, cx1, cy1;
    footprintOrigin(t, ox, oz, cx0, cy0, cx1, cy1);
    const float f[4] = {float(cx0 * 32) - ox, float((cx1 + 1) * 32) - ox, float(cy0 * 32) - oz, float((cy1 + 1) * 32) - oz};
    float all[4] = {0, 0, 0, 0}, tall[4] = {0, 0, 0, 0};  // W E N S
    float freeTop = 0;
    for (const auto* part : {&m.body, &m.turret, &m.house})
        for (const auto& v : part->tris) {
            const float o[4] = {f[0] - v.pos[0], v.pos[0] - f[1], f[2] - v.pos[2], v.pos[2] - f[3]};
            for (int k = 0; k < 4; ++k) {
                all[k] = std::max(all[k], o[k]);
                if (v.pos[1] > 2) tall[k] = std::max(tall[k], o[k]);
            }
            const int cx = int(std::floor((v.pos[0] + ox) / 32)), cy = int(std::floor((v.pos[2] + oz) / 32));
            if (cx >= cx0 && cy >= cy0 && cx <= cx1 && cy <= cy1 && !(t.tilesOccupiedAll & (1u << (cy * 4 + cx))) && v.pos[1] > 2) {
                const float ix = v.pos[0] + ox - float(cx * 32), iz = v.pos[2] + oz - float(cy * 32);
                freeTop = std::max(freeTop, std::min({ix, 32 - ix, iz, 32 - iz}));
            }
        }
    SDL_Log("3D models: fit %-28s cells %dx%d mask %04x solid %04x  over W/E/N/S %5.1f %5.1f %5.1f %5.1f  tall %5.1f %5.1f %5.1f %5.1f  free-cell depth %.1f",
            key.c_str(), cx1 - cx0 + 1, cy1 - cy0 + 1, unsigned(t.tilesOccupiedAll), unsigned(t.tilesOccupiedSolid), double(all[0]), double(all[1]), double(all[2]),
            double(all[3]), double(tall[0]), double(tall[1]), double(tall[2]), double(tall[3]), double(freeTop));
}

// Column-major helpers (math3d.hpp layout).
Mat4 translate(float x, float y, float z) {
    Mat4 m;
    m.m[12] = x;
    m.m[13] = y;
    m.m[14] = z;
    return m;
}
// Turn by `a` radians clockwise as seen from above (x east, z south): north -> east.
Mat4 yawM(float a) {
    const float c = std::cos(a), s = std::sin(a);
    Mat4 m;
    m.m[0] = c;   // x' = c x - s z
    m.m[2] = s;   // z' = s x + c z
    m.m[8] = -s;
    m.m[10] = c;
    return m;
}
// Pitch about the model's x axis (east at facing 0): + lifts the nose (-z, north at facing 0).
Mat4 pitchM(float a) {
    const float c = std::cos(a), s = std::sin(a);
    Mat4 m;
    m.m[5] = c;   // y' = c y - s z
    m.m[6] = s;   // z' = s y + c z
    m.m[9] = -s;
    m.m[10] = c;
    return m;
}
// Roll about the model's z axis (the hull's long axis): + lowers the right side (+x).
Mat4 rollM(float a) {
    const float c = std::cos(a), s = std::sin(-a);
    Mat4 m;
    m.m[0] = c;   // x' = c x - s y
    m.m[1] = s;   // y' = s x + c y
    m.m[4] = -s;
    m.m[5] = c;
    return m;
}
Mat4 scaleY(float k) {
    Mat4 m;
    m.m[5] = k;
    return m;
}
Mat4 scaleXYZ(float x, float y, float z) {
    Mat4 m;
    m.m[0] = x;
    m.m[5] = y;
    m.m[10] = z;
    return m;
}
// Squashed by k towards the height y0 (a building's shadow caster during its build-up).
// D2K_BUILDING_DEATH_FADE=0 (A/B): the old pop at the removal tick.
bool deathFadeOff() {
    static const bool off = [] { const char* e = std::getenv("D2K_BUILDING_DEATH_FADE"); return e && *e == '0'; }();
    return off;
}
Mat4 squashAbove(float y0, float k) {
    if (k >= 1) return Mat4{};
    return translate(0, y0, 0) * scaleY(k) * translate(0, -y0, 0);
}
// Rotation taking +y to the unit vector n (ground slope).
Mat4 tiltTo(const Vec3& n) {
    const Vec3 up{0, 1, 0};
    const Vec3 ax = cross(up, n);
    const float s = length(ax), c = n.y;
    Mat4 m;
    if (s < 1e-5f) return m;
    const Vec3 k = ax * (1.0f / s);
    const float t = 1 - c;
    // Rodrigues, column-major: m[col*4 + row].
    m.m[0] = c + k.x * k.x * t;
    m.m[1] = k.y * k.x * t + k.z * s;
    m.m[2] = k.z * k.x * t - k.y * s;
    m.m[4] = k.x * k.y * t - k.z * s;
    m.m[5] = c + k.y * k.y * t;
    m.m[6] = k.z * k.y * t + k.x * s;
    m.m[8] = k.x * k.z * t + k.y * s;
    m.m[9] = k.y * k.z * t - k.x * s;
    m.m[10] = c + k.z * k.z * t;
    return m;
}
// Rotation by `a` radians about the unit axis k (Rodrigues, column-major).
Mat4 axisAngleM(const Vec3& k, float a) {
    const float c = std::cos(a), s = std::sin(a), t = 1 - c;
    Mat4 m;
    m.m[0] = c + k.x * k.x * t;
    m.m[1] = k.y * k.x * t + k.z * s;
    m.m[2] = k.z * k.x * t - k.y * s;
    m.m[4] = k.x * k.y * t - k.z * s;
    m.m[5] = c + k.y * k.y * t;
    m.m[6] = k.z * k.y * t + k.x * s;
    m.m[8] = k.x * k.z * t + k.y * s;
    m.m[9] = k.y * k.z * t - k.x * s;
    m.m[10] = c + k.z * k.z * t;
    return m;
}
float facingAngle(int facing) { return float(facing & 31) * (kTwoPi / 32); }
float facingAngle(float facing) { return facing * (kTwoPi / 32); }

// D2K_FRAME_LOG (docs/performance.md): the triangles and vertices of the models in one pass, as counts.
struct GeometryCount {
    const char *tris, *verts;
    std::uint64_t t = 0, v = 0;
    ~GeometryCount() {
        if (!render::FrameProbe::get().on) return;
        render::FrameProbe::get().add(tris, t * 1000000);
        render::FrameProbe::get().add(verts, v * 1000000);
    }
};

}  // namespace

ModelRenderer::ModelRenderer(const formats::Templates& t, const formats::HouseColours& colours)
    : t_(t), colours_(colours), unitModel_(formats::kMaxUnitTypes, -1), buildingModel_(formats::kMaxBuildingTypes, -1), buildingDamaged_(formats::kMaxBuildingTypes, -1) {
    // Infantry poses blend between the original frames (models.hpp smoothAnim_); D2K_MODERN_ANIM=0 = the
    // original's steps (one pose per 2D frame).
    if (const char* e = std::getenv("D2K_MODERN_ANIM")) smoothAnim_ = e[0] != '0';
    if (const char* e = std::getenv("D2K_INFANTRY_GAIT")) gaitOn_ = e[0] != '0';
    // D2K_ANIM_OFF=1: every model in its rest pose (A/B measurements of the skinning cost).
    if (const char* e = std::getenv("D2K_ANIM_OFF")) animOff_ = e[0] == '1';
    // D2K_BUILDING_LIFE_OFF=1: no building life (docs/3d-mode.md "Building life").
    if (const char* e = std::getenv("D2K_BUILDING_LIFE_OFF")) lifeOff_ = e[0] == '1';
    // Reimagined models: D2K_MODEL_LOD=px (simplified-version threshold), D2K_PBR="normal green spec env ao"
    // (model_pbr_fs strengths, 1 = as authored; green -1 flips the normal map's y).
    if (const char* e = std::getenv("D2K_MODEL_LOD")) lodPxPerTile_ = std::strtof(e, nullptr);
    if (const char* e = std::getenv("D2K_PBR"))
        std::sscanf(e, "%f %f %f %f %f", &pbrK_[0], &pbrK_[1], &pbrK_[2], &pbrK_[3], &pbrK_[4]);
}

void ModelRenderer::account() {
    std::int64_t geom = 0, img = 0;
    auto part = [&](const formats::MeshPart& p) {
        geom += std::int64_t(p.tris.capacity() * sizeof(formats::MeshVertex) + p.slimPos.capacity() * sizeof(float));
    };
    for (const auto& m : models_) {
        for (const auto* p : {&m.body, &m.turret, &m.shadow, &m.house, &m.lodBody, &m.lodTurret, &m.lodHouse}) part(*p);
        for (const auto& p : m.bodyPoses) part(p);
        img += std::int64_t((m.texture.capacity() + m.pbrTexture.capacity() + m.normalTexture.capacity()) * 4);
        img += std::int64_t(m.colorTex.data.capacity() + m.pbrTex.data.capacity() + m.nrmTex.data.capacity());
        for (const auto& l : m.levels) img += std::int64_t(l.colorTex.data.capacity() + l.pbrTex.data.capacity() + l.nrmTex.data.capacity());
    }
    using render::mem::Cat;
    render::mem::add(Cat::ModelCpuGeometry, geom - countedCpuGeom_);
    render::mem::add(Cat::ModelCpuImages, img - countedCpuImg_);
    render::mem::add(Cat::ModelGpuTextures, gpuTexBytes_ - countedGpuTex_);
    render::mem::add(Cat::ModelGpuBuffers, gpuBufBytes_ - countedGpuBuf_);
    countedCpuGeom_ = geom;
    countedCpuImg_ = img;
    countedGpuTex_ = gpuTexBytes_;
    countedGpuBuf_ = gpuBufBytes_;
}

ModelRenderer::~ModelRenderer() {
    sharper_.reset();
    batch_.reset();  // (stops and waits for the worker)
    render::mem::add(render::mem::Cat::Poses, -countedPoses_);
    releaseGpu();
    models_.clear();
    account();
    if (dev_) {
        if (meshPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, meshPipe_);
        if (shadowPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, shadowPipe_);
        if (projShadowPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, projShadowPipe_);
        if (depthPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, depthPipe_);
        if (viewDepthPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, viewDepthPipe_);
        if (walkPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, walkPipe_);
        if (meshOpaquePipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, meshOpaquePipe_);
        for (SDL_GPUGraphicsPipeline* p : {pbrPipe_, pbrOpaquePipe_, pbrWalkPipe_, silPipe_, meshShellPipe_, pbrShellPipe_, meshSolidPipe_, pbrSolidPipe_, depthShellPipe_,
                                           viewDepthShellPipe_, walkShellPipe_, pbrWalkShellPipe_})
            if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
        if (nearest_) SDL_ReleaseGPUSampler(dev_, nearest_);
        if (linear_) SDL_ReleaseGPUSampler(dev_, linear_);
        if (white_) SDL_ReleaseGPUTexture(dev_, white_);
    }
}

void ModelRenderer::releaseGpu() {
    if (!dev_) return;
    for (auto& g : gpu_) {
        for (SDL_GPUTexture* t : {g.tex, g.pbrTex, g.nrmTex})
            if (t) SDL_ReleaseGPUTexture(dev_, t);
        for (auto& l : g.levels)
            for (SDL_GPUTexture* t : {l.tex, l.pbrTex, l.nrmTex})
                if (t) SDL_ReleaseGPUTexture(dev_, t);
    }
    gpu_.clear();
    levelMemory_.clear();
    hangPair_.clear();
    for (const Page& pg : pages_)
        for (SDL_GPUBuffer* b : {pg.vb, pg.ib})
            if (b) SDL_ReleaseGPUBuffer(dev_, b);
    pages_.clear();
    if (palette_) SDL_ReleaseGPUBuffer(dev_, palette_);
    if (paletteTb_) SDL_ReleaseGPUTransferBuffer(dev_, paletteTb_);
    lightFallback_.release();
    palette_ = nullptr;
    paletteTb_ = nullptr;
    paletteCap_ = 0;
    uploadedModels_ = 0;
    gpuTexBytes_ = gpuBufBytes_ = 0;
    account();
}

int ModelRenderer::unitModels() const {
    return int(std::count_if(unitModel_.begin(), unitModel_.end(), [](int i) { return i >= 0; }));
}
int ModelRenderer::buildingModels() const {
    return int(std::count_if(buildingModel_.begin(), buildingModel_.end(), [](int i) { return i >= 0; }));
}
// A pending type (in the pack, not read yet) counts when it is read before the next draw (loadPending), not when it is
// read in the background (stream): its billboard stands in.
bool ModelRenderer::spriteInfantry(int type) const {
    return infantrySprites_ && type >= 0 && type < formats::kMaxUnitTypes && t_.bin.units[type].isInfantry != 0;
}
bool ModelRenderer::hasUnitModel(int type) const {
    return active() && type >= 0 && type < int(unitModel_.size()) && !spriteInfantry(type) &&
           (unitModel_[std::size_t(type)] >= 0 ||
            (!streaming_ && std::size_t(type) < unitPending_.size() && unitPending_[std::size_t(type)]));
}
bool ModelRenderer::modelComing(bool building, int type) const {
    const auto& pending = building ? bldPending_ : unitPending_;
    return streaming_ && active() && type >= 0 && std::size_t(type) < pending.size() && pending[std::size_t(type)] &&
           (building || !spriteInfantry(type));
}
bool ModelRenderer::unitTrackContact(int type, TrackContact& out) const {
    if (!active() || type < 0 || type >= int(unitModel_.size())) return false;
    const int m = unitModel_[std::size_t(type)];
    return m >= 0 && std::size_t(m) < contacts_.size() && trackContactFromGear(contacts_[std::size_t(m)], out);
}
bool ModelRenderer::hasBuildingModel(int type) const {
    return active() && type >= 0 && type < int(buildingModel_.size()) &&
           (buildingModel_[std::size_t(type)] >= 0 ||
            (!streaming_ && std::size_t(type) < bldPending_.size() && bldPending_[std::size_t(type)]));
}
int ModelRenderer::buildingGlowBlink(int type) const {
    if (!hasBuildingModel(type)) return 0;
    const std::size_t m = std::size_t(buildingModel_[std::size_t(type)]);
    return m < glowBlink_.size() ? glowBlink_[m] : 0;
}

// The built-in model pack "new": assets/models (our own procedural models, tools/models/), found
// next to the executable / in the .app's Resources (SDL_GetBasePath and up to 5 parents) or under
// the working directory. Layout: unit/*.glb, building/*.glb, models.ini.
static std::string builtInModelsDir() {
    auto ok = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_directory(p / "unit", ec) || fs::is_directory(p / "building", ec);
    };
    if (const char* base = SDL_GetBasePath()) {
        fs::path p(base);
        for (int up = 0; up < 6 && !p.empty(); ++up) {
            if (ok(p / "assets" / "models")) return (p / "assets" / "models").string();
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    std::error_code ec;
    const fs::path c = fs::current_path(ec) / "assets" / "models";
    return ok(c) ? c.string() : std::string();
}

float ModelRenderer::unitModelHeight(int type) const {
    if (!hasUnitModel(type)) return -1;
    const int m = unitModel_[std::size_t(type)];
    if (m < 0 || m >= int(modelTop_.size())) return -1;
    // (Infantry size: as drawn - unitPlacement grows the soldier about his feet.)
    return modelTop_[std::size_t(m)] * (t_.bin.units[type].isInfantry ? infantryScale_ : 1.0f);
}
float ModelRenderer::buildingModelHeight(int type) const {
    if (!hasBuildingModel(type)) return -1;
    const int m = buildingModel_[std::size_t(type)];
    return m >= 0 && m < int(modelTop_.size()) ? modelTop_[std::size_t(m)] : -1;
}

std::vector<std::string> ModelRenderer::availablePacks() {
    std::vector<std::string> names;
    const bool builtIn = !builtInModelsDir().empty();
    for (const auto& d : render::ArtPack::searchDirs()) {
        std::error_code ec;
        formats::forEachDirEntry(d, [&](const fs::directory_entry& e) {
            if (e.is_directory(ec) && fs::is_directory(e.path() / "models", ec)) names.push_back(e.path().filename().string());
        });
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    // The Reimagined pack only overlays another pack (setOverlayPack): not a choice of its own.
    names.erase(std::remove(names.begin(), names.end(), std::string(kReimaginedPack)), names.end());
    names.erase(std::remove(names.begin(), names.end(), std::string(kPreviousPack)), names.end());  // (also an overlay)
    if (builtIn && std::find(names.begin(), names.end(), kBuiltInPack) == names.end())
        names.insert(names.begin(), kBuiltInPack);
    return names;
}

std::string ModelRenderer::packPath(const std::string& name) {
    for (const auto& d : render::ArtPack::searchDirs()) {
        std::error_code ec;
        if (!name.empty() && fs::is_directory(fs::path(d) / name / "models", ec)) return (fs::path(d) / name).string();
    }
    if (name == kBuiltInPack) return builtInModelsDir();
    if (name.empty()) {  // the OpenD2K 3D art pack (models + redesigned frames) before the built-in models
        if (const std::string full = render::ArtPack::threeDPack(); !full.empty()) return packPath(full);
        const auto all = availablePacks();
        if (!all.empty()) return packPath(all.front());
    }
    return {};
}

bool ModelRenderer::load(Source s, const std::string& ps1Image, const std::string& packDir) {
    sharper_.reset();
    staged_.reset();
    batch_.reset();
    releaseGpu();
    origin_.clear();
    models_.clear();
    modelTop_.clear();
    decks_.clear();
    roofs_.clear();
    anim_.clear();
    infantryYaw_.clear();
    glowBlink_.clear();
    poses_.clear();
    frameSlots_.clear();
    dockTip_.clear();
    assembly_.clear();
    siteKit_ = -1;
    workshop_.clear();
    serviceRigs_.clear();
    serviceBays_.clear();
    serviceOffsets_.clear();
    surfaces_.clear();
    modules_.clear();
    bays_.clear();
    orders_.clear();
    departures_.clear();
    factoryWorld_ = nullptr;
    wheels_.clear();
    pickBoxes_.clear();
    fitted_.clear();
    fit_.clear();
    crateModel_ = -1;
    loadedFiles_.clear();
    pre_.clear();
    std::fill(unitModel_.begin(), unitModel_.end(), -1);
    std::fill(buildingModel_.begin(), buildingModel_.end(), -1);
    std::fill(buildingDamaged_.begin(), buildingDamaged_.end(), -1);
    empBarracks_ = {-1, -1};
    empTried_ = false;
    empTank_ = {kEmperorHouse};
    unitPending_.assign(formats::kMaxUnitTypes, 0);
    bldPending_.assign(formats::kMaxBuildingTypes, 0);
    source_ = s;
    if (s == Source::Sprites) return true;
    std::vector<std::string> unitKey(formats::kMaxUnitTypes), bldName(formats::kMaxBuildingTypes),
        bldGroup(formats::kMaxBuildingTypes);
    for (int i = 0; i < formats::kMaxUnitTypes; ++i) {
        const int g = t_.bin.units[i].unitGroup;
        if (g >= 0 && g < formats::kMaxUnitTypes) unitKey[std::size_t(i)] = t_.bin.unitGroupNames[g];
    }
    for (int i = 0; i < formats::kMaxBuildingTypes; ++i) {
        bldName[std::size_t(i)] = t_.bin.buildingNames[i];
        const int g = t_.bin.buildings[i].buildingGroup;
        if (g >= 0 && g < formats::kMaxBuildingTypes) bldGroup[std::size_t(i)] = t_.bin.buildingGroupNames[g];
    }
    // A community campaign's Templates.bin (setModelKeys): the matching base type's name / group;
    // both empty = its own art, no model.
    std::vector<std::string> unitName(formats::kMaxUnitTypes);
    for (int i = 0; i < formats::kMaxUnitTypes; ++i) unitName[std::size_t(i)] = t_.bin.unitNames[i];
    int keyed = 0, own = 0;
    for (std::size_t i = 0; i < keyUnitName_.size() && i < keyUnitGroup_.size() && i < unitName.size(); ++i) {
        keyed += (keyUnitName_[i] != unitName[i] || keyUnitGroup_[i] != unitKey[i]) && i < t_.bin.unitCount;
        own += keyUnitName_[i].empty() && keyUnitGroup_[i].empty() && i < t_.bin.unitCount;
        unitName[i] = keyUnitName_[i];
        unitKey[i] = keyUnitGroup_[i];
    }
    for (std::size_t i = 0; i < keyBldName_.size() && i < keyBldGroup_.size() && i < bldName.size(); ++i) {
        keyed += (keyBldName_[i] != bldName[i] || keyBldGroup_[i] != bldGroup[i]) && i < t_.bin.buildingCount;
        own += keyBldName_[i].empty() && keyBldGroup_[i].empty() && i < t_.bin.buildingCount;
        bldName[i] = keyBldName_[i];
        bldGroup[i] = keyBldGroup_[i];
    }
    if (keyed)
        SDL_Log("3D models: campaign templates - %d types looked up by their base type, %d with the campaign's own art (no model)",
                keyed - own, own);
    if (s == Source::Ps1) {
        formats::ps1::Disc disc;
        std::string err;
        if (ps1Image.empty() || !disc.open(ps1Image)) {
            SDL_Log("3D models: no PS1 disc image (%s)", ps1Image.empty() ? "not set" : disc.error().c_str());
            return false;
        }
        if (!formats::ps1::loadModels(disc, models_, err)) {
            SDL_Log("3D models: PS1 disc: %s", err.c_str());
            models_.clear();
            return false;
        }
        auto find = [&](const std::string& n) {
            for (std::size_t i = 0; i < models_.size(); ++i)
                if (models_[i].name == n) return int(i);
            return -1;
        };
        for (int i = 0; i < formats::kMaxUnitTypes; ++i) {
            const auto& key = unitKey[std::size_t(i)];
            if (key.empty()) continue;
            // This optional unit has no counterpart on the disc. Use its small built-in model.
            unitModel_[std::size_t(i)] = key == "IMPERIAL_GUARD_TANK" ? getModel("unit", key)
                                                                      : find(formats::ps1::modelForUnit(key));
        }
        for (int i = 0; i < formats::kMaxBuildingTypes; ++i)
            if (!bldGroup[std::size_t(i)].empty())
                buildingModel_[std::size_t(i)] = find(formats::ps1::modelForBuilding(bldName[std::size_t(i)], bldGroup[std::size_t(i)]));
        for (int f = 0; f < 16; ++f) ps1Wall_[std::size_t(f)] = find("wall_f" + std::to_string(f));
    } else {
        // glTF pack: the files are resolved now, read only for the types this game wants (setWanted: the
        // types on the map and the houses in play; everything without it); the others are read the
        // first time one of them shows up (loadPending, docs/memory.md).
        std::error_code ec0;  // art packs: <pack>/models/...; the built-in pack: assets/models/...
        packDir_ = packDir;
        root_ = (fs::is_directory(fs::path(packDir) / "models", ec0) ? fs::path(packDir) / "models" : fs::path(packDir)).string();
        baseAdjust_ = readAdjust(fs::path(packDir) / "models.ini");
        // The Reimagined overlay pack (setOverlayPack): its file of a key wins; its models.ini section too,
        // else the main pack's (the same design: same anchors / fit).
        overlayRoot_ = overlayDir_.empty() ? std::string() : (fs::path(overlayDir_) / "models").string();
        overlayAdjust_ = overlayDir_.empty() ? std::map<std::string, GltfAdjust>{} : readAdjust(fs::path(overlayDir_) / "models.ini");
        overlayModels_ = 0;
        // The previous models (setPreviousPack): its main-pack part always, its Reimagined part only over an overlay.
        prevRoot_.clear(), prevOverlayRoot_.clear(), prevAdjust_.clear(), prevOverlayAdjust_.clear(), prevBaseOnly_.clear();
        previousModels_ = 0;
        if (!previousDir_.empty()) {
            const fs::path pd(previousDir_);
            if (fs::is_directory(pd / "models", ec0)) prevRoot_ = (pd / "models").string(), prevAdjust_ = readAdjust(pd / "models.ini");
            if (!overlayRoot_.empty() && fs::is_directory(pd / "reimagined" / "models", ec0)) {
                prevOverlayRoot_ = (pd / "reimagined" / "models").string();
                prevOverlayAdjust_ = readAdjust(pd / "reimagined" / "models.ini");
                std::ifstream bo(pd / "reimagined" / "base-only.txt");
                for (std::string line; std::getline(bo, line);) {
                    const auto a = line.find_first_not_of(" \t\r"), b = line.find_last_not_of(" \t\r");
                    if (a != std::string::npos && line[a] != ';' && line[a] != '#') prevBaseOnly_.insert(line.substr(a, b - a + 1));
                }
            }
            SDL_Log("3D models: previous models from %s%s", previousDir_.c_str(),
                    prevOverlayRoot_.empty() ? "" : (" (+ " + std::to_string(prevBaseOnly_.size()) + " Reimagined keys back to the main pack)").c_str());
        }
        rUnitName_ = unitName;
        if (!overlayRoot_.empty())
            for (int i = 0; i < int(unitName.size()); ++i)
                if (unitName[i] == "HARKONNEN COMBAT TANK") empTank_.type = i;
        rBldName_ = bldName;
        rBldGroup_ = bldGroup;
        // Reading a .glb (parse + PNG decode + texture compression) is most of the load time: every file
        // the wanted types can ask for is read up front on worker threads, then taken in type order.
        std::vector<std::pair<std::string, std::string>> want;  // (file, adjust key)
        std::set<std::string> seenFiles;
        auto add = [&](const char* kind, const std::string& key) {
            if (key.empty()) return;
            const std::string f = fileFor(kind, key);
            std::error_code ec;
            if (fs::exists(f, ec) && seenFiles.insert(f).second) want.emplace_back(f, key);
        };
        auto hasFile = [&](const char* kind, const std::string& a, const std::string& b) {
            std::error_code ec;
            return (!a.empty() && fs::exists(fileFor(kind, a), ec)) || (!b.empty() && fs::exists(fileFor(kind, b), ec));
        };
        // Both Fremen use the same art, but the visible variant has a different group.
        // Prefer either explicit model and leave a campaign's empty keys alone. Resolve
        // before read-ahead so a unit first seen later uses the same cached model.
        for (std::size_t i = 0; i < unitKey.size(); ++i)
            if (unitName[i] == "FR NON STEALTH" && unitKey[i] == "NSFREMEN" &&
                !hasFile("unit", underscored(unitName[i]), unitKey[i]))
                unitKey[i] = "FREMEN";
        rUnitKey_ = unitKey;
        for (int i = 0; i < formats::kMaxUnitTypes; ++i)
            if (wantedUnit(i)) {
                add("unit", underscored(unitName[std::size_t(i)]));
                add("unit", unitKey[std::size_t(i)]);
            }
        for (int i = 0; i < formats::kMaxBuildingTypes; ++i)
            if (wantedBuilding(i)) {
                add("building", underscored(bldName[std::size_t(i)]));
                add("building", bldGroup[std::size_t(i)]);
            }
        addDamaged(want);
        readAhead(want);
        for (int i = 0; i < formats::kMaxUnitTypes; ++i) {
            if (wantedUnit(i)) resolveUnit(i);
            else if (!part_ && (!sheet_ || machineryOnly_)) {
                if (machineryOnly_) {
                    if (i >= t_.bin.unitCount || t_.bin.units[i].isInfantry) continue;
                    const auto group = t_.bin.units[i].prereq1BuildingGroup;
                    if (group != t_.bin.groupIds[game::group_ids::kLightFactoryQueue] &&
                        group != t_.bin.groupIds[game::group_ids::kHeavyFactoryQueue]) continue;
                }
                unitPending_[std::size_t(i)] = hasFile("unit", underscored(unitName[std::size_t(i)]), unitKey[std::size_t(i)]);
            }
        }
        for (int i = 0; i < formats::kMaxBuildingTypes; ++i) {
            if (wantedBuilding(i)) resolveBuilding(i);
            else if (!part_ && (!sheet_ || machineryOnly_)) {
                if (machineryOnly_) {
                    if (i >= t_.bin.buildingCount) continue;
                    const auto behaviour = t_.bin.buildings[i].specialBehavior;
                    if (behaviour != game::building_behaviour::kLightFactory && behaviour != game::building_behaviour::kHeavyFactory &&
                        behaviour != game::building_behaviour::kRepairPad) continue;
                }
                bldPending_[std::size_t(i)] = hasFile("building", underscored(bldName[std::size_t(i)]), bldGroup[std::size_t(i)]);
            }
        }
        if (!sheet_ && !part_) {
            const std::string cf = fileFor("prop", "CRATE");
            std::error_code ec;
            if (fs::exists(cf, ec)) {
                readAhead({{cf, "CRATE"}});
                crateModel_ = getModel("prop", "CRATE");
            }
        }
        pre_.clear();
    }
    finishModels(0);
    anyPending_ = std::count(unitPending_.begin(), unitPending_.end(), 1) + std::count(bldPending_.begin(), bldPending_.end(), 1) > 0;
    const int pending = int(std::count(unitPending_.begin(), unitPending_.end(), 1) + std::count(bldPending_.begin(), bldPending_.end(), 1));
    SDL_Log("3D models: %s, %d models, %d unit types, %d building types%s%s", s == Source::Ps1 ? "PS1 disc" : packDir.c_str(),
            int(models_.size()), unitModels(), buildingModels(),
            pending ? (" (" + std::to_string(pending) + " more types read when they appear)").c_str() : "",
            previousDir_.empty() ? "" : (", " + std::to_string(previousModels_) + " from the previous models pack").c_str());
    account();
    if (!part_) render::mem::releaseFreeMemory();  // the decoded images (freed once compressed) and the parse buffers
    return !models_.empty() || pending > 0;
}

// The before / after check of a test redesign (docs/3d-models.md "Wind trap redesign (test)"): the Reimagined pack
// may keep the previous version of a model beside the new one, as <pack>/models/<kind>/previous/KEY.glb (+
// KEY_lod1.glb). D2K_MODEL_PREVIOUS=KEY[,KEY...] (or "all") shows those instead; D2K_WINDTRAP_OLD=1 is short for
// D2K_MODEL_PREVIOUS=ATREIDES_WIND_TRAP. A key named there (not "all") without a previous/ file is taken from the
// main pack: the model shown before the Reimagined pack had that key (HARKONNEN_WIND_TRAP). Without the variables
// nothing changes.
static bool wantsPrevious(const std::string& key, bool named = false) {  // named: by its key, not by "all"
    static const std::string list = [] {
        std::string l;
        if (const char* e = std::getenv("D2K_MODEL_PREVIOUS")) l = e;
        if (const char* e = std::getenv("D2K_WINDTRAP_OLD"); e && e[0] == '1') l += ",ATREIDES_WIND_TRAP";
        return "," + l + ",";
    }();
    if (list.size() <= 2) return false;
    return (!named && list.find(",all,") != std::string::npos) || list.find("," + key + ",") != std::string::npos;
}

std::string ModelRenderer::fileFor(const char* kind, const std::string& key) const {
    std::error_code ec;
    if (!overlayRoot_.empty()) {
        // Settings::modelVersion = Previous: the Reimagined model of 0.0.6, or none then (the main pack's / previous).
        if (!prevOverlayRoot_.empty()) {
            if (const fs::path p = fs::path(prevOverlayRoot_) / kind / (key + ".glb"); fs::exists(p, ec)) return p.string();
        }
        const bool baseOnly = !prevOverlayRoot_.empty() && prevBaseOnly_.count(key) > 0;
        if (!baseOnly && wantsPrevious(key)) {
            const fs::path p = fs::path(overlayRoot_) / kind / "previous" / (key + ".glb");
            if (fs::exists(p, ec)) return p.string();
            if (const fs::path m = fs::path(root_) / kind / (key + ".glb"); wantsPrevious(key, true) && fs::exists(m, ec))
                return m.string();
        }
        const fs::path f = fs::path(overlayRoot_) / kind / (key + ".glb");
        if (!baseOnly && fs::exists(f, ec)) return f.string();
    }
    // Settings::modelVersion = Previous: the main pack's model of before (the soldiers of 0.0.5) where the pack has one.
    if (!prevRoot_.empty())
        if (const fs::path p = fs::path(prevRoot_) / kind / (key + ".glb"); fs::exists(p, ec)) return p.string();
    // Decoration props: the chosen pack's models/props first, then every installed pack's (render/decor_assets.hpp).
    if (std::strcmp(kind, "props") == 0) {
        if (!overlayRoot_.empty())
            if (const fs::path f = fs::path(overlayRoot_) / kind / (key + ".glb"); fs::exists(f, ec)) return f.string();
        const std::string f = render::decor::propModelPath(key, root_.empty() ? std::string() : fs::path(root_).parent_path().string());
        if (!f.empty()) return f;
    }
    const fs::path own = fs::path(root_) / kind / (key + ".glb");
    // Older packs have no Guard. Keep it distinct from the ordinary tank with the built-in mesh.
    const bool guard = std::strcmp(kind, "unit") == 0 && key == "IMPERIAL_GUARD_TANK";
    if ((std::strcmp(kind, "prop") == 0 || guard) && (root_.empty() || !fs::exists(own, ec))) {
        const std::string b = builtInModelsDir();
        if (!b.empty()) return (fs::path(b) / kind / (key + ".glb")).string();
        if (root_.empty()) return {};
    }
    return own.string();
}

// Is `file` in <root>/<kind>/ (or <root>/<kind>/previous/)?
bool ModelRenderer::underDir(const std::string& file, const std::string& root) const {
    if (root.empty()) return false;
    const fs::path dir = fs::path(file).parent_path();
    return dir.parent_path() == fs::path(root) || (dir.filename() == "previous" && dir.parent_path().parent_path() == fs::path(root));
}

bool ModelRenderer::isOverlay(const std::string& file) const {
    // (the previous pack's Reimagined models are overlay models too: their _lod1, damaged variants, PBR maps)
    return underDir(file, overlayRoot_) || underDir(file, prevOverlayRoot_);
}

// models.ini adjustments of a key as read from file f
GltfAdjust ModelRenderer::adjustFor(const std::string& file, const std::string& key) const {
    // A previous model: its own pack's section (that model's anchors / fit), else the main pack's - never the
    // current Reimagined section, which belongs to the newer model.
    for (const auto& [root, adj] : {std::pair{&prevOverlayRoot_, &prevOverlayAdjust_}, std::pair{&prevRoot_, &prevAdjust_}})
        if (underDir(file, *root)) {
            if (const auto o = adj->find(key); o != adj->end()) return o->second;
            const auto b = baseAdjust_.find(key);
            return b != baseAdjust_.end() ? b->second : GltfAdjust{};
        }
    if (isOverlay(file))
        if (const auto o = overlayAdjust_.find(key); o != overlayAdjust_.end()) return o->second;
    const auto b = baseAdjust_.find(key);
    return b != baseAdjust_.end() ? b->second : GltfAdjust{};
}

// The damaged variants (KEY_damaged.glb of the Reimagined pack) of the building files about to be read ahead, read
// with KEY's adjust.
void ModelRenderer::addDamaged(std::vector<std::pair<std::string, std::string>>& want) const {
    if (overlayRoot_.empty()) return;
    std::error_code ec;
    const std::size_t n = want.size();
    for (std::size_t k = 0; k < n; ++k) {
        const std::string& f = want[k].first;
        if (!isOverlay(f) || fs::path(f).parent_path().filename() != "building") continue;
        const std::string d = fileFor("building", want[k].second + "_damaged");
        if (isOverlay(d) && fs::exists(d, ec)) want.emplace_back(d, want[k].second);
    }
}

void ModelRenderer::readAhead(const std::vector<std::pair<std::string, std::string>>& want) {
    std::vector<std::pair<std::string, std::string>> todo;
    for (const auto& w : want)
        if (!loadedFiles_.count(w.first) && !pre_.count(w.first)) {
            pre_[w.first];
            todo.push_back(w);
        }
    std::atomic<std::size_t> next{0};
    auto worker = [&] {
        for (std::size_t j; (j = next.fetch_add(1)) < todo.size();) {
            PreRead& r = pre_[todo[j].first];  // the map is not modified any more: lookups only
            if (cancel_) return;
            GltfAdjust a = adjustFor(todo[j].first, todo[j].second);
            a.prepareTextures = true;
            a.texCaps = texCaps_;
            a.levels = drawsLevels();
            r.ok = loadGltfModel(todo[j].first, a, r.m, r.err);
            r.done = true;
        }
    };
    const unsigned n = std::clamp(std::thread::hardware_concurrency(), 1u, part_ ? 2u : 8u);  // (a batch: the game is running)
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < n && t < todo.size(); ++t) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();
}

int ModelRenderer::getModel(const char* kind, const std::string& key, const std::string& adjustKey) {
    if (key.empty()) return -1;
    const std::string f = fileFor(kind, key);
    std::error_code ec;
    if (!fs::exists(f, ec)) return -1;
    if (auto it = loadedFiles_.find(f); it != loadedFiles_.end()) return it->second;
    formats::Model3D m;
    std::string err;
    GltfAdjust adj = adjustFor(f, adjustKey.empty() ? key : adjustKey);
    adj.prepareTextures = true;
    adj.texCaps = texCaps_;
    adj.levels = drawsLevels();
    const bool overlay = isOverlay(f);
    bool ok = false;
    if (auto p = pre_.find(f); p != pre_.end() && p->second.done) {
        ok = p->second.ok;
        m = std::move(p->second.m);
        err = std::move(p->second.err);
        pre_.erase(p);
    } else {
        ok = loadGltfModel(f, adj, m, err);
    }
    if (!ok) {
        SDL_Log("3D models: %s", err.c_str());
        return loadedFiles_[f] = -1;
    }
    m.name = key;
    if (underDir(f, prevRoot_) || underDir(f, prevOverlayRoot_)) ++previousModels_;
    if (overlay) {  // its simplified version: same nodes, UVs and textures (geometry only)
        ++overlayModels_;
        const fs::path lf = fs::path(f).parent_path() / (key + "_lod1.glb");
        if (m.levels.empty() && fs::exists(lf, ec)) {
            GltfAdjust ga = adj;
            ga.geometryOnly = true;
            formats::Model3D l;
            std::string lerr;
            if (loadGltfModel(lf.string(), ga, l, lerr)) {
                m.lodBody = std::move(l.body);
                m.lodTurret = std::move(l.turret);
                m.lodHouse = std::move(l.house);
            } else {
                SDL_Log("3D models: %s", lerr.c_str());
            }
        }
        std::string simple = m.lodBody.empty() ? "" : ", simplified " + std::to_string((m.lodBody.tris.size() + m.lodTurret.tris.size() + m.lodHouse.tris.size()) / 3);
        for (const auto& l : m.levels) simple += (&l == &m.levels.front() ? ", levels " : " / ") + std::to_string((l.body.size() + l.turret.size()) / 3);
        SDL_Log("3D models: %s from the %s pack (%zu triangles%s%s)", key.c_str(), underDir(f, prevOverlayRoot_) ? "previous Reimagined" : "Reimagined",
                (m.body.tris.size() + m.turret.tris.size() + m.house.tris.size()) / 3, m.hasPbrMaps() ? ", PBR maps" : "", simple.c_str());
    }
    models_.push_back(std::move(m));
    const int mi = int(models_.size()) - 1;
    origin_.resize(models_.size());
    origin_.back() = {f, adjustKey.empty() ? key : adjustKey};
    anim_.resize(models_.size());
    glowBlink_.resize(models_.size(), 0);
    glowBlink_[std::size_t(mi)] = adj.glowBlink;
    // Animated infantry: the frame map next to the glb (docs/art-pipeline.md "Animated models").
    // (a previous soldier's own map first: Settings::modelVersion = Previous, models-previous/models/unit/)
    fs::path fm = fs::path(f).parent_path() / (key + ".anim.json");
    if (!underDir(f, prevRoot_) || !fs::exists(fm, ec)) fm = fs::path(root_) / kind / (key + ".anim.json");
    if (fs::exists(fm, ec) && !models_.back().skeleton.empty()) {
        AnimInfo& ai = anim_.back();
        if (loadFrameMap(fm.string(), ai.frameMap, err)) {
            int missing = 0;
            for (const auto& e : ai.frameMap.frames) {
                const int ia = e.anim.empty() ? -1 : models_.back().skeleton.find(e.anim);
                if (!e.anim.empty() && ia < 0) ++missing;
                ai.frameAnim.push_back(ia);
            }
            if (smoothAnim_ && gaitOn_ && !animOff_ && !missing && std::strcmp(kind, "unit") == 0) {
                auto rig = std::make_unique<InfantryRig>();
                if (rig->load(models_.back())) ai.rig = std::move(rig);
            }
            SDL_Log("3D models: %s: frame map, %zu frames, %d glTF animations%s", key.c_str(), ai.frameMap.frames.size(),
                    int(models_.back().skeleton.animations.size()),
                    missing ? " (some frames name a missing animation: rest pose)" : "");
        } else {
            SDL_Log("3D models: %s", err.c_str());
        }
    }
    if (!overlay || !loadVariants(mi, overlayDir_, key, f, adj)) loadVariants(mi, packDir_, key, f, adj);
    return loadedFiles_[f] = mi;
}

void ModelRenderer::resolveUnit(int i) {
    unitPending_[std::size_t(i)] = 0;
    int m = getModel("unit", underscored(rUnitName_[std::size_t(i)]));
    if (m < 0) m = getModel("unit", rUnitKey_[std::size_t(i)]);
    unitModel_[std::size_t(i)] = m;
}

void ModelRenderer::resolveBuilding(int i) {
    bldPending_[std::size_t(i)] = 0;
    std::string key = underscored(rBldName_[std::size_t(i)]);
    int m = getModel("building", key);
    if (m < 0) m = getModel("building", key = rBldGroup_[std::size_t(i)]);
    buildingModel_[std::size_t(i)] = m;
    buildingDamaged_[std::size_t(i)] = -1;
    // On its cells: fitted once per model, to the first template that uses it (house variants share the
    // footprint).
    if (m < 0) return;
    if (fitted_.size() <= std::size_t(m)) fitted_.resize(std::size_t(m) + 1, false);
    if (fit_.size() < models_.size()) fit_.resize(models_.size(), {1.0f, 0.0f, 0.0f});
    if (!fitted_[std::size_t(m)]) {
        fitted_[std::size_t(m)] = true;
        float dx = 0, dz = 0, sc = 1;
        fitToFootprint(models_[std::size_t(m)], t_.bin.buildings[i], adjustFor(fileFor("building", key), key), dx, dz, sc,
                       fit_[std::size_t(m)].data());
        if (dx != 0 || dz != 0 || sc != 1)
            SDL_Log("3D models: %s placed on its cells: moved %.1f px east, %.1f px south, scaled %.3f", key.c_str(), double(dx),
                    double(dz), double(sc));
        if (const char* e = std::getenv("D2K_MODEL_FIT_REPORT"); e && e[0] == '1')
            footprintReport(models_[std::size_t(m)], t_.bin.buildings[i], key);
    }
    // Damaged models (docs/3d-models.md "Damaged models"): the Reimagined pack's KEY_damaged.glb (+ its lod1), read
    // like KEY (KEY's models.ini adjust) and placed exactly as KEY, drawn below half health (modelOf).
    const std::string mainFile = fileFor("building", key);
    if (!isOverlay(mainFile)) return;
    const std::string dkey = key + "_damaged";
    if (!isOverlay(fileFor("building", dkey))) return;
    const int dm = getModel("building", dkey, key);
    if (dm < 0 || dm == m) return;
    buildingDamaged_[std::size_t(i)] = dm;
    if (fitted_.size() <= std::size_t(dm)) fitted_.resize(std::size_t(dm) + 1, false);
    if (fit_.size() < models_.size()) fit_.resize(models_.size(), {1.0f, 0.0f, 0.0f});
    if (fitted_[std::size_t(dm)]) return;
    fitted_[std::size_t(dm)] = true;
    const auto& fm = fit_[std::size_t(m)];
    fit_[std::size_t(dm)] = fm;
    applyFit(models_[std::size_t(dm)], fm[0], fm[1], fm[2]);
}

// Emperor barracks (docs/3d-models.md "Emperor barracks"): Templates.bin has no Imperial barracks - an Emperor side
// builds the Harkonnen-style one (owner mask Harkonnen + Emperor). Any barracks (template name "... BARRACKS")
// built by a house-3 side (game::looksImperial: a captured one keeps its design) draws EMPEROR_BARRACKS when the Reimagined pack has it; render only.
bool ModelRenderer::isBarracksType(int type) const {
    if (type < 0 || type >= int(rBldName_.size())) return false;
    const std::string& n = rBldName_[std::size_t(type)];
    static constexpr std::string_view kSuffix = " BARRACKS";
    return n.size() >= kSuffix.size() && std::string_view(n).substr(n.size() - kSuffix.size()) == kSuffix;
}

bool ModelRenderer::usesEmperorBarracks(const game::Building& b) const {
    return empBarracks_[0] >= 0 && b.side >= 0 && b.side < int(houseOf_.size()) && game::looksImperial(b, houseOf_[std::size_t(b.side)]) &&
           b.type >= 0 && b.type < int(buildingModel_.size()) && buildingModel_[std::size_t(b.type)] >= 0 && isBarracksType(b.type);
}

// Reads EMPEROR_BARRACKS (+ _damaged, each with its _lod1) from the Reimagined pack, fitted to barracks template
// `type`'s footprint (all barracks share it); false when the pack has no such file.
bool ModelRenderer::resolveEmperorBarracks(int type) {
    empTried_ = true;
    static const std::string kKey = "EMPEROR_BARRACKS";
    const std::string file = fileFor("building", kKey);
    std::error_code ec;
    if (!isOverlay(file) || !fs::exists(file, ec)) return false;
    std::vector<std::pair<std::string, std::string>> want{{file, kKey}};
    addDamaged(want);
    readAhead(want);
    const int m = getModel("building", kKey);
    if (m < 0) return false;
    if (fitted_.size() < models_.size()) fitted_.resize(models_.size(), false);
    if (fit_.size() < models_.size()) fit_.resize(models_.size(), {1.0f, 0.0f, 0.0f});
    if (!fitted_[std::size_t(m)]) {
        fitted_[std::size_t(m)] = true;
        float dx = 0, dz = 0, sc = 1;
        fitToFootprint(models_[std::size_t(m)], t_.bin.buildings[type], adjustFor(file, kKey), dx, dz, sc, fit_[std::size_t(m)].data());
        SDL_Log("3D models: %s (Emperor-owned barracks) placed on its cells: moved %.1f px east, %.1f px south, scaled %.3f",
                kKey.c_str(), double(dx), double(dz), double(sc));
        if (const char* e = std::getenv("D2K_MODEL_FIT_REPORT"); e && e[0] == '1')
            footprintReport(models_[std::size_t(m)], t_.bin.buildings[type], kKey);
    }
    empBarracks_ = {m, -1};
    const std::string dkey = kKey + "_damaged";
    if (isOverlay(fileFor("building", dkey))) {
        const int dm = getModel("building", dkey, kKey);
        if (dm >= 0 && dm != m) {
            empBarracks_[1] = dm;
            if (fitted_.size() < models_.size()) fitted_.resize(models_.size(), false);
            if (fit_.size() < models_.size()) fit_.resize(models_.size(), {1.0f, 0.0f, 0.0f});
            if (!fitted_[std::size_t(dm)]) {
                fitted_[std::size_t(dm)] = true;
                const auto fm = fit_[std::size_t(m)];
                fit_[std::size_t(dm)] = fm;
                applyFit(models_[std::size_t(dm)], fm[0], fm[1], fm[2]);
            }
        }
    }
    pre_.clear();
    return true;
}

// The wall-link frame of a wall / wall-linking turret: the PC rule (MapRenderer::drawBuilding: the walls and linking
// turrets on the four neighbouring cells, kWallFrameMapping), which the PS1 uses too (its piece table 0x80056ccc).
int wallLinkFrame(const game::World& w, const formats::Templates& tp, const game::Building& b) {
    auto links = [&](int x, int y) {
        if (!w.inBounds(x, y)) return false;
        const auto& c = w.cell(x, y);
        if (c.buildingSide < 0) return false;
        const auto& o = w.sides()[std::size_t(c.buildingSide)].buildings[std::size_t(c.buildingIndex)];
        if (o.tileX != x || o.tileY != y || o.type < 0 || o.type >= formats::kMaxBuildingTypes) return false;
        const int sb = tp.bin.buildings[o.type].specialBehavior;
        return sb == 14 || sb == 16;
    };
    static constexpr int kWallFrameMapping[16] = {0, 2, 3, 12, 1, 6, 11, 7, 4, 13, 5, 9, 15, 10, 8, 14};
    const int m = (links(b.tileX - 1, b.tileY) ? 1 : 0) | (links(b.tileX, b.tileY - 1) ? 2 : 0) |
                  (links(b.tileX + 1, b.tileY) ? 4 : 0) | (links(b.tileX, b.tileY + 1) ? 8 : 0);
    return kWallFrameMapping[m];
}

int ModelRenderer::modelOf(const game::Building& b) const {
    if (b.type < 0 || b.type >= int(buildingModel_.size())) return -1;
    // PS1 walls: the piece of the wall's link frame (DUNE.EXE 0x80056ccc).
    if (source_ == Source::Ps1 && ps1Wall_[0] >= 0 && t_.bin.buildings[b.type].specialBehavior == 14 &&
        buildingModel_[std::size_t(b.type)] >= 0) {
        const int f = frameWorld_ ? wallLinkFrame(*frameWorld_, t_, b) : 0;
        return ps1Wall_[std::size_t(f)] >= 0 ? ps1Wall_[std::size_t(f)] : buildingModel_[std::size_t(b.type)];
    }
    const bool emp = usesEmperorBarracks(b);
    const int mi = emp ? empBarracks_[0] : buildingModel_[std::size_t(b.type)];
    const int dm = emp ? empBarracks_[1] : buildingDamaged_[std::size_t(b.type)];
    // The original's damaged frame rule (health below half), not while it dies (state 17), is built up or sold.
    if (dm >= 0 && dm < int(models_.size()) && b.state != 17 && !(b.flags & game::building_flags::kRising) &&
        b.health * 2 < game::wholeHealth(b, std::int32_t(t_.bin.buildings[b.type].hitPoints)))
        return dm;
    return mi;
}

// What every model read since `first` needs besides its geometry: docking tips, decks, heights.
void ModelRenderer::finishModels(std::size_t first) {
    anim_.resize(models_.size());
    glowBlink_.resize(models_.size(), 0);
    assembly_.resize(models_.size());
    // Docking harvesters: where the unloading pipe ends (anchor fx_nozzle, else the rear-most point
    // of the last pose: the pipe fully out).
    dockTip_.resize(models_.size(), DockTip{});
    for (int i = 0; i < formats::kMaxUnitTypes; ++i) {
        const int mi = unitModel_[std::size_t(i)];
        if (mi < int(first) || t_.bin.units[i].specialBehavior != 1) continue;
        const formats::Model3D& m = models_[std::size_t(mi)];
        DockTip& d = dockTip_[std::size_t(mi)];
        if (d.valid) continue;
        for (const auto& an : m.anchors)
            if (an.name.rfind("fx_nozzle", 0) == 0) d = DockTip{true, an.pos[0], an.pos[1], an.pos[2]};
        if (d.valid) continue;
        for (std::size_t k = m.bodyPoses.size(); k-- > 0 && !d.valid;) {
            float best = -1e30f;
            for (const auto& v : m.bodyPoses[k].tris) best = std::max(best, v.pos[2]);
            double sx = 0, sy = 0;
            int n = 0;
            for (const auto& v : m.bodyPoses[k].tris)
                if (v.pos[2] > best - 0.5f) sx += v.pos[0], sy += v.pos[1], ++n;
            if (n) d = DockTip{true, float(sx / n), float(sy / n), best};  // the centre of the pipe's mouth
        }
    }
    std::vector<int> emp(empBarracks_.begin(), empBarracks_.end());
    for (const std::vector<int>* list : {&buildingModel_, &buildingDamaged_, &emp})
        for (const int m : *list)
            if (m >= int(first) && (std::size_t(m) >= decks_.size() || decks_[std::size_t(m)].w == 0)) buildDeck(m);
    for (std::size_t mi = modelTop_.size(); mi < models_.size(); ++mi) {
        const auto& m = models_[mi];
        float top = 0;
        for (const auto* part : {&m.body, &m.turret, &m.house})
            for (std::size_t k = 0; k < part->corners(); ++k) top = std::max(top, part->pos(k)[1]);
        modelTop_.push_back(top);
    }
}

// Calls unit(type, side) and building(type, side) for everything of a world whose model the player may see: what stands
// on or near ground he sees (all = whatever stands anywhere), and what he and his allies are building or have ordered.
template <class U, class B>
static void shownTypes(const game::World& w, const formats::Templates& t, bool all, U unit, B building) {
    const int viewer = w.viewSide();
    for (const auto& side : w.sides()) {
        const bool own = all || side.id == viewer || (!w.diplomacy(viewer, side.id) && !w.diplomacy(side.id, viewer));
        // Six cells are a second or two of driving: time to read a model before its unit comes out of the dark.
        const auto seen = [&](int x0, int y0, int x1, int y1) {
            constexpr int kNear = 6;
            for (int y = std::max(0, y0 - kNear); y <= std::min(w.height() - 1, y1 + kNear); ++y)
                for (int x = std::max(0, x0 - kNear); x <= std::min(w.width() - 1, x1 + kNear); ++x)
                    if ((w.cell(x, y).shroud & 0xF) != 1) return true;
            return false;
        };
        for (int ui = side.firstUnit; ui >= 0; ui = side.nextObject(ui)) {
            const auto& u = side.units[std::size_t(ui)];
            constexpr std::uint32_t kDeliveryCargo = 0x20000000, kFlyer = 0x40;
            if (!own && !(u.flags & kFlyer) && !seen(u.posX >> 21, u.posY >> 21, u.posX >> 21, u.posY >> 21)) continue;
            unit(u.type, side.id);
            // An MCV may unfold at any moment: its construction yard has no production to announce it.
            if (u.type >= 0 && u.type < int(t.bin.unitCount) && t.bin.units[u.type].specialBehavior == game::behaviour::kMcv && side.house >= 0)
                for (int i = 0; i < int(t.bin.buildingCount); ++i)
                    if (t.bin.buildings[i].specialBehavior == game::building_behaviour::kConstructionYard &&
                        (t.bin.buildings[i].ownerHouse & (1u << side.house))) {
                        building(i, side.id, side.house == 3);
                        break;
                    }
            // A delivery can be drawn before its passenger gets a unit slot.
            if ((u.flags & kDeliveryCargo) && (u.flags & kFlyer)) {
                const int cargo = side.deliveries[std::size_t(u.lastMoved % 10)].units[0];
                if (cargo < 0xfe) unit(cargo, side.id);
            }
        }
        for (int bi = side.firstBuilding; bi >= 0; bi = side.nextObject(bi)) {
            const auto& b = side.buildings[std::size_t(bi)];
            if (own || seen(b.tileX, b.tileY, b.tileX + 3, b.tileY + 3)) building(b.type, side.id, game::looksImperial(b, side.house));
        }
        if (!own) continue;
        if (side.buildingQueue.type >= 0) building(side.buildingQueue.type, side.id, side.house == 3);
        for (const auto& q : side.unitQueue)
            if (q.type >= 0) unit(q.type, side.id);
        for (const auto& line : w.factoryLines(side.id))
            if (line.head.type >= 0) unit(line.head.type, side.id);
        for (const auto& d : side.deliveries)
            if (d.active)
                for (const std::uint8_t t : d.units) {
                    if (t == 0xff) break;
                    if (t != 0xfe) unit(t, side.id);
                }
    }
}

ModelRenderer::Wanted ModelRenderer::wantedFor(const formats::Templates& t, const game::World& w, bool shroud) {
    Wanted r;
    r.units.assign(formats::kMaxUnitTypes, 0);
    r.buildings.assign(formats::kMaxBuildingTypes, 0);
    shownTypes(w, t, !shroud, [&](int type, int) { if (type >= 0 && type < std::min(formats::kMaxUnitTypes, int(t.bin.unitCount))) r.units[std::size_t(type)] = 1; },
               [&](int type, int, bool) { if (type >= 0 && type < std::min(formats::kMaxBuildingTypes, int(t.bin.buildingCount))) r.buildings[std::size_t(type)] = 1; });
    return r;
}

ModelRenderer::Need ModelRenderer::needed(const game::World& w, const sandworm::Sequence* breaches, bool shroud) const {
    Need n;
    auto unit = [&](int t, int owner) {
        if (!empTank_.tried && empTank_.matches(t, owner, houseOf_)) n.tank = true;
        if (t >= 0 && t < formats::kMaxUnitTypes && unitPending_[std::size_t(t)] &&
            std::find(n.units.begin(), n.units.end(), t) == n.units.end()) n.units.push_back(t);
    };
    // Several game ticks may precede the first 3D frame. A swallowed unit
    // can already be gone from the pool when we first need its model.
    if (breaches)
        for (const auto& a : breaches->active())
            if (a.visibleVictim) unit(a.meal.victim.type, a.meal.victim.side);
    shownTypes(w, t_, !shroud, unit, [&](int t, int owner, bool imperial) {
        if (t < 0 || t >= formats::kMaxBuildingTypes) return;
        if (!machineryOnly_ && !empTried_ && !overlayRoot_.empty() && isBarracksType(t) && imperial) n.barracks = t;
        if (bldPending_[std::size_t(t)] && std::find(n.buildings.begin(), n.buildings.end(), t) == n.buildings.end()) n.buildings.push_back(t);
        // The missile stands in the palace's shaft before it is a unit of its own (drawLaunch).
        const int mi = buildingModel_[std::size_t(t)];
        if (mi >= 0 && std::size_t(mi) < anim_.size() && anim_[std::size_t(mi)].launch) unit(static_cast<std::uint8_t>(t_.bin.groupIds[19]), owner);
    });
    return n;
}

// The house overrides of a need (the types themselves are load()'s or loadPending's).
void ModelRenderer::resolveNeed(const Need& n) {
    if (n.barracks >= 0) resolveEmperorBarracks(n.barracks);
    if (n.tank) {
        static const std::string tankKey = "EMPEROR_COMBAT_TANK", sharedKey = "HARKONNEN_COMBAT_TANK";
        empTank_.tried = true;
        if (isOverlay(fileFor("unit", tankKey))) empTank_.model = getModel("unit", tankKey, sharedKey);
    }
}

bool ModelRenderer::loadPending(const game::World& w, const sandworm::Sequence* breaches, bool shroud) {
    for (std::size_t si = 0; si < houseOf_.size(); ++si) houseOf_[si] = si < w.sides().size() ? w.sides()[si].house : -1;
    if (source_ != Source::Pack) return false;
    const Need n = needed(w, breaches, shroud);
    if (n.empty()) return false;
    const Uint64 t0 = SDL_GetTicks();
    const std::size_t first = models_.size();
    std::vector<std::pair<std::string, std::string>> want;
    for (const int i : n.units)
        for (const std::string& k : {underscored(rUnitName_[std::size_t(i)]), rUnitKey_[std::size_t(i)]})
            if (!k.empty()) want.emplace_back(fileFor("unit", k), k);
    for (const int i : n.buildings)
        for (const std::string& k : {underscored(rBldName_[std::size_t(i)]), rBldGroup_[std::size_t(i)]})
            if (!k.empty()) want.emplace_back(fileFor("building", k), k);
    std::error_code ec;
    want.erase(std::remove_if(want.begin(), want.end(), [&](const auto& p) { return !fs::exists(p.first, ec); }), want.end());
    addDamaged(want);
    readAhead(want);
    for (const int i : n.units) resolveUnit(i);
    for (const int i : n.buildings) resolveBuilding(i);
    resolveNeed(n);
    pre_.clear();
    finishModels(first);
    SDL_Log("3D models: %zu unit + %zu building types appeared, %zu models read in %llu ms", n.units.size(), n.buildings.size(),
            models_.size() - first, (unsigned long long)(SDL_GetTicks() - t0));
    account();
    return models_.size() > first;
}

// A few types on their way (stream): `part` reads, prepares and sends them, then hands its models over.
struct ModelRenderer::Batch {
    Need need;
    std::unique_ptr<ModelRenderer> part;
    std::future<bool> work;
    bool sending = false;
    Uint64 started = SDL_GetTicks(), read = 0;
    ~Batch() {
        part->cancel_ = true;
        if (work.valid()) work.wait();
    }
};

void ModelRenderer::stream(const game::World& w, const sandworm::Sequence* breaches, bool shroud) {
    for (std::size_t si = 0; si < houseOf_.size(); ++si) houseOf_[si] = si < w.sides().size() ? w.sides()[si].house : -1;
    if (source_ != Source::Pack || !dev_) return;
    render::FrameProbe::Scope probe("modelStream");
    if (batch_) {
        Batch& b = *batch_;
        if (!b.sending) {
            if (b.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            b.work.get();
            b.sending = true;
            b.read = SDL_GetTicks();
            b.part->dev_ = dev_;
        }
        constexpr std::uint32_t kPerFrame = 4u << 20;
        if (!b.part->sendPage(kPerFrame, false)) return;
        adopt(b);
        batch_.reset();
        return;
    }
    if (streamFrame_++ % 4) return;
    Need n = needed(w, breaches, shroud);
    if (n.empty()) return;
    // A type that shares its file with one read before needs no reading.
    const auto known = [&](const char* kind, std::initializer_list<std::string> keys) {
        std::error_code ec;
        for (const std::string& k : keys)
            if (const std::string f = k.empty() ? std::string() : fileFor(kind, k); !f.empty() && fs::exists(f, ec)) return loadedFiles_.contains(f);
        return true;  // (no file: resolves to none)
    };
    std::erase_if(n.units, [&](int i) {
        if (!known("unit", {underscored(rUnitName_[std::size_t(i)]), rUnitKey_[std::size_t(i)]})) return false;
        resolveUnit(i);
        return true;
    });
    std::erase_if(n.buildings, [&](int i) {
        if (!known("building", {underscored(rBldName_[std::size_t(i)]), rBldGroup_[std::size_t(i)]})) return false;
        resolveBuilding(i);
        return true;
    });
    if (n.empty()) return;
    // Few at a time, buildings first (a base coming into view): each shows as soon as its batch is there.
    constexpr std::size_t kTypes = 3;
    if (n.buildings.size() > kTypes) n.buildings.resize(kTypes);
    if (n.units.size() > kTypes - n.buildings.size()) n.units.resize(kTypes - n.buildings.size());
    batch_ = std::make_unique<Batch>();
    batch_->need = n;
    batch_->part = std::make_unique<ModelRenderer>(t_, colours_);
    ModelRenderer& p = *batch_->part;
    p.part_ = true;
    p.setModelKeys(keyUnitName_, keyUnitGroup_, keyBldName_, keyBldGroup_);
    p.setOverlayPack(overlayDir_);
    p.setPreviousPack(previousDir_);
    p.setTextureCaps(texCaps_);
    Wanted want;
    want.units.assign(formats::kMaxUnitTypes, 0);
    want.buildings.assign(formats::kMaxBuildingTypes, 0);
    for (const int i : n.units) want.units[std::size_t(i)] = 1;
    for (const int i : n.buildings) want.buildings[std::size_t(i)] = 1;
    p.setWanted(std::move(want));
    batch_->work = std::async(std::launch::async, [&p, n, pack = packDir_] {
        try {
            p.load(Source::Pack, {}, pack);
            const std::size_t first = p.models_.size();
            p.resolveNeed(n);
            p.finishModels(first);
            if (!p.cancel_) p.buildPage();
            return true;
        } catch (const std::exception& e) {
            SDL_Log("3D models: reading in the background failed: %s", e.what());
            return false;
        }
    });
}

// The batch's models become this renderer's: appended, with every index moved by the number of models there are.
void ModelRenderer::adopt(Batch& b) {
    ModelRenderer& p = *b.part;
    const std::size_t base = models_.size(), n = p.gpu_.size() == p.models_.size() ? p.models_.size() : 0;  // (0: it failed)
    const auto append = [&](auto& mine, auto& theirs) {
        mine.resize(base);
        theirs.resize(n);
        mine.insert(mine.end(), std::make_move_iterator(theirs.begin()), std::make_move_iterator(theirs.end()));
    };
    const auto moved = [&](int mi) { return mi >= 0 && std::size_t(mi) < n ? mi + int(base) : -1; };
    if (n) {
        gpu_.resize(base);
        append(models_, p.models_);
        append(gpu_, p.gpu_);
        append(modelTop_, p.modelTop_);
        append(anim_, p.anim_);
        append(glowBlink_, p.glowBlink_);
        append(decks_, p.decks_);
        append(dockTip_, p.dockTip_);
        append(assembly_, p.assembly_);
        append(contacts_, p.contacts_);
        append(wheels_, p.wheels_);
        append(life_, p.life_);
        append(origin_, p.origin_);
        fitted_.resize(base);
        p.fitted_.resize(n);
        fitted_.insert(fitted_.end(), p.fitted_.begin(), p.fitted_.end());
        fit_.resize(base, {1.0f, 0.0f, 0.0f});
        p.fit_.resize(n, {1.0f, 0.0f, 0.0f});
        fit_.insert(fit_.end(), p.fit_.begin(), p.fit_.end());
        for (auto& [mi, rig] : p.workshop_) workshop_.emplace(moved(mi), rig);
        for (auto& [mi, kit] : p.modules_) modules_.emplace(moved(mi), std::move(kit));
        for (auto& [mi, rig] : p.serviceRigs_) serviceRigs_.emplace(moved(mi), rig);
        for (auto& [mi, skin] : p.surfaces_) surfaces_.emplace(moved(mi), skin);
        pages_.insert(pages_.end(), p.pages_.begin(), p.pages_.end());
        gpuTexBytes_ += p.gpuTexBytes_;
        gpuBufBytes_ += p.gpuBufBytes_;
        overlayModels_ += p.overlayModels_;
        previousModels_ += p.previousModels_;
        uploadedModels_ = models_.size();
        p.models_.clear();
        p.gpu_.clear();
        p.pages_.clear();
        p.gpuTexBytes_ = p.gpuBufBytes_ = 0;
        p.account();
        account();
    }
    for (const auto& [file, mi] : p.loadedFiles_) loadedFiles_.emplace(file, moved(mi));
    for (const int i : b.need.units) {
        unitModel_[std::size_t(i)] = moved(p.unitModel_[std::size_t(i)]);
        unitPending_[std::size_t(i)] = 0;
    }
    for (const int i : b.need.buildings) {
        buildingModel_[std::size_t(i)] = moved(p.buildingModel_[std::size_t(i)]);
        buildingDamaged_[std::size_t(i)] = moved(p.buildingDamaged_[std::size_t(i)]);
        bldPending_[std::size_t(i)] = 0;
    }
    if (b.need.barracks >= 0) empTried_ = true, empBarracks_ = {moved(p.empBarracks_[0]), moved(p.empBarracks_[1])};
    if (b.need.tank) empTank_.tried = true, empTank_.model = moved(p.empTank_.model);
    SDL_Log("3D models: %zu unit + %zu building types read in the background: %zu models, %llu ms, sent in %llu ms", b.need.units.size(),
            b.need.buildings.size(), n, (unsigned long long)(b.read - b.started), (unsigned long long)(SDL_GetTicks() - b.read));
}

// Pose variants of a model (docs/3d-models.md "Animation"): <pack>/variants/KEY_poseNN.glb (the
// building generators, tools/models/atreides_kit.py), KEY_unloadNN.glb (the harvester's unload
// poses, tools/models/harvester_v1.py) and KEY_rowNN.glb (unit art animation row NN, e.g. the
// ornithopter's wing beat, tools/models/atreides_ornithopter.py), NN = the pose. A variant whose
// nodes moved becomes key NN of the model's "pose" animation (STEP, NN / 24 s); one whose nodes are
// unchanged but whose meshes differ (the harvester: one merged body) becomes a body mesh variant
// (Model3D::bodyPoses). Optional <pack>/variants/KEY.spec.json or spec.json (with "key": KEY):
// which pose each building overlay frame / silo fill level / unit art row shows (else pose =
// frame - 1, frame 0 = rest; rows: pose = row).
bool ModelRenderer::loadVariants(int mi, const std::string& packDir, const std::string& key, const std::string& glbPath,
                                 const GltfAdjust& adj) {
    formats::Model3D& m = models_[std::size_t(mi)];
    AnimInfo& ai = anim_[std::size_t(mi)];
    std::error_code ec;
    fs::path vdir = fs::path(packDir) / "variants";
    if (!fs::is_directory(vdir, ec)) vdir = fs::path(packDir) / "models" / "variants";
    if (!fs::is_directory(vdir, ec)) return false;
    for (const char* spec : {"KEY.spec.json", "spec.json"}) {
        const std::string name = std::string(spec) == "spec.json" ? spec : key + ".spec.json";
        if (loadPoseSpec((vdir / name).string(), key, ai.animFrames, ai.levels, ai.rowPoses)) break;
    }
    std::map<int, fs::path> files;
    bool rowFiles = false;
    formats::forEachDirEntry(vdir, [&](const fs::directory_entry& e) {
        const std::string n = e.path().filename().string();
        for (const char* tag : {"_pose", "_unload", "_row"}) {
            const std::string pre = key + tag;
            if (n.size() == pre.size() + 6 && n.compare(0, pre.size(), pre) == 0 && n.compare(n.size() - 4, 4, ".glb") == 0 &&
                std::isdigit(static_cast<unsigned char>(n[pre.size()])) && std::isdigit(static_cast<unsigned char>(n[pre.size() + 1]))) {
                files[std::atoi(n.c_str() + pre.size())] = e.path();
                rowFiles |= std::string_view(tag) == "_row";
            }
        }
    });
    if (files.empty()) return false;
    ai.rows = rowFiles || !ai.rowPoses.empty();
    std::vector<std::string> names;
    if (!loadGltfNodeNames(glbPath, names) || names.size() != m.skeleton.nodes.size()) return true;
    auto& sk = m.skeleton;
    const int count = files.rbegin()->first + 1;
    std::vector<std::vector<float>> nodePose(static_cast<std::size_t>(count));  // 10 floats per node, empty = rest
    std::vector<char> moved(sk.nodes.size(), 0);
    int nodeVariants = 0, meshVariants = 0;
    for (const auto& [k, path] : files) {
        std::vector<float> trs;
        std::string err;
        if (!loadGltfNodeTrs(path.string(), names, trs, err)) {
            SDL_Log("3D models: %s", err.c_str());
            continue;
        }
        bool any = false;
        for (std::size_t n = 0; n < sk.nodes.size(); ++n) {
            const auto& r = sk.nodes[n];
            const float rest[10] = {r.t[0], r.t[1], r.t[2], r.r[0], r.r[1], r.r[2], r.r[3], r.s[0], r.s[1], r.s[2]};
            for (int c = 0; c < 10; ++c)
                if (std::abs(trs[n * 10 + std::size_t(c)] - rest[c]) > 1e-5f) {
                    moved[n] = 1;
                    any = true;
                    break;
                }
        }
        if (any) {
            nodePose[std::size_t(k)] = std::move(trs);
            ++nodeVariants;
            continue;
        }
        GltfAdjust ga = adj;
        ga.geometryOnly = true;
        formats::Model3D v;
        if (!loadGltfModel(path.string(), ga, v, err)) {
            SDL_Log("3D models: %s", err.c_str());
            continue;
        }
        if (m.bodyPoses.size() < std::size_t(count)) m.bodyPoses.resize(std::size_t(count));
        m.bodyPoses[std::size_t(k)] = std::move(v.body);
        if (!v.levels.empty()) {
            m.poseLevels.resize(std::size_t(count));
            m.poseLevels[std::size_t(k)] = std::move(v.levels);
        }
        ++meshVariants;
    }
    if (nodeVariants) {
        formats::Model3D::Skeleton::Animation an;
        // Only the launch rig includes a continuous final key at free flight.
        // Animation rows and silo levels are discrete states and must stay stepped.
        if (nodeVariants == count && !ai.animFrames.empty() && ai.animFrames.back() == count - 2 &&
            std::any_of(m.anchors.begin(), m.anchors.end(), [](const auto& a) { return a.name == render::kDeathHandHatch; })) {
            auto joint = [&](std::string_view name) {
                const auto it = std::find(names.begin(), names.end(), name);
                return it == names.end() ? -1 : int(it - names.begin());
            };
            const int nose = joint("launch_round"), aft = joint("launch_tail"), motors = joint("launch_engines");
            if (nose >= 0 && aft >= 0 && motors >= 0) {
                ai.launch = std::make_unique<AnimInfo::Launch>();
                ai.launch->nodes = {nose, aft, motors};
                // The sprite rig compresses each section below the rim. Follow the
                // nose tip (24 px above its joint) so the 3D flyer can stay rigid.
                const auto tip = [off = std::size_t(nose) * 10](const auto& trs) {
                    return 32.f * trs[off + 1] + 24.f * trs[off + 8];
                };
                for (const auto& trs : nodePose)
                    ai.launch->lift.push_back(render::kDeathHandRelease + tip(trs) - tip(nodePose.back()));
            }
        }
        an.name = "pose";
        an.duration = float(count - 1) / kPoseFps;
        for (std::size_t n = 0; n < sk.nodes.size(); ++n) {
            if (!moved[n]) continue;
            const auto& r = sk.nodes[n];
            const float rest[10] = {r.t[0], r.t[1], r.t[2], r.r[0], r.r[1], r.r[2], r.r[3], r.s[0], r.s[1], r.s[2]};
            for (std::uint8_t path = 0; path < 3; ++path) {
                formats::Model3D::Skeleton::Channel ch;
                ch.node = int(n);
                ch.path = path;
                ch.step = !ai.launch;
                const int off = path == 0 ? 0 : path == 1 ? 3 : 7, nc = path == 1 ? 4 : 3;
                for (int k = 0; k < count; ++k) {
                    ch.times.push_back(float(k) / kPoseFps);
                    const auto& p = nodePose[std::size_t(k)];
                    for (int c = 0; c < nc; ++c) ch.values.push_back(p.empty() ? rest[off + c] : p[n * 10 + std::size_t(off + c)]);
                }
                an.channels.push_back(std::move(ch));
            }
        }
        sk.animations.push_back(std::move(an));
        ai.poseAnim = int(sk.animations.size()) - 1;
    }
    ai.poseCount = count;
    if (ai.rows && meshVariants > 0) buildWingBeat(mi);
    SDL_Log("3D models: %s: %d pose variants (%d node poses, %d mesh poses)%s%s", key.c_str(), int(files.size()), nodeVariants,
            meshVariants, ai.rows ? ", unit art rows" : "",
            ai.animFrames.empty() && ai.levels.empty() && ai.rowPoses.empty() ? "" : ", pose spec");
    return true;
}

// Flyer motion's wing beat (docs/3d-models.md "Wing beat"): the ornithopter's three wing rows are body MESH
// variants of one merged body (wings bent in it, no wing nodes to turn), corner for corner the same triangle
// list as the main body. Its continuous beat blends them: WingBeat::kPhases poses around one beat, the wing
// position sin(phase) going through row 1 (level, the main body) to row 0's stroke end at -1 and row 2's at +1
// (positions and normals lerped piecewise, normals renormalised). The faint blur wings: the triangles that move
// between the two stroke ends (the wings) at each end, drawn translucent. Only when every row has the body's
// corner count and UVs (else the 3 original poses stay the only ones).
void ModelRenderer::buildWingBeat(int mi) {
    formats::Model3D& m = models_[std::size_t(mi)];
    AnimInfo& ai = anim_[std::size_t(mi)];
    m.bodyPoses.reserve(m.bodyPoses.size() + WingBeat::kPhases + 2);  // (the row pointers below stay valid)
    auto rowBody = [&](int row) -> const formats::MeshPart* {
        const int k = ai.rowPoses.empty() ? row : (std::size_t(row) < ai.rowPoses.size() ? ai.rowPoses[std::size_t(row)] : -1);
        if (k >= 0 && std::size_t(k) < m.bodyPoses.size() && !m.bodyPoses[std::size_t(k)].tris.empty())
            return &m.bodyPoses[std::size_t(k)];
        return &m.body;
    };
    const formats::MeshPart *lo = rowBody(0), *mid = rowBody(1), *hi = rowBody(2);
    const std::size_t n = m.body.tris.size();
    if (n == 0 || n % 3 || lo == hi || lo->tris.size() != n || mid->tris.size() != n || hi->tris.size() != n) return;
    for (std::size_t i = 0; i < n; ++i)
        for (const formats::MeshPart* q : {lo, hi})
            if (std::abs(q->tris[i].uv[0] - mid->tris[i].uv[0]) > 1e-4f || std::abs(q->tris[i].uv[1] - mid->tris[i].uv[1]) > 1e-4f)
                return;  // not the same corners
    auto blend = [&](float wpos) {
        formats::MeshPart out;
        out.tris = mid->tris;
        const formats::MeshPart* end = wpos < 0 ? lo : hi;
        const float t = std::abs(wpos);
        for (std::size_t i = 0; i < n; ++i) {
            formats::MeshVertex& v = out.tris[i];
            const formats::MeshVertex &a = mid->tris[i], &b = end->tris[i];
            float len = 0;
            for (int c = 0; c < 3; ++c) {
                v.pos[c] = a.pos[c] + (b.pos[c] - a.pos[c]) * t;
                v.nrm[c] = a.nrm[c] + (b.nrm[c] - a.nrm[c]) * t;
                len += v.nrm[c] * v.nrm[c];
            }
            if (len > 1e-12f)
                for (float& c : v.nrm) c /= std::sqrt(len);
        }
        return out;
    };
    const int first = int(m.bodyPoses.size());
    for (int k = 0; k < WingBeat::kPhases; ++k) m.bodyPoses.push_back(blend(WingBeat::position(k)));
    // The wing triangles: a corner moves more than 0.5 px between the stroke ends.
    std::vector<char> wing(n / 3, 0);
    std::size_t wingTris = 0;
    for (std::size_t t = 0; t < n / 3; ++t) {
        for (std::size_t c = 0; c < 3 && !wing[t]; ++c) {
            const float* p0 = lo->tris[t * 3 + c].pos;
            const float* p1 = hi->tris[t * 3 + c].pos;
            if (std::hypot(p0[0] - p1[0], p0[1] - p1[1], p0[2] - p1[2]) > 0.5f) wing[t] = 1;
        }
        wingTris += std::size_t(wing[t]);
    }
    for (const formats::MeshPart* end : {lo, hi}) {
        formats::MeshPart g;
        g.tris.reserve(wingTris * 3);
        for (std::size_t t = 0; t < n / 3; ++t)
            if (wing[t]) g.tris.insert(g.tris.end(), end->tris.begin() + std::ptrdiff_t(t * 3), end->tris.begin() + std::ptrdiff_t(t * 3 + 3));
        m.bodyPoses.push_back(std::move(g));
    }
    ai.beatFirst = first;
    ai.ghostFirst = first + WingBeat::kPhases;
    SDL_Log("3D models: wing beat: %d blended poses, %zu of %zu triangles are wings", WingBeat::kPhases, wingTris, n / 3);
}

// The pose of a unit's model, chosen from the same state as its 2D frame (MapRenderer::drawUnit):
// infantry: the frame map entry of art frame animFrame * dirs + direction column (the direction-
// less deaths / fidgets: column animType - 9); the harvester docking / unloading at a refinery
// (animFrame != 0): pose animFrame (its EX_HARV frame); a unit whose art has animation rows (the
// ornithopter's wing beat, World::flyUnit = FlyUnit 0x494fd0: rows 0-1-2 every 5 ticks, row 2
// held, back): the pose of row animFrame (2D frame = first + animFrame * dirs + direction,
// re/notes/rendering.md §2).
ModelRenderer::UnitPose ModelRenderer::unitPose(const game::Unit& u, int type, int mi) const {
    UnitPose p;
    if (mi < 0 || std::size_t(mi) >= anim_.size() || type < 0 || type >= formats::kMaxUnitTypes) return p;
    const AnimInfo& ai = anim_[std::size_t(mi)];
    const auto& tmpl = t_.bin.units[type];
    if (!ai.frameMap.frames.empty() && tmpl.unitArt >= 0 && tmpl.unitArt < formats::kMaxUnitArt) {
        const int dirs = std::max(1, int(t_.bin.unitArtDirectionFrames[tmpl.unitArt]));
        int dir = tmpl.directionFrames[u.facing & 31];
        if (u.animType > 8) dir = u.animType - 9;
        const int key = u.animFrame * dirs + dir;
        if (key >= 0 && std::size_t(key) < ai.frameMap.frames.size() && !ai.frameMap.frames[std::size_t(key)].anim.empty()) {
            const FrameMapEntry& e = ai.frameMap.frames[std::size_t(key)];
            p.framed = true;
            p.anim = ai.frameAnim[std::size_t(key)];
            float frame = e.frame;
            if (smoothAnim_ && ai.rig && ai.rig->hasWrists() &&
                (u.animType == 2 || u.animType == 6 || u.animType == 8))
                p.actionFrame = frame + (float(std::min<int>(u.animDelay, 2)) + tickPhase_) / 3.0f;
            if (smoothAnim_) {  // towards the next original frame of the same strip (3 ticks per frame)
                const int next = (u.animFrame + 1) * dirs + dir;
                if (std::size_t(next) < ai.frameMap.frames.size() && ai.frameMap.frames[std::size_t(next)].anim == e.anim &&
                    ai.frameMap.frames[std::size_t(next)].frame == e.frame + 1) {
                    // The tick phase too (the frame counter only steps per tick); in 1/8 frames, so the cached poses
                    // (paletteFor) stay few.
                    const float k = std::min(1.0f, (float(std::min<int>(u.animDelay, 2)) + tickPhase_) / 3.0f);
                    frame += std::round(k * 8.0f) / 8.0f;
                }
            }
            p.time = frame / kPoseFps;
            p.yaw = e.yaw;
            p.shiftE = e.shiftE;
            p.shiftN = e.shiftN;
            p.scale = e.scale;
            p.alpha = e.alpha;
        }
        return p;
    }
    auto pose = [&](int k) {
        if (k < 0 || k >= ai.poseCount) return;
        if (ai.poseAnim >= 0) {
            p.anim = ai.poseAnim;
            p.time = float(k) / kPoseFps;
        }
        const formats::Model3D& m = models_[std::size_t(mi)];
        if (std::size_t(k) < m.bodyPoses.size() && !m.bodyPoses[std::size_t(k)].empty()) p.bodyPose = k;
    };
    if (tmpl.specialBehavior == 1) {
        if (u.animFrame != 0) pose(u.animFrame);
    } else if (ai.rows) {
        const int row = u.animFrame;
        pose(ai.rowPoses.empty() ? row : (std::size_t(row) < ai.rowPoses.size() ? ai.rowPoses[std::size_t(row)] : -1));
    }
    return p;
}

// The engine moves blockFrom onto the target partway through the step.
// Look one cell behind the exit until the walker is clear. Only marked
// barracks get an authored path. Other packs, PS1 and the lion keep theirs.
render::BarracksOffset ModelRenderer::barracksOffset(const game::World& w, const game::Unit& u) const {
    if (u.state != game::UnitState::LeavingBuilding || u.animType > 1 || u.posZ || u.targetY < 1 ||
        u.targetX != u.blockFromX || (u.targetY != u.blockFromY + 1 && u.targetY != u.blockFromY)) return {};
    int owner = -1, index = -1;
    const auto* b = w.buildingAt(u.targetX, u.targetY - 1, owner, index);
    if (!b || owner != u.side || !isBarracksType(b->type) || usesEmperorBarracks(*b) ||
        u.targetX != b->tileX + 1 || u.targetY != b->tileY + 2) return {};
    const int mi = modelOf(*b);
    if (mi < 0 || mi >= int(models_.size())) return {};
    const auto& m = models_[std::size_t(mi)];
    if (m.anchor != formats::Model3D::Anchor::Centre) return {};
    for (const auto& a : m.anchors) {
        if (a.name != "fx_lintel_0") continue;
        const float across = float(u.posX) / 65536.f - (float(u.targetX * 32) + a.pos[0]);
        const float along = float(u.posY) / 65536.f - float((u.targetY - 1) * 32 + 14);
        return render::barracksExit(rBldName_[std::size_t(b->type)], across, along);
    }
    return {};
}

// A barracks can mark the last covered step with an fx_lintel_0 node.
// The author positions it over the clear part of the arch, allowing for
// the width of the helmet and shoulders. The anchor already has the
// building's pack scale and its fit to the occupied cells applied.
float ModelRenderer::doorHeight(const game::World& w, int side, float x, float z, float trail, float& halfWidth) const {
    halfWidth = 0;
    int owner = -1, index = -1;
    const auto* b = w.buildingAt(int(std::floor(x / 32)), int(std::floor(z / 32)), owner, index);
    if (!b || owner != side || !isBarracksType(b->type)) return 0;
    const int mi = modelOf(*b);
    if (mi < 0 || mi >= int(models_.size())) return 0;
    const auto& m = models_[std::size_t(mi)];
    if (m.anchor != formats::Model3D::Anchor::Centre) return 0;
    for (const auto& a : m.anchors) {
        if (a.name != "fx_lintel_0") continue;
        const auto& t = t_.bin.buildings[b->type];
        float ox, oz;
        int x0, y0, x1, y1;
        footprintOrigin(t, ox, oz, x0, y0, x1, y1);
        const float u = x - (float(b->tileX * 32) + ox + a.pos[0]);
        const float v = z - (float(b->tileY * 32) + oz + a.pos[2]);
        if (std::abs(u) <= a.size && v >= -24 && v <= trail) {
            float floor = 0;
            if (mi < int(decks_.size()) && !decks_[std::size_t(mi)].paving.empty())
                floor = std::max(0.f, decks_[std::size_t(mi)].step(a.pos[0], a.pos[2]) - kFoundationLift);
            halfWidth = a.size;
            return a.pos[1] - floor;
        }
    }
    return 0;
}

// Infantry (frame-map poses): the drawn yaw eases towards the frame's (the 8 direction columns turned a soldier
// 45 degrees in one tick), quickly (tau 45 ms: a turn still reads as one) and the short way round. A unit new
// to its slot, or not drawn for a while, starts at the frame's yaw.
// Flyers (carryalls, ornithopters, frigates and a carried unit): the original turns them one of 32 facing slots
// per tick, which in 3D snapped the hull 11.25 degrees at a time; their drawn facing (in slots) eases the same
// way (tau 90 ms), keyed by the flyer itself so a carryall and its cargo turn together.
InfantryMotion* ModelRenderer::easeInfantryYaw(const ModelFrame& f, const game::Unit& u, int type, int mi,
                                                const UnitPose& p) {
    const std::uint32_t key = std::uint32_t(u.side) << 16 | std::uint32_t(u.index);
    if (!p.framed && (u.flags & 0x140) && smoothAnim_) {
        InfantryYaw& y = infantryYaw_[key];
        y.seen = facingFrame_;
        y.motion.reset();
        const float target = float(u.facing & 31);
        // (Flyer motion: on its render clock, every drawn frame - the game clock f.time only steps per tick, so the
        // eased turn moved in tick-sized jumps; a banked turn shows them.)
        const double now = flyerMotion() ? flyClock_ : f.time;
        const double dt = now - y.time;
        if (y.type != -2 - int(u.type) || dt < 0 || dt > 0.5) {
            y.yaw = target;
        } else if (dt > 0) {
            float d = std::fmod(target - y.yaw, 32.0f);
            if (d > 16) d -= 32;
            if (d < -16) d += 32;
            y.yaw += d * float(1.0 - std::exp(-dt / 0.09));
            if (std::abs(d) < 0.01f) y.yaw = target;
            y.yaw = std::fmod(y.yaw + 32.0f, 32.0f);
        }
        y.time = now;
        y.type = -2 - int(u.type);  // (flyer entries: never equal to an infantry entry's model type)
        return nullptr;
    }
    if (!p.framed || !smoothAnim_) {
        if (!infantryYaw_.empty()) infantryYaw_.erase(key);
        return nullptr;
    }
    InfantryYaw& y = infantryYaw_[key];
    y.seen = facingFrame_;
    const auto& rig = anim_[std::size_t(mi)].rig;
    if (rig && smoothMotion_ && u.type == type && t_.bin.units[type].isInfantry) {
        if (y.type != type || !y.motion) y.motion = std::make_unique<InfantryMotion>();
        InfantryMotion::Input in;
        in.x = float(u.posX) / 65536.0f;
        in.z = float(u.posY) / 65536.0f;
        if (!sheet_ && u.state == game::UnitState::LeavingBuilding) {
            const auto offset = barracksOffset(*f.world, u);
            in.x += offset.east;
            in.z += offset.south;
        }
        in.action = u.animType > 1 ? u.animType : 0;
        in.actionFrame = p.actionFrame;
        // A visible, stationary attack order gives the character a moment to
        // change stance. The actual flash and recoil stay on the game clock.
        using State = game::UnitState;
        if (u.animType == 0 && u.posSteps == 0 && u.reloadDelay <= 6 && rig->canBrace() &&
            (u.state == State::AttackingUnit || u.state == State::AttackingBuilding ||
             u.state == State::AttackingTile || u.state == State::AttackingTileOnRoute)) {
            in.action = 2;
            in.actionFrame = 0;
            in.bracing = true;
        }
        if (in.action >= 4 && in.action <= 6 && rig->canCrawl() && p.anim >= 0) {
            const auto& clip = models_[std::size_t(mi)].skeleton.animations[std::size_t(p.anim)];
            if ((in.action == 4 && clip.name.starts_with("prone.")) ||
                (in.action == 5 && clip.name.starts_with("crawl.") && std::abs(clip.duration * kPoseFps - 2) < 0.001f) ||
                (in.action == 6 && in.actionFrame >= 0 && clip.name.starts_with("pronefire.")))
                in.crawlScale = p.scale;
        }
        in.yaw = in.action && in.crawlScale == 0 && in.actionFrame < 0 ? radians(p.yaw) : facingAngle(u.facing);
        in.scale = infantryScale_;
        if (sheet_) {
            // Let the gait cover one map pixel for every pixel of travel, also north-south.
            in.z = sheet_->groundZ(in.z);
            in.yaw = sheet_->bearing(in.yaw);
        }
        if (!in.action && !sheet_) {
            // The hips clear the jamb before the pack or a trailing hand.
            const float trail = .5f * rig->legLength() * in.scale;
            const float ceiling = doorHeight(*f.world, u.side, in.x, in.z, trail, in.halfWidth);
            in.duck = rig->underLintel(ceiling, in.scale);
        }
        in.time = f.time + double(tickPhase_) / 20;
        in.frameDt = f.frameDt;
        in.key = key ^ u.bornTick;
        in.walking = u.animType == 1;
        in.moveTurn = f.world->infantryTurns();
        y.motion->step(in, rig->legLength());
        // Frame-map registration is specific to the authored poses. Carry it through
        // transitions only. Applying it to a walk would slide the planted foot.
        const float k = y.motion->blend();
        const bool centred = y.motion->locomotion() || in.actionFrame >= 0;
        y.east += k * ((centred ? 0.0f : p.shiftE) - y.east);
        y.north += k * ((centred ? 0.0f : p.shiftN) - y.north);
        y.scale += k * ((in.action ? p.scale : 1.0f) - y.scale);
        y.yaw = degrees(y.motion->yaw());
        y.time = f.time;
        y.type = type;
        return y.motion.get();
    }
    y.motion.reset();
    const double dt = f.time - y.time;
    if (y.type != type || dt < 0 || dt > 0.5) {
        y.yaw = p.yaw;
    } else {
        float d = std::fmod(p.yaw - y.yaw, 360.0f);
        if (d > 180) d -= 360;
        if (d < -180) d += 360;
        y.yaw += d * float(1.0 - std::exp(-dt / 0.045));
        if (std::abs(p.yaw - y.yaw) < 0.05f) y.yaw = p.yaw;
    }
    y.time = f.time;
    y.type = type;
    return nullptr;
}

// The pose of a building's model: the overlay frame its 2D drawing would show (MapRenderer::
// drawBuilding: flags HAS_ANIMATION + permanent / once, not damaged, not building up; frame =
// animCounter / animationSpeed) or a silo's fill level, through the pose spec (default frame - 1).
int ModelRenderer::buildingPose(const game::World& w, const game::Building& b, int mi) const {
    if (mi < 0 || std::size_t(mi) >= anim_.size()) return -1;
    const AnimInfo& ai = anim_[std::size_t(mi)];
    if (ai.poseCount <= 0 || (b.flags & game::building_flags::kRising)) return -1;
    const auto& t = t_.bin.buildings[b.type];
    auto pick = [&](const std::vector<int>& map, int k) {
        const int p = map.empty() ? k - 1 : (k >= 0 && std::size_t(k) < map.size() ? map[std::size_t(k)] : -1);
        return p >= 0 && p < ai.poseCount ? p : -1;
    };
    if ((b.flags & 0x30) && (b.flags & 0x40) && b.health * 2 >= std::int32_t(t.hitPoints)) {
        const int a = t.buildingAnimation;
        if (a >= 0 && a < formats::kMaxBuildingTypes) {
            const int k = b.animCounter / std::max(1, int(t_.bin.buildings[a].animationSpeed));
            if (k < t_.bin.buildingAnimationFrames[a]) return pick(ai.animFrames, k);
        }
        return -1;
    }
    if (t.specialBehavior == 14 || t.specialBehavior == 16) {
        // Walls and wall-linking turrets: the wall-link frame of MapRenderer::drawBuilding (the walls / linking
        // turrets on the four neighbouring cells), through the spec's "levels" (frame -> pose; the wall model
        // tools/models/wall.py: the arms shown, the turrets' wall stubs).
        return ai.levels.empty() ? -1 : pick(ai.levels, wallLinkFrame(w, t_, b));
    }
    if (t.specialBehavior == 5) {  // silo: min(spice * 4500 / capacity / 1500, N - 1), as the 2D main frame
        const auto& sd = w.sides()[std::size_t(b.side)];
        const int n = t.buildingArt >= 0 && t.buildingArt < formats::kMaxBuildingArt ? int(t_.bin.buildingArtDirections[t.buildingArt]) : 1;
        if (sd.maxStorage <= 0) return pick(ai.levels, 0);
        const auto lvl = std::uint64_t(std::uint32_t(sd.spice)) * 4500u / std::uint32_t(sd.maxStorage) / 1500u;
        return pick(ai.levels, int(std::min<std::uint64_t>(lvl, std::uint64_t(std::max(1, n) - 1))));
    }
    return -1;
}

void ModelRenderer::beginPalettes() {
    paletteData_.clear();
    frameSlots_.clear();
    static const bool keep = std::getenv("D2K_POSE_KEEP") != nullptr;  // (docs/memory.md: the cache as before 0.0.8)
    poses_.beginFrame(keep);
    render::mem::add(render::mem::Cat::Poses, std::int64_t(poses_.bytes()) - countedPoses_);
    countedPoses_ = std::int64_t(poses_.bytes());
}

int ModelRenderer::paletteFor(int mi, int anim, float time) {
    const formats::Model3D& m = models_[std::size_t(mi)];
    if (anim < 0 || m.skeleton.empty() || animOff_) return -1;
    const std::uint64_t key = (std::uint64_t(std::uint32_t(mi)) << 40) | (std::uint64_t(std::uint32_t(anim) & 0xFFFFF) << 20) |
                              std::uint64_t(std::uint32_t(std::lround(std::max(0.0f, time) * kPoseFps * 64.0f)) & 0xFFFFF);
    if (const auto it = frameSlots_.find(key); it != frameSlots_.end()) return it->second;
    const std::vector<float>* pose = poses_.find(key);
    if (!pose) {
        std::vector<float> pal;
        posePalette(m.skeleton, anim, time, pal);
        pal.shrink_to_fit();
        pose = &poses_.put(key, std::move(pal));
    }
    const int base = int(paletteData_.size() / 16);
    paletteData_.insert(paletteData_.end(), pose->begin(), pose->end());
    frameSlots_.emplace(key, base);
    return base;
}

// The skeleton wheel nodes of a model and their radii; needs the CPU mesh, so it runs at the upload,
// before MeshPart::slim drops the vertices (docs/memory.md).
void ModelRenderer::buildWheels(int mi) {
    const formats::Model3D& m = models_[std::size_t(mi)];
    if (wheels_.size() < models_.size()) wheels_.resize(models_.size());
    Wheels& wh = wheels_[std::size_t(mi)];
    if (!wh.built && !m.skeleton.empty()) {
        wh.built = true;
        std::vector<float> world;
        restWorld(m.skeleton, world);
        for (std::size_t n = 0; n < m.skeleton.nodes.size() && n < 255; ++n) {
            std::string nm = m.skeleton.nodes[n].name;
            for (char& c : nm) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (nm.rfind("wheel", 0) != 0 && nm.rfind("sprocket", 0) != 0 && nm.rfind("idler", 0) != 0) continue;
            float r[16], ri[16];
            mat4Mul(m.skeleton.place, &world[n * 16], r);
            if (!mat4Inverse(r, ri)) continue;
            // Radius: the farthest vertex bound to the node from its axle (the node's local x axis).
            const float ox = r[12], oy = r[13], oz = r[14];
            float axl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
            if (axl < 1e-6f) continue;
            const float axx = r[0] / axl, axy = r[1] / axl, axz = r[2] / axl;
            float rad = 0;
            for (const auto& v : m.body.tris) {
                if (v.joint[0] != n || v.weight[0] == 0) continue;
                const float dx = v.pos[0] - ox, dy = v.pos[1] - oy, dz = v.pos[2] - oz;
                const float along = dx * axx + dy * axy + dz * axz;
                rad = std::max(rad, std::sqrt(std::max(0.0f, dx * dx + dy * dy + dz * dz - along * along)));
            }
            if (rad < 0.5f) continue;
            // Track marks: a ground wheel's tyre (lateral extent of its vertices, round its axle centre).
            if (std::abs(axx) > 0.9f && nm.find("drum") == std::string::npos) {  // (a harvester's drum: no tyre)
                float x0 = 1e30f, x1 = -1e30f, ground = 1e30f;
                for (const auto& v : m.body.tris) {
                    ground = std::min(ground, v.pos[1]);
                    if (v.joint[0] != n || v.weight[0] == 0) continue;
                    x0 = std::min(x0, v.pos[0]), x1 = std::max(x1, v.pos[0]);
                }
                if (x1 > x0 && oy - rad <= ground + 0.3f * rad + 0.5f) {
                    if (contacts_.size() < models_.size()) contacts_.resize(models_.size());
                    contacts_[std::size_t(mi)].push_back({x0, x1, oz - rad, oz + rad, false});
                }
            }
            wh.node.push_back(int(n));
            wh.rest.insert(wh.rest.end(), r, r + 16);
            wh.restInv.insert(wh.restInv.end(), ri, ri + 16);
            wh.radius.push_back(rad);
        }
        if (!wh.node.empty()) SDL_Log("3D models: %s: %zu skeleton wheels", m.name.c_str(), wh.node.size());
    }
}

int ModelRenderer::wheelPalette(int mi, int anim, float /*time*/, float odometer, float spin) {
    const formats::Model3D& m = models_[std::size_t(mi)];
    if (m.skeleton.empty() || animOff_ || std::size_t(mi) >= wheels_.size()) return -1;
    const Wheels& wh = wheels_[std::size_t(mi)];
    if (wh.node.empty() || anim >= 0) return -1;  // (an animated pose - a docking harvester - keeps its palette)
    const int base = int(paletteData_.size() / 16);
    const std::size_t n = m.skeleton.nodes.size();
    static const float kId[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (std::size_t i = 0; i < n; ++i) paletteData_.insert(paletteData_.end(), kId, kId + 16);
    for (std::size_t w = 0; w < wh.node.size(); ++w) {
        // Forward = the hull's -z (north in the model), the wheel's top moves forward: about +x by -angle.
        // (Turning: a wheel left of the centre line runs forward in a right turn, render3d/model_drive.hpp.)
        const float a = -(odometer - spin * wh.rest[w * 16 + 12]) / wh.radius[w], c = std::cos(a), s = std::sin(a);
        const float rx[16] = {1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1};
        float t0[16], t1[16];
        mat4Mul(&wh.rest[w * 16], rx, t0);
        mat4Mul(t0, &wh.restInv[w * 16], t1);
        std::copy(t1, t1 + 16, paletteData_.begin() + std::ptrdiff_t((std::size_t(base) + std::size_t(wh.node[w])) * 16));
    }
    return base;
}

// This frame's palette -> vertex storage buffer 0 (grown as needed; at least one matrix so the
// binding is always valid).
bool ModelRenderer::uploadPalette(SDL_GPUCommandBuffer* cmd) {
    if (paletteData_.empty()) {
        static const float kId[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        paletteData_.assign(kId, kId + 16);
    }
    const std::uint32_t n = std::uint32_t(paletteData_.size() / 16);
    if (n > paletteCap_ || !palette_ || !paletteTb_) {
        if (palette_) SDL_ReleaseGPUBuffer(dev_, palette_);
        if (paletteTb_) SDL_ReleaseGPUTransferBuffer(dev_, paletteTb_);
        paletteCap_ = std::max<std::uint32_t>(256, n + n / 2);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
        bi.size = paletteCap_ * 64;
        palette_ = SDL_CreateGPUBuffer(dev_, &bi);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = paletteCap_ * 64;
        paletteTb_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
        if (!palette_ || !paletteTb_) {
            SDL_Log("3D models: joint palette buffer failed: %s", SDL_GetError());
            paletteCap_ = 0;
            return false;
        }
    }
    void* p = SDL_MapGPUTransferBuffer(dev_, paletteTb_, true);
    if (!p) return false;
    std::memcpy(p, paletteData_.data(), std::size_t(n) * 64);
    SDL_UnmapGPUTransferBuffer(dev_, paletteTb_);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    if (!cp) return false;
    SDL_GPUTransferBufferLocation src{paletteTb_, 0};
    SDL_GPUBufferRegion reg{palette_, 0, n * 64};
    SDL_UploadToGPUBuffer(cp, &src, &reg, true);
    SDL_EndGPUCopyPass(cp);
    return true;
}

SDL_GPUTexture* ModelRenderer::makeWhite() {
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = ci.height = ci.layer_count_or_depth = ci.num_levels = 1;
    SDL_GPUTexture* t = SDL_CreateGPUTexture(dev_, &ci);
    SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, 4, 0};
    SDL_GPUTransferBuffer* tb = t ? SDL_CreateGPUTransferBuffer(dev_, &ti) : nullptr;
    SDL_GPUCommandBuffer* cmd = tb ? gpuAcquire(dev_, "3D models white") : nullptr;
    if (void* p = cmd ? SDL_MapGPUTransferBuffer(dev_, tb, false) : nullptr) {
        std::memset(p, 0xFF, 4);
        SDL_UnmapGPUTransferBuffer(dev_, tb);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src{tb, 0, 0, 0};
        SDL_GPUTextureRegion reg{};
        reg.texture = t;
        reg.w = reg.h = reg.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &reg, false);
        SDL_EndGPUCopyPass(cp);
        gpuSubmit(cmd, "3D models white");
    } else if (cmd) {
        SDL_CancelGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
    return t;
}

bool ModelRenderer::ensurePipelines(SDL_GPUDevice* dev, const ModelFrame& f) {
    if (pipelineFailed_) return false;
    // (With the Reimagined pack always: its first model may come later, and making pipelines takes a frame or more.)
    const bool anyPbr = !overlayRoot_.empty() ||
                        std::any_of(models_.begin(), models_.end(), [](const formats::Model3D& m) { return m.hasPbrMaps(); });
    if (meshPipe_ && dev == dev_ && f.colorFormat == colorFmt_ && f.depthFormat == depthFmt_ && f.samples == samples_ &&
        f.aniso == aniso_ && pbrBuilt_ == anyPbr)
        return true;
    pbrBuilt_ = anyPbr;
    if (dev_ && dev != dev_) return false;  // one device per app
    dev_ = dev;
    if (!white_) {  // stands for every texture that is not there (an 1 x 1 white one)
        white_ = makeWhite();
        if (!white_) return false;
    }
    if (meshPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, meshPipe_);
    if (shadowPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, shadowPipe_);
    if (projShadowPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, projShadowPipe_);
    if (depthPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, depthPipe_);
    if (viewDepthPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, viewDepthPipe_);
    if (walkPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, walkPipe_);
    if (meshOpaquePipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, meshOpaquePipe_);
    if (silPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, silPipe_);
    for (SDL_GPUGraphicsPipeline* p : {pbrPipe_, pbrOpaquePipe_, pbrWalkPipe_, meshShellPipe_, pbrShellPipe_, meshSolidPipe_, pbrSolidPipe_, depthShellPipe_, viewDepthShellPipe_,
                                       walkShellPipe_, pbrWalkShellPipe_})
        if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
    meshShellPipe_ = pbrShellPipe_ = meshSolidPipe_ = pbrSolidPipe_ = depthShellPipe_ = viewDepthShellPipe_ = walkShellPipe_ = pbrWalkShellPipe_ = nullptr;
    meshPipe_ = shadowPipe_ = projShadowPipe_ = depthPipe_ = viewDepthPipe_ = walkPipe_ = meshOpaquePipe_ = silPipe_ = nullptr;
    pbrPipe_ = pbrOpaquePipe_ = pbrWalkPipe_ = nullptr;
    depthPipeFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    colorFmt_ = f.colorFormat;
    depthFmt_ = f.depthFormat;
    samples_ = f.samples;
    SDL_GPUShader* vs = createShader(dev_, ShaderId::ModelVs, 0, 1, 1);
    SDL_GPUShader* fsM = createShader(dev_, ShaderId::ModelFs, 4, 2, 1);
    SDL_GPUShader* fsS = createShader(dev_, ShaderId::ShadowFs, 3, 1);
    SDL_GPUShader* fsSil = createShader(dev_, ShaderId::SilhouetteFs, 3, 1);  // (as shadow_fs)
    SDL_GPUShader* vsS = createShader(dev_, ShaderId::ModelShadowVs, 0, 1, 1);
    // Reimagined models (PBR maps): only when a loaded model has them (Reimagined off: never created).
    SDL_GPUShader* fsP = anyPbr ? createShader(dev_, ShaderId::ModelPbrFs, 6, 3, 1) : nullptr;
    if (vs && fsM && fsS && vsS) {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = colorFmt_;
        ctd.blend_state.enable_blend = true;
        ctd.blend_state.color_blend_op = ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        // Captures start transparent. The 3D scene keeps its destination alpha.
        ctd.blend_state.src_alpha_blendfactor = sheet_ ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ZERO;
        ctd.blend_state.dst_alpha_blendfactor = sheet_ ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fsM;
        const VertexLayout layout;
        pi.vertex_input_state = layout.state();
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = sheet_ ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
        pi.rasterizer_state.enable_depth_clip = gpuDepthClip();
        pi.multisample_state.sample_count = samples_;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        pi.target_info.color_target_descriptions = &ctd;
        pi.target_info.num_color_targets = 1;
        pi.target_info.depth_stencil_format = depthFmt_;
        pi.target_info.has_depth_stencil_target = true;
        // Walkable cells (docs/3d-models.md "Walkable cells"): every mesh writes its stencil
        // reference where it is drawn (units on a building's walkable cells: that building's, all
        // else 0); walkPipe_ then draws those buildings' parts over the walkable cells except where
        // their own units are in front.
        // D2K_WALK_OFF=1: off (A/B screenshots).
        static const bool walkOff = [] {
            const char* e = std::getenv("D2K_WALK_OFF");
            return e && e[0] == '1';
        }();
        const bool stencil = !walkOff && (depthFmt_ == SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT ||
                                          depthFmt_ == SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT);
        if (stencil) {
            SDL_GPUStencilOpState st{};
            st.fail_op = st.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
            st.pass_op = SDL_GPU_STENCILOP_REPLACE;
            st.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
            pi.depth_stencil_state.enable_stencil_test = true;
            pi.depth_stencil_state.front_stencil_state = pi.depth_stencil_state.back_stencil_state = st;
            pi.depth_stencil_state.compare_mask = pi.depth_stencil_state.write_mask = 0xFF;
        }
        meshPipe_ = createPipeline(dev_, pi, "models meshPipe");
        auto withPbr = [&](SDL_GPUGraphicsPipeline*& out) {  // the same state with model_pbr_fs
            if (!fsP) return;
            pi.fragment_shader = fsP;
            out = createPipeline(dev_, pi, "models out");
            if (!out) SDL_Log("3D models: PBR pipeline failed: %s", SDL_GetError());
            pi.fragment_shader = fsM;
        };
        withPbr(pbrPipe_);
        {
            SDL_GPUColorTargetDescription opaque = ctd;
            opaque.blend_state = {};
            opaque.blend_state.enable_color_write_mask = !sheet_;  // the scene's alpha stays as before (blend: dst alpha kept)
            opaque.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
            pi.target_info.color_target_descriptions = &opaque;
            meshOpaquePipe_ = createPipeline(dev_, pi, "models meshOpaquePipe");
            withPbr(pbrOpaquePipe_);
            {  // the same for the models whose visible sides are known (Draw::shell)
                const auto cull = pi.rasterizer_state.cull_mode;
                pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
                if (!sheet_) {  // (the sheets leave the far sides out anyway)
                    meshShellPipe_ = createPipeline(dev_, pi, "models meshShellPipe");
                    withPbr(pbrShellPipe_);
                }
                // (No write mask either: the scene is opaque under every model, and a tile GPU can only leave out the ground
                // under a pixel that is replaced as a whole.)
                opaque.blend_state = {};
                const auto solid = [&](ShaderId id, SDL_GPUGraphicsPipeline*& out, Uint32 samplers, Uint32 uniforms) {
                    if (SDL_GPUShader* fs = createShader(dev_, id, samplers, uniforms, 1)) {
                        pi.fragment_shader = fs;
                        out = createPipeline(dev_, pi, "models solidPipe");
                        pi.fragment_shader = fsM;
                        SDL_ReleaseGPUShader(dev_, fs);
                    }
                };
                solid(ShaderId::ModelSolidFs, meshSolidPipe_, 4, 2);
                if (fsP) solid(ShaderId::ModelPbrSolidFs, pbrSolidPipe_, 6, 3);
                pi.rasterizer_state.cull_mode = cull;
            }
            pi.target_info.color_target_descriptions = &ctd;
        }
        if (stencil) {
            SDL_GPUStencilOpState st{};
            st.fail_op = st.depth_fail_op = st.pass_op = SDL_GPU_STENCILOP_KEEP;
            st.compare_op = SDL_GPU_COMPAREOP_NOT_EQUAL;
            pi.depth_stencil_state.front_stencil_state = pi.depth_stencil_state.back_stencil_state = st;
            pi.depth_stencil_state.write_mask = 0;
            walkPipe_ = createPipeline(dev_, pi, "models walkPipe");
            if (!walkPipe_) SDL_Log("3D models: walkable-cell pipeline failed: %s", SDL_GetError());
            withPbr(pbrWalkPipe_);
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;  // (for the simpler versions: Draw::level)
            walkShellPipe_ = createPipeline(dev_, pi, "models walkShellPipe");
            withPbr(pbrWalkShellPipe_);
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.depth_stencil_state.enable_stencil_test = false;
            pi.depth_stencil_state.compare_mask = pi.depth_stencil_state.write_mask = 0;
        }
        pi.fragment_shader = fsS;
        pi.depth_stencil_state.enable_depth_write = false;
        shadowPipe_ = createPipeline(dev_, pi, "models shadowPipe");
        if (fsSil) {  // setSilhouettes: where the model lies behind what is drawn (depth GREATER), no depth write
            pi.fragment_shader = fsSil;
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
            silPipe_ = createPipeline(dev_, pi, "models silPipe");
            if (!silPipe_) SDL_Log("3D models: silhouette pipeline failed: %s", SDL_GetError());
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            pi.fragment_shader = fsS;
        }
        // Projected shadows: depth-written and LESS, so overlapping shadow triangles (same plane)
        // darken the ground once.
        pi.vertex_shader = vsS;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        projShadowPipe_ = createPipeline(dev_, pi, "models projShadowPipe");
        if (!meshPipe_ || !shadowPipe_ || !projShadowPipe_) SDL_Log("3D models: pipeline failed: %s", SDL_GetError());
        SDL_Log("3D models: walkable cells %s", walkPipe_ ? "on (stencil)" : "off");
    }
    for (SDL_GPUShader* s : {vs, fsM, fsS, vsS, fsP, fsSil})
        if (s) SDL_ReleaseGPUShader(dev_, s);
    if (linear_ && f.aniso != aniso_) {  // a new anisotropy (Quality): a new sampler
        SDL_ReleaseGPUSampler(dev_, linear_);
        SDL_ReleaseGPUSampler(dev_, nearest_);
        linear_ = nearest_ = nullptr;
    }
    aniso_ = f.aniso;
    if (!nearest_) {
        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        nearest_ = SDL_CreateGPUSampler(dev_, &si);
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        si.max_lod = 1000.0f;
        si.address_mode_u = si.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        si.enable_anisotropy = gpuAnisotropy() && f.aniso > 1;  // Quality::aniso
        si.max_anisotropy = float(std::max(1, f.aniso));
        linear_ = SDL_CreateGPUSampler(dev_, &si);
    }
    if (!meshPipe_ || !shadowPipe_ || !projShadowPipe_ || !nearest_ || !linear_) {
        pipelineFailed_ = true;
        return false;
    }
    return true;
}

// Puts the models read since the last upload on the GPU (the start: all of them; later a type that appeared, loadPending)
// as one page: geometry + textures, then keeps only what picking needs on the CPU.
bool ModelRenderer::upload(SDL_GPUDevice* dev) {
    if (!dev || (dev_ && dev != dev_)) return false;
    // Both the scene and the Enhanced workshop sheet upload models here.
    if (onSite_ && siteKit_ < 0) {
        siteKit_ = int(models_.size());
        models_.push_back(render::site::makeCrane());
        finishModels(std::size_t(siteKit_));
    }
    if (uploadedModels_ >= models_.size()) return !pages_.empty();
    dev_ = dev;
    if (staged_) sendPage(~0u, true), sharper_.reset();  // (sharper textures under way)
    render::mem::checkpoint("3D models: upload starts");
    buildPage();
    const std::size_t pages = pages_.size();
    sendPage(~0u, true);
    account();
    render::mem::releaseFreeMemory();  // the full vertices and the staging copies
    render::mem::checkpoint("3D models uploaded");
    return pages_.size() > pages;
}

// A texture to make: GPU-ready levels (glTF packs: Model3D::colorTex / pbrTex / nrmTex, render3d/model_texture.*) or raw
// RGBA8 pixels (PS1 models), whose mip chain the GPU makes after the upload: a unit is a few dozen pixels across while its
// texture is 1-2k - without mips every pixel read far-apart texels (the model pass cost most of a frame, and shimmered).
struct StagedTexture {
    std::size_t model = 0;
    int map = 0;                                 // 0 colour, 1 PBR, 2 normals
    int level = 0;                               // GpuModel::levels[level - 1]'s sheet; 0 = the model's own
    const std::vector<std::uint32_t>* px = nullptr;  // raw RGBA8 (level 0)
    int w = 0, h = 0;
    PreparedTexture* prep = nullptr;             // or every level of this
    SDL_GPUTexture* tex = nullptr;               // once the first piece goes
    bool failed = false;
};
// Models read again for sharper textures (sharpen): only their textures are used.
struct ModelRenderer::Sharper {
    std::vector<std::pair<int, formats::Model3D>> models;
    std::future<void> work;
    std::atomic<bool> cancel{false};
    bool sending = false;
    ~Sharper() {
        cancel = true;
        if (work.valid()) work.wait();
    }
};
struct ModelRenderer::Staged {
    bool swap = false;  // textures for models that have some already (Sharper): shown when all are there
    std::vector<PackedVertex> v;
    std::vector<std::uint32_t> idx;
    std::vector<StagedTexture> tex;
    std::size_t firstModel = 0;
    // What to send, in order: pieces of the two buffers and bands of texture levels.
    struct Piece {
        const std::uint8_t* data;
        Uint32 size, offset;  // offset: in its buffer
        int kind;             // 0 vertices, 1 indices, 2 texture
        std::size_t tex;
        int level, y, h;      // rows of the level
        bool last;            // of its texture
    };
    std::vector<Piece> pieces;
    std::size_t next = 0;
    bool started = false;
    SDL_GPUBuffer *vb = nullptr, *ib = nullptr;
};

void ModelRenderer::stagePieces(Staged& st) {
    // Small pieces: a batch in the background sends a few MB per frame. Offsets in the staging buffer are 512-aligned (D3D12).
    constexpr std::size_t kPiece = 2u << 20;
    const auto buffer = [&](const void* data, std::size_t bytes, int kind) {
        for (std::size_t o = 0; o < bytes; o += kPiece)
            st.pieces.push_back({static_cast<const std::uint8_t*>(data) + o, Uint32(std::min(kPiece, bytes - o)), Uint32(o), kind, 0, 0, 0, 0, false});
    };
    if (!st.v.empty() && !st.idx.empty()) {
        buffer(st.v.data(), st.v.size() * sizeof(PackedVertex), 0);
        buffer(st.idx.data(), st.idx.size() * 4, 1);
    }
    for (std::size_t t = 0; t < st.tex.size(); ++t) {
        const StagedTexture& x = st.tex[t];
        const int levels = x.prep ? x.prep->levels : 1;
        for (int l = 0; l < levels; ++l) {
            const int h = x.prep ? x.prep->levelH(l) : x.h, rows = x.prep && x.prep->format != TexFormat::RGBA8 ? 4 : 1;
            const auto* data = x.prep ? x.prep->data.data() + x.prep->levelOffset(l) : reinterpret_cast<const std::uint8_t*>(x.px->data());
            const std::size_t bytes = x.prep ? x.prep->levelBytes(l) : std::size_t(x.w) * std::size_t(x.h) * 4;
            const int lines = (h + rows - 1) / rows;  // (of texels, or of 4 x 4 blocks)
            const std::size_t line = bytes / std::size_t(lines);
            const int step = std::max(1, int(kPiece / line));
            for (int y = 0; y < lines; y += step) {
                const int n = std::min(step, lines - y);
                st.pieces.push_back({data + std::size_t(y) * line, Uint32(std::size_t(n) * line), 0, 2, t, l, y * rows,
                                     std::min(n * rows, h - y * rows), l == levels - 1 && y + n == lines});
            }
        }
    }
}

void ModelRenderer::buildPage() {
    staged_ = std::make_unique<Staged>();
    Staged& st = *staged_;
    const std::size_t firstModel = st.firstModel = uploadedModels_;
    uploadedModels_ = models_.size();
    auto& v = st.v;
    auto& idx = st.idx;
    // Equal corners (bit for bit, as packed) share one vertex (per part).
    auto vertexHash = [&](std::uint32_t i) {
        std::uint64_t w[sizeof(PackedVertex) / 8], h = 1469598103934665603ull;
        std::memcpy(w, &v[i], sizeof w);
        for (const std::uint64_t k : w) h = (h ^ k) * 1099511628211ull, h ^= h >> 29;
        return std::size_t(h);
    };
    auto vertexEq = [&](std::uint32_t a, std::uint32_t b) { return std::memcmp(&v[a], &v[b], sizeof(PackedVertex)) == 0; };
    std::unordered_set<std::uint32_t, decltype(vertexHash), decltype(vertexEq)> seen(0, vertexHash, vertexEq);
    std::size_t backs = 0;  // vertices of turned copies (putShell)
    // plan: the model's Assemble parts (buildings; nullptr = none); body: p is the body the plan was
    // made from (its triangles' parts are known), else each triangle goes to the part that holds it.
    // gear: the running gear of the part's corners (vehicles; render3d/model_drive.hpp), in the same
    // vertex attributes (units have no Assemble parts).
    auto put = [&](const formats::MeshPart& mesh, const AssemblyPlan* plan = nullptr, bool body = false,
                   const std::vector<DriveAttr>* gear = nullptr) {
        Range r{std::uint32_t(idx.size()), std::uint32_t(mesh.tris.size())};
        const std::size_t firstVertex = v.size();
        seen.clear();
        seen.reserve(mesh.tris.size());
        float pa[4] = {};
        std::uint8_t pb[4] = {};
        for (std::size_t vi = 0; vi < mesh.tris.size(); ++vi) {
            const auto& x = mesh.tris[vi];
            if (plan && !plan->empty() && vi % 3 == 0) {
                int part = -1;
                if (body && vi / 3 < plan->bodyTris.size()) part = plan->bodyTris[vi / 3];
                else if (vi + 2 < mesh.tris.size()) {
                    float c[3];
                    for (int k = 0; k < 3; ++k) c[k] = (x.pos[k] + mesh.tris[vi + 1].pos[k] + mesh.tris[vi + 2].pos[k]) / 3.0f;
                    part = assemblyPartAt(*plan, c);
                }
                if (part >= 0) assemblyVertexAttrs(plan->parts[std::size_t(part)], pa, pb);
            }
            if (gear && vi < gear->size()) {
                std::copy((*gear)[vi].a, (*gear)[vi].a + 4, pa);
                std::copy((*gear)[vi].b, (*gear)[vi].b + 4, pb);
            }
            PackedVertex p{};
            std::copy_n(x.pos, 3, p.pos);
            std::copy_n(x.uv, 2, p.uv);
            for (int k = 0; k < 3; ++k) p.nrm[k] = std::int16_t(std::lround(std::clamp(x.nrm[k], -1.0f, 1.0f) * 32767.0f));
            for (int k = 0; k < 4; ++k) p.rgba[k] = std::uint8_t(std::lround(std::clamp(x.rgba[k], 0.0f, 1.0f) * 255.0f));
            const float params[4] = {x.house, x.lit, x.textured, x.oneSided};
            for (int k = 0; k < 4; ++k) p.params[k] = halfFloat(params[k]), p.part[k] = halfFloat(pa[k]);
            p.pbr[0] = halfFloat(x.gloss), p.pbr[1] = halfFloat(x.metal);
            std::memcpy(p.joint, x.joint, 4);
            std::memcpy(p.weight, x.weight, 4);
            std::memcpy(p.partB, pb, 4);
            const std::uint32_t at = std::uint32_t(v.size());
            v.push_back(p);
            const auto [it, added] = seen.insert(at);
            if (!added) v.pop_back();  // an equal corner is there already
            idx.push_back(*it);
        }
        r.verts = std::uint32_t(v.size() - firstVertex);
        return r;
    };
    // The sides of `mesh` (already put as `all`) that can be seen, as a range of its own (render3d/visible_sides.hpp).
    std::vector<std::uint32_t> usedBy;  // per vertex: the last shell that uses it (counted for D2K_FRAME_LOG)
    std::uint32_t shells = 0;
    auto putShell = [&](const formats::MeshPart& mesh, const Range& all) {
        Range r{std::uint32_t(idx.size()), 0};
        if (sheet_ || mesh.sides.size() * 3 != mesh.tris.size()) return r;
        const std::size_t own = v.size();
        seen.clear();
        visibleCorners(mesh.sides, [&](std::size_t corner, bool back) {
            const std::uint32_t i = idx[all.first + corner];
            if (!back) return idx.push_back(i);
            PackedVertex p = v[i];
            for (int c = 0; c < 3; ++c) p.nrm[c] = std::int16_t(-p.nrm[c]);
            v.push_back(p);
            const auto [it, added] = seen.insert(std::uint32_t(v.size() - 1));
            if (!added) v.pop_back();
            idx.push_back(*it);
        });
        r.count = std::uint32_t(idx.size()) - r.first;
        usedBy.resize(v.size(), 0);
        ++shells;
        for (std::size_t i = r.first; i < idx.size(); ++i)
            if (std::uint32_t& u = usedBy[idx[i]]; u != shells) u = shells, ++r.verts;
        backs += v.size() - own;
        return r;
    };
    // A range for the sheets' flat shadow (GpuModel::casts): of the corners that differ only in their look the first one.
    const auto casterKey = [&](std::uint32_t i) {
        const PackedVertex& p = v[i];
        std::array<std::uint32_t, 8> k{};
        std::memcpy(&k[0], p.pos, 12);
        std::memcpy(&k[3], p.joint, 4);
        std::memcpy(&k[4], p.weight, 4);
        std::memcpy(&k[5], p.part, 8);
        std::memcpy(&k[7], p.partB, 4);
        return k;
    };
    const auto casterHash = [&](std::uint32_t i) {
        std::uint64_t h = 1469598103934665603ull;
        for (const std::uint32_t k : casterKey(i)) h = (h ^ k) * 1099511628211ull, h ^= h >> 29;
        return std::size_t(h);
    };
    const auto casterEq = [&](std::uint32_t a, std::uint32_t b) { return casterKey(a) == casterKey(b); };
    // Joints that some clip makes much larger than the rest pose, e.g. the pool under a fallen soldier, which is a speck inside the
    // standing one: what hangs on them may be gone in a level (GpuModel::growing).
    const auto findGrowing = [&](const formats::Model3D::Skeleton& sk) {
        std::vector<char> grows(sk.nodes.size(), 0);
        std::vector<float> pal;
        for (std::size_t a = 0; a < sk.animations.size(); ++a) {
            const int steps = std::max(1, int(std::ceil(sk.animations[a].duration * 12)));
            for (int s = 0; s <= steps; ++s) {
                pal.clear();
                posePalette(sk, int(a), sk.animations[a].duration * float(s) / float(steps), pal);
                for (std::size_t n = 0; n < grows.size() && n * 16 + 16 <= pal.size(); ++n) grows[n] |= jointGrown(&pal[n * 16]);
            }
        }
        std::vector<int> out;
        for (std::size_t n = 0; n < grows.size(); ++n)
            if (grows[n]) out.push_back(int(n));
        return out;
    };
    // The triangles of `from` with fewer of them, no corner off by more than about `error`, put at `to.first` (the end of idx, or
    // in place at its end): how many indices. look: keep the normals and the texture in place too.
    auto simplify = [&](const Range& from, const Range& to, float error, bool look) {
        std::vector<std::uint32_t> in(idx.begin() + from.first, idx.begin() + from.first + from.count), out(in.size());
        const auto [lo, hi] = std::minmax_element(in.begin(), in.end());
        const std::uint32_t base = *lo, n = *hi - base + 1;
        for (std::uint32_t& i : in) i -= base;
        std::vector<float> attr;
        if (look)
            for (std::uint32_t i = base; i < base + n; ++i) {
                for (int k = 0; k < 3; ++k) attr.push_back(float(v[i].nrm[k]) / 32767.0f);
                attr.insert(attr.end(), {v[i].uv[0], v[i].uv[1]});
            }
        constexpr float weight[5] = {0.5f, 0.5f, 0.5f, 1, 1};
        // Nearly every triangle of a soldier has corners of its own (flat shading, texture seams): those may be drawn together, and
        // loose bits smaller than the error go. Where two joints or two paints meet, the seam stays: it opens when the soldier moves.
        std::vector<unsigned char> seam(n, 0);
        {
            const auto place = [&](std::uint32_t i) {
                std::array<std::uint32_t, 3> k{};
                std::memcpy(k.data(), v[base + i].pos, 12);
                return k;
            };
            const auto kind = [&](std::uint32_t i) {
                const PackedVertex& p = v[base + i];
                std::array<std::uint8_t, 16> k{};
                std::memcpy(&k[0], p.joint, 4), std::memcpy(&k[4], p.weight, 4), std::memcpy(&k[8], p.params, 8);
                return k;
            };
            std::vector<std::uint32_t> order(in);
            std::sort(order.begin(), order.end());
            order.erase(std::unique(order.begin(), order.end()), order.end());
            std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return place(a) < place(b); });
            for (std::size_t i = 0, j; i < order.size(); i = j) {
                bool mixed = false;
                for (j = i + 1; j < order.size() && place(order[j]) == place(order[i]); ++j) mixed |= kind(order[j]) != kind(order[i]);
                if (mixed)
                    for (std::size_t k = i; k < j; ++k) seam[order[k]] = meshopt_SimplifyVertex_Protect;
            }
        }
        constexpr unsigned options = meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPermissive | meshopt_SimplifyPrune;
        out.resize(look ? meshopt_simplifyWithAttributes(out.data(), in.data(), in.size(), v[base].pos, n, sizeof(PackedVertex), attr.data(),
                                                         sizeof weight, weight, 5, seam.data(), 0, error, options, nullptr)
                        : meshopt_simplifyWithAttributes(out.data(), in.data(), in.size(), v[base].pos, n, sizeof(PackedVertex), nullptr, 0,
                                                         nullptr, 0, seam.data(), 0, error, options, nullptr));
        // (in an order that lets the chip reuse the corners it has just worked out)
        if (!out.empty()) meshopt_optimizeVertexCache(out.data(), out.data(), out.size(), n);
        idx.resize(to.first);
        for (const std::uint32_t i : out) idx.push_back(base + i);
        return out.size();
    };
    auto putCast = [&](GpuModel& g, const Range& drawn, float error = 0) {
        if (!drawn.count) return;
        std::unordered_set<std::uint32_t, decltype(casterHash), decltype(casterEq)> places(drawn.verts, casterHash, casterEq);
        Range r{std::uint32_t(idx.size()), drawn.count};
        for (std::uint32_t k = 0; k < drawn.count; ++k) idx.push_back(*places.insert(idx[drawn.first + k]).first);
        if (error > 0) r.count = std::uint32_t(simplify(r, r, error, false));
        g.casts.push_back({drawn, {r.first, r.count, std::uint32_t(places.size())}});
    };
    auto addSoldierLevels = [&](GpuModel& g) {
        g.firstSoldier = int(g.levels.size());
        for (const float error : kSoldierError) {
            GpuModel::Level l;
            l.size = kSoldierPixels / error;
            l.body.first = std::uint32_t(idx.size());
            l.body.count = std::uint32_t(simplify(g.body, l.body, error, true));
            ++shells;
            usedBy.resize(v.size(), 0);
            for (std::size_t i = l.body.first; i < idx.size(); ++i)
                if (std::uint32_t& u = usedBy[idx[i]]; u != shells) u = shells, ++l.body.verts;
            if (!l.body.count) break;
            g.levels.push_back(l);
            ++g.soldierLevels;
            putCast(g, l.body, error);
        }
    };
    // A level of detail (Model3D::Level): corners of the full part `all` / `upper` (place, joints, running gear) with a surface of their own.
    std::size_t levelTris = 0, levelBytes = 0, withLevels = 0;
    auto putLevel = [&](formats::Model3D::Level& l, const Range& all, const Range& upper, bool maps) {
        GpuModel::Level out;
        out.size = l.size;
        const auto base = std::uint32_t(v.size());
        for (const auto& c : l.corners) {
            PackedVertex p = v[idx[(c.from & formats::Model3D::Level::kTurret ? upper : all).first + (c.from & ~formats::Model3D::Level::kTurret)]];
            for (int k = 0; k < 3; ++k) p.nrm[k] = std::int16_t(std::lround(std::clamp(c.nrm[k], -1.0f, 1.0f) * 32767.0f));
            std::copy_n(c.uv, 2, p.uv);
            for (int k = 0; k < 3; ++k) p.rgba[k] = std::uint8_t(std::lround(std::clamp(c.rgb[k], 0.0f, 1.0f) * 255.0f));
            p.rgba[3] = 255;
            p.params[0] = halfFloat(maps && c.textured ? 0.0f : c.house);  // (maps: the paint is in the sheet)
            p.params[2] = halfFloat(c.textured ? 1.0f : 0.0f), p.params[3] = halfFloat(0.0f);
            if (c.gloss >= 0) p.pbr[0] = halfFloat(c.gloss), p.pbr[1] = halfFloat(c.metal);
            v.push_back(p);
        }
        for (auto [tris, range] : {std::pair{&l.body, &out.body}, std::pair{&l.turret, &out.turret}}) {
            *range = {std::uint32_t(idx.size()), std::uint32_t(tris->size()), 0};
            std::vector<bool> used(l.corners.size());
            for (const std::uint32_t i : *tris) {
                idx.push_back(base + i);
                range->verts += !used[i];
                used[i] = true;
            }
            levelTris += tris->size() / 3;
        }
        return out;
    };
    auto putLevels = [&](std::vector<formats::Model3D::Level>& from, GpuModel& g, std::size_t mi, const Range& all, const Range& upper, bool maps) {
        const int first = int(g.levels.size());
        if (maps && std::any_of(from.begin(), from.end(), [](const auto& l) { return l.pbrTex.empty() || l.nrmTex.empty(); })) from.clear();
        for (auto& l : from) {
            g.levels.push_back(putLevel(l, all, upper, maps));
            PreparedTexture* sheets[3] = {&l.colorTex, &l.pbrTex, &l.nrmTex};
            for (int k = 0; k < (maps ? 3 : 1); ++k) {
                st.tex.push_back({mi, k, int(g.levels.size()), nullptr, sheets[k]->w, sheets[k]->h, sheets[k]});
                levelBytes += sheets[k]->bytes();
            }
        }
        return std::pair{first, int(g.levels.size()) - first};
    };
    // Assemble build-up (render/building_assemble.hpp): the parts of every building model.
    assembly_.resize(models_.size());
    std::vector<int> emp(empBarracks_.begin(), empBarracks_.end());
    for (const std::vector<int>* list : {&buildingModel_, &buildingDamaged_, &emp})
        for (const int mi : *list)
            if (mi >= int(firstModel) && std::size_t(mi) < models_.size() && assembly_[std::size_t(mi)].empty())
                assembly_[std::size_t(mi)] = planAssembly(models_[std::size_t(mi)]);
    {
        int plans = 0, parts = 0;
        for (std::size_t k = firstModel; k < assembly_.size(); ++k)
            if (!assembly_[k].empty()) ++plans, parts += int(assembly_[k].parts.size());
        if (plans) SDL_Log("3D models: Assemble parts for %d building models (%.1f parts each)", plans, double(parts) / plans);
    }
    // Running gear (render3d/model_drive.hpp): the wheels and track links of the unit models.
    std::vector<char> isUnit(models_.size(), 0);
    if (empTank_.model >= int(firstModel)) isUnit[empTank_.model] = 1;
    for (const int mi : unitModel_)
        if (mi >= int(firstModel) && std::size_t(mi) < models_.size()) isUnit[std::size_t(mi)] = 1;
    for (std::size_t mi = firstModel; mi < models_.size(); ++mi) {
        auto& m = models_[mi];
        const AssemblyPlan* plan = assembly_[mi].empty() ? nullptr : &assembly_[mi];
        DriveGear gear, lodGear;
        static const bool gearOff = std::getenv("D2K_GEAR_OFF") != nullptr;  // A/B checks: no running gear
        if (isUnit[mi] && !plan && !gearOff) {
            std::vector<std::uint8_t> skip(m.skeleton.nodes.size(), 0);  // skeleton wheel nodes turn themselves
            for (std::size_t k = 0; k < skip.size(); ++k) {
                std::string nm = m.skeleton.nodes[k].name;
                for (char& c : nm) c = char(std::tolower(static_cast<unsigned char>(c)));
                skip[k] = nm.rfind("wheel", 0) == 0 || nm.rfind("sprocket", 0) == 0 || nm.rfind("idler", 0) == 0;
            }
            gear = planDriveGear({&m.body, &m.house}, skip);
            if (!m.lodBody.empty()) lodGear = planDriveGear({&m.lodBody, &m.lodHouse}, skip);
            if (contacts_.size() < models_.size()) contacts_.resize(models_.size());
            contacts_[mi] = !gear.contacts.empty() ? gear.contacts : lodGear.contacts;
            if (!gear.empty() || !lodGear.empty()) {
                const std::string lod = m.lodBody.empty() ? std::string()
                                                          : ", simplified " + std::to_string(lodGear.wheels) + " / " +
                                                                std::to_string(lodGear.loops) + " (" + std::to_string(lodGear.links) + ")";
                SDL_Log("3D models: %s running gear: %d wheels, %d track loops (%d links)%s", m.name.c_str(), gear.wheels, gear.loops,
                        gear.links, lod.c_str());
            }
        }
        auto gearOf = [](const DriveGear& dg, std::size_t k) {
            return k < dg.parts.size() && !dg.parts[k].empty() ? &dg.parts[k] : nullptr;
        };
        GpuModel g;
        g.anchor = m.anchor;
        g.body = put(m.body, plan, true, gearOf(gear, 0));
        g.turret = put(m.turret, plan);
        g.shellBody = putShell(m.body, g.body);
        g.shellTurret = putShell(m.turret, g.turret);
        g.shadow = put(m.shadow);
        g.house = put(m.house, plan, false, gearOf(gear, 1));
        // Once for the Devastator. Cut at upload so every frame, paint variant
        // and shadow pass uses the same textured edges, with no CPU work per face.
        for (int type = 0; type < int(unitModel_.size()) && type < t_.bin.unitCount; ++type) {
            if (unitModel_[type] != int(mi) || t_.bin.units[type].specialBehavior != game::behaviour::kDevastator) continue;
            ScrapMeshes pieces;
            for (const auto* mesh : {&m.body, &m.turret, &m.house}) fracture(*mesh, pieces);
            crumple(pieces);
            for (const auto& cut : pieces) {
                auto& shape = g.scrap.emplace_back();
                for (const auto& corner : cut.tris) {
                    shape.low = std::min(shape.low, corner.pos[1]);
                    shape.high = std::max(shape.high, corner.pos[1]);
                }
                shape.mesh = put(cut);
            }
            break;
        }
        for (const auto& bp : m.bodyPoses) g.bodyPoses.push_back(put(bp, plan));
        const bool maps = m.hasPbrMaps();
        g.ownLevels = putLevels(m.levels, g, mi, g.body, g.turret, maps).second;
        for (std::size_t k = 0; k < m.poseLevels.size() && k < g.bodyPoses.size(); ++k)
            g.poseLevels.push_back(putLevels(m.poseLevels[k], g, mi, g.bodyPoses[k], g.turret, maps));
        withLevels += g.ownLevels > 0;
        std::memcpy(g.pivot, m.turretPivot, sizeof g.pivot);
        g.point = m.pointSample;
        g.houseOnTurret = m.houseOnTurret;
        g.projectShadow = m.shadow.empty();
        g.emissive = m.emissiveInAlpha;
        bool anyVertex = false;
        g.jointBox.assign(m.skeleton.nodes.size(), {});
        const auto grow = [](GpuModel::Box& b, const float* p) {
            for (int k = 0; k < 3; ++k) b.lo[k] = std::min(b.lo[k], p[k]), b.hi[k] = std::max(b.hi[k], p[k]);
        };
        for (const formats::MeshPart* part : {&m.body, &m.turret, &m.house})
            for (const auto& vx : part->tris) {
                bool held = false;  // (a turret is drawn without joints)
                for (int k = 0; k < 4 && part != &m.turret; ++k)
                    if (vx.weight[k] && vx.joint[k] < g.jointBox.size()) grow(g.jointBox[vx.joint[k]], vx.pos), held = true;
                if (!held && part != &m.turret) grow(g.bodyBox, vx.pos);
                if (part != &m.body) grow(g.turretBox, vx.pos);
                g.radius = std::max(g.radius, vx.pos[0] * vx.pos[0] + vx.pos[2] * vx.pos[2]);
                g.top = std::max(g.top, vx.pos[1]);
                g.bottom = anyVertex ? std::min(g.bottom, vx.pos[1]) : vx.pos[1];
                anyVertex = true;
            }
        g.radius = std::sqrt(g.radius);
        if (!m.turret.empty()) g.radius += 2 * std::hypot(m.turretPivot[0], m.turretPivot[2]);
        if (isUnit[mi] && anyVertex) buildProfile(g, {&m.body, &m.turret, &m.house});
        const auto texture = [&](int map, PreparedTexture& ready, const std::vector<std::uint32_t>& raw, int w, int h) {
            if (!ready.empty()) st.tex.push_back({mi, map, 0, nullptr, ready.w, ready.h, &ready});
            else if (!raw.empty() && w > 0 && h > 0) st.tex.push_back({mi, map, 0, &raw, w, h});
            else return false;
            return true;
        };
        const auto cutOut = [](const std::vector<std::uint32_t>& t) { return std::any_of(t.begin(), t.end(), [](std::uint32_t p) { return p >> 24 < 0x80; }); };
        const auto oneSided = [](const formats::MeshPart& p) { return std::any_of(p.tris.begin(), p.tris.end(), [](const auto& x) { return x.oneSided > 0.5f; }); };
        g.uncut = !(m.colorTex.empty() ? cutOut(m.texture) : m.colorTex.cut);
        g.solid = g.shellBody.count && g.uncut && !oneSided(m.body) && !oneSided(m.turret) && !oneSided(m.house);
        // Reimagined models: also the PBR maps (model_pbr_fs) and the simplified version.
        if (texture(0, m.colorTex, m.texture, m.texW, m.texH) && m.hasPbrMaps()) {
            texture(1, m.pbrTex, m.pbrTexture, m.pbrW, m.pbrH);
            texture(2, m.nrmTex, m.normalTexture, m.nrmW, m.nrmH);
        }
        if (!m.lodBody.empty()) {
            g.lodBody = put(m.lodBody, plan, false, gearOf(lodGear, 0));
            g.lodTurret = put(m.lodTurret, plan);
            g.lodShellBody = putShell(m.lodBody, g.lodBody);
            g.lodShellTurret = putShell(m.lodTurret, g.lodTurret);
            g.lodHouse = put(m.lodHouse, plan, false, gearOf(lodGear, 1));
            g.hasLod = true;
        }
        static const bool soldiersFull = std::getenv("D2K_SOLDIERS_FULL") != nullptr;  // check: always the full model
        if (sheet_ && g.projectShadow) {
            for (const Range* r : {&g.body, &g.turret, &g.lodBody, &g.lodTurret}) putCast(g, *r);
            for (const Range& r : g.bodyPoses) putCast(g, r);
            for (const auto& l : g.levels) putCast(g, l.body), putCast(g, l.turret);
            if (!machineryOnly_ && !m.skeleton.empty() && g.levels.empty() && g.body.count && !g.turret.count && !soldiersFull) {
                g.growing = findGrowing(m.skeleton);
                addSoldierLevels(g);
            }
        }
        if (!overlayRoot_.empty()) uploadFactory(int(mi), g, isUnit[mi] != 0, idx);
        gpu_.push_back(g);
    }
    for (std::size_t k = firstModel; k < assembly_.size(); ++k)
        std::vector<std::uint16_t>().swap(assembly_[k].bodyTris);  // only the parts stay (Effects)
    seen.clear();
    seen.rehash(0);
    if (!v.empty() && !idx.empty())
        SDL_Log("3D models: %zu triangles, %zu vertices after sharing equal corners (%.1f MB)", idx.size() / 3, v.size(),
                double(v.size() * sizeof(PackedVertex) + idx.size() * 4) / 1048576.0);
    std::size_t known = 0, all = 0, visible = 0;
    for (std::size_t mi = firstModel; mi < gpu_.size(); ++mi)
        if (const GpuModel& g = gpu_[mi]; g.shellBody.count)
            ++known, all += g.body.count + g.turret.count, visible += g.shellBody.count + g.shellTurret.count;
    if (known)
        SDL_Log("3D models: visible sides known for %zu of %zu models: %zu of %zu triangles (%zu vertices for backs)", known,
                gpu_.size() - firstModel, visible / 3, all / 3, backs);
    if (withLevels)
        SDL_Log("3D models: levels of detail for %zu of %zu models: %zu triangles, sheets of %.1f MB", withLevels, gpu_.size() - firstModel, levelTris,
                double(levelBytes) / 1048576.0);
    stagePieces(st);
    // (A batch cannot know whether the game has a repair pad: always.)
    if (part_ || !serviceRigs_.empty()) sampleServices(firstModel);
    // What stays on the CPU: positions for picking / roofs (MeshPart::slim); nothing of the parts only
    // the GPU draws (shadow polygons, pose meshes, simplified versions). The textures go once they are sent.
    for (std::size_t mi = firstModel; mi < models_.size(); ++mi) {
        auto& m = models_[mi];
        buildWheels(int(mi));  // (reads the body's vertices)
        buildLife(int(mi));    // (too)
        for (formats::MeshPart* part : {&m.body, &m.turret, &m.house}) part->slim();
        for (formats::MeshPart* part : {&m.shadow, &m.lodBody, &m.lodTurret, &m.lodHouse}) part->release();
        for (auto& bp : m.bodyPoses) bp.release();
    }
}

static SDL_GPUTextureFormat textureFormat(const PreparedTexture* t) {
    return !t || t->format == TexFormat::RGBA8 ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
           : t->format == TexFormat::BC1       ? SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM
           : t->format == TexFormat::BC3       ? SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM
                                               : SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM;
}
static std::int64_t mapBytes(int w, int h, int levels, SDL_GPUTextureFormat f) {
    std::int64_t n = 0;
    for (int l = 0; l < levels; ++l) n += SDL_CalculateGPUTextureFormatSize(f, Uint32(std::max(1, w >> l)), Uint32(std::max(1, h >> l)), 1);
    return n;
}

// Sends up to maxBytes of the page buildPage made; true when nothing is left. wait: each part is waited for, so the staging
// memory stays at one buffer (the start of a game: the whole pack in one, ~1.3 GB, exceeds Direct3D 12's limit on small
// cards, and all of it alive until the frame completed doubled the memory; docs/memory.md). Without it the GPU works
// through them in order before any later draw.
bool ModelRenderer::sendPage(std::uint32_t maxBytes, bool wait) {
    ++lookEpoch_;
    if (!staged_) return true;
    Staged& st = *staged_;
    if (!st.started) {
        st.started = true;
        if (!st.v.empty() && !st.idx.empty()) {
            SDL_GPUBufferCreateInfo bi{};
            bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            bi.size = Uint32(st.v.size() * sizeof(PackedVertex));
            st.vb = SDL_CreateGPUBuffer(dev_, &bi);
            bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
            const Uint32 vbytes = bi.size;
            bi.size = Uint32(st.idx.size() * 4);
            st.ib = st.vb ? SDL_CreateGPUBuffer(dev_, &bi) : nullptr;
            if (st.vb && !st.ib) SDL_ReleaseGPUBuffer(dev_, st.vb);
            if (st.ib) {
                gpuBufBytes_ += std::int64_t(vbytes) + std::int64_t(bi.size);
                pages_.push_back({st.vb, st.ib});
                for (std::size_t mi = st.firstModel; mi < gpu_.size(); ++mi) gpu_[mi].vb = st.vb, gpu_[mi].ib = st.ib;
            } else {
                SDL_Log("3D models: vertex buffers of %.1f MB failed: %s", double(vbytes + bi.size) / 1048576.0, SDL_GetError());
                st.next = st.pieces.size();
            }
        }
    }
    const auto use = [&](StagedTexture& x) {
        GpuModel& g = gpu_[x.model];
        if (x.level) {
            GpuModel::Level& l = g.levels[std::size_t(x.level - 1)];
            (x.map == 0 ? l.tex : x.map == 1 ? l.pbrTex : l.nrmTex) = x.tex;
            return;
        }
        SDL_GPUTexture*& slot = x.map == 0 ? g.tex : x.map == 1 ? g.pbrTex : g.nrmTex;
        GpuModel::Map& map = g.maps[std::size_t(x.map)];
        if (slot) {
            gpuTexBytes_ -= mapBytes(map.w, map.h, map.levels, map.format);
            SDL_ReleaseGPUTexture(dev_, slot);
        }
        slot = x.tex;
        map = {x.w, x.h, x.prep ? x.prep->levels : 1, textureFormat(x.prep)};
        if (x.map == 0) g.texDensity = x.prep ? x.prep->density : 0, g.texFuller = x.prep && x.prep->fuller;
    };
    const auto make = [&](StagedTexture& x) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = textureFormat(x.prep);
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = Uint32(x.w);
        ci.height = Uint32(x.h);
        ci.layer_count_or_depth = 1;
        ci.num_levels = x.prep ? Uint32(x.prep->levels) : 1;
        if (!x.prep && (x.w > 1 || x.h > 1)) {
            for (int m = std::max(x.w, x.h); m > 1; m >>= 1) ++ci.num_levels;
            ci.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;  // SDL_GenerateMipmapsForGPUTexture blits into the levels
        }
        x.tex = SDL_CreateGPUTexture(dev_, &ci);
        if (!x.tex) {
            x.failed = true;
            SDL_Log("3D models: texture %dx%d failed: %s", x.w, x.h, SDL_GetError());
            return;
        }
        gpuTexBytes_ += x.prep ? std::int64_t(x.prep->bytes()) : render::mem::textureBytes(x.w, x.h, 4.0, int(ci.num_levels));
        if (!st.swap) use(x);
    };
    const auto align = [](Uint32 x) { return (x + 511u) & ~511u; };
    const Uint32 kChunk = wait ? 64u << 20 : std::max(maxBytes, 2u << 20);
    SDL_GPUTransferBuffer* tb = nullptr;
    std::uint64_t sent = 0;
    while (st.next < st.pieces.size() && sent < maxBytes) {
        const std::size_t i = st.next;
        std::size_t j = i;
        Uint32 size = 0;
        while (j < st.pieces.size() && (j == i || align(size) + st.pieces[j].size <= kChunk)) size = align(size) + st.pieces[j++].size;
        st.next = j;
        sent += size;
        if (!tb) {
            SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, std::max(size, kChunk), 0};
            tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
        }
        SDL_GPUCommandBuffer* cmd = tb ? gpuAcquire(dev_, "3D models upload") : nullptr;
        auto* p = cmd ? static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(dev_, tb, false)) : nullptr;
        if (p) {
            Uint32 off = 0;
            for (std::size_t k = i; k < j; off += st.pieces[k++].size) {
                off = align(off);
                std::memcpy(p + off, st.pieces[k].data, st.pieces[k].size);
            }
            SDL_UnmapGPUTransferBuffer(dev_, tb);
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
            off = 0;
            for (std::size_t k = i; k < j; off += st.pieces[k++].size) {
                off = align(off);
                const Staged::Piece& pc = st.pieces[k];
                if (pc.kind < 2) {
                    SDL_GPUTransferBufferLocation src{tb, off};
                    SDL_GPUBufferRegion reg{pc.kind == 0 ? st.vb : st.ib, pc.offset, pc.size};
                    SDL_UploadToGPUBuffer(cp, &src, &reg, false);
                    continue;
                }
                StagedTexture& x = st.tex[pc.tex];
                if (!x.tex && !x.failed) make(x);
                if (!x.tex) continue;
                SDL_GPUTextureTransferInfo src{tb, off, 0, 0};  // tightly packed
                SDL_GPUTextureRegion reg{};
                reg.texture = x.tex;
                reg.mip_level = Uint32(pc.level);
                reg.y = Uint32(pc.y);
                reg.w = Uint32(x.prep ? x.prep->levelW(pc.level) : x.w);
                reg.h = Uint32(pc.h);
                reg.d = 1;
                SDL_UploadToGPUTexture(cp, &src, &reg, false);
            }
            SDL_EndGPUCopyPass(cp);
            for (std::size_t k = i; k < j; ++k)
                if (const Staged::Piece& pc = st.pieces[k]; pc.kind == 2 && pc.last && !st.tex[pc.tex].prep && st.tex[pc.tex].tex &&
                                                            (st.tex[pc.tex].w > 1 || st.tex[pc.tex].h > 1))
                    SDL_GenerateMipmapsForGPUTexture(cmd, st.tex[pc.tex].tex);
            if (!wait) {
                gpuSubmit(cmd, "3D models upload");
            } else if (SDL_GPUFence* fence = gpuSubmitWithFence(cmd, "3D models upload")) {
                SDL_WaitForGPUFences(dev_, true, &fence, 1);
                SDL_ReleaseGPUFence(dev_, fence);
            }
        } else {
            if (cmd) SDL_CancelGPUCommandBuffer(cmd);
            SDL_Log("3D models: upload buffer of %u bytes failed: %s", size, SDL_GetError());
        }
        for (std::size_t k = i; k < j; ++k)  // the CPU copies of the textures that are through
            if (const Staged::Piece& pc = st.pieces[k]; pc.kind == 2 && pc.last && st.tex[pc.tex].prep)
                std::vector<std::uint8_t>().swap(st.tex[pc.tex].prep->data);
        if (!wait) break;  // (its staging buffer is in use now)
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
    if (st.next < st.pieces.size()) return false;
    if (st.swap)
        for (StagedTexture& x : st.tex)
            if (x.tex) use(x);
    for (std::size_t mi = st.firstModel; mi < models_.size(); ++mi) {
        auto& m = models_[mi];
        for (auto* t : {&m.texture, &m.pbrTexture, &m.normalTexture}) std::vector<std::uint32_t>().swap(*t);
        for (auto* t : {&m.colorTex, &m.pbrTex, &m.nrmTex}) std::vector<std::uint8_t>().swap(t->data);
        std::vector<formats::Model3D::Level>().swap(m.levels);
        std::vector<std::vector<formats::Model3D::Level>>().swap(m.poseLevels);
    }
    staged_.reset();
    return true;
}

// The texels per world px every model of this frame's draws needs (after collect).
void ModelRenderer::noteTextureNeed(const ModelFrame& f) {
    for (const Draw& d : draws_) {
        if (d.shadowOnly || d.model < 0 || std::size_t(d.model) >= gpu_.size()) continue;
        const float zoom = f.mapView.zoom > 0 ? f.mapView.zoom
                                              : f.camera ? f.camera->pixelsPerUnit(f.camera->depthOf(Vec3{d.bodyM.m[12], d.bodyM.m[13], d.bodyM.m[14]})) : 0;
        GpuModel& g = gpu_[std::size_t(d.model)];
        if (d.level && g.levels[std::size_t(d.level - 1)].tex && farFromFull(g, zoom * f.pixelScale)) continue;  // (drawn with its level's sheet)
        g.texNeed = std::max(g.texNeed, kTexelsPerPixel * zoom);
    }
}

void ModelRenderer::sharpen(const ModelFrame& f) {
    if (texCaps_.detail <= 0 || !dev_) return;
    if (sharper_) {
        if (!sharper_->sending) {
            if (sharper_->work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            sharper_->work.get();
            staged_ = std::make_unique<Staged>();
            staged_->swap = true;
            staged_->firstModel = models_.size();
            for (auto& [mi, m] : sharper_->models) {
                PreparedTexture* maps[3] = {&m.colorTex, &m.pbrTex, &m.nrmTex};
                for (int k = 0; k < 3; ++k)
                    if (!maps[k]->empty()) staged_->tex.push_back({std::size_t(mi), k, 0, nullptr, maps[k]->w, maps[k]->h, maps[k]});
            }
            stagePieces(*staged_);
            sharper_->sending = true;
        }
        if (!sendPage(4u << 20, false)) return;
        sharper_.reset();
        account();
        return;
    }
    if (streamFrame_ % 16 || batch_) return;  // (new models first)
    // What is on screen now decides; a model out of view for a while counts as one in the middle of it.
    const float middle = kTexelsPerPixel * (f.mapView.zoom > 0 ? f.mapView.zoom : f.camera ? f.camera->pixelsPerUnit(f.camera->distance()) : 0);
    std::vector<std::pair<float, int>> coarse;
    bool softened = false;
    for (std::size_t mi = 0; mi < gpu_.size(); ++mi) {
        GpuModel& g = gpu_[mi];
        const float need = g.texNeed;
        g.texNeed = 0;
        if (g.texDensity <= 0 || mi >= origin_.size() || origin_[mi].first.empty()) continue;
        if (need > g.texDensity * 1.1f && g.texFuller) coarse.push_back({need / g.texDensity, int(mi)});
        // Four times as sharp as needed for ten seconds (coming closer again takes one more read then).
        g.texFar = std::max(need, middle) * 4.0f < g.texDensity ? g.texFar + 1 : 0;
        if (g.texFar > 40 && !softened) {
            softened = true;  // (one model per look)
            g.texFar = 0;
            soften(g, 1);
        }
    }
    if (softened) account();
    if (coarse.empty()) return;
    std::sort(coarse.rbegin(), coarse.rend());
    constexpr std::size_t kModels = 4;
    if (coarse.size() > kModels) coarse.resize(kModels);
    sharper_ = std::make_unique<Sharper>();
    struct Read { int model; std::string file; GltfAdjust adjust; };
    std::vector<Read> reads;
    for (const auto& [by, mi] : coarse) {
        Read r{mi, origin_[std::size_t(mi)].first, adjustFor(origin_[std::size_t(mi)].first, origin_[std::size_t(mi)].second)};
        r.adjust.prepareTextures = true;
        r.adjust.levels = false;
        r.adjust.texCaps = texCaps_;
        r.adjust.texCaps.detail = by * gpu_[std::size_t(mi)].texDensity;
        reads.push_back(std::move(r));
        sharper_->models.emplace_back(mi, formats::Model3D{});
    }
    sharper_->work = std::async(std::launch::async, [reads = std::move(reads), sh = sharper_.get()] {
        for (std::size_t i = 0; i < reads.size() && !sh->cancel; ++i) {
            formats::Model3D m;
            std::string err;
            if (loadGltfModel(reads[i].file, reads[i].adjust, m, err)) {
                auto& to = sh->models[i].second;
                to.colorTex = std::move(m.colorTex), to.pbrTex = std::move(m.pbrTex), to.nrmTex = std::move(m.nrmTex);
            }
        }
    });
}

// Drops the sharpest `levels` levels of a model's textures: copies the others into smaller ones on the GPU.
void ModelRenderer::soften(GpuModel& g, int levels) {
    ++lookEpoch_;
    SDL_GPUCommandBuffer* cmd = gpuAcquire(dev_, "3D models textures");
    if (!cmd) return;
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    bool any = false;
    SDL_GPUTexture** const slots[3] = {&g.tex, &g.pbrTex, &g.nrmTex};
    for (int k = 0; k < 3; ++k) {
        GpuModel::Map& m = g.maps[std::size_t(k)];
        if (!*slots[k] || m.levels <= levels + 2 || std::min(m.w, m.h) >> levels < 64) continue;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = m.format;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = Uint32(m.w >> levels);
        ci.height = Uint32(m.h >> levels);
        ci.layer_count_or_depth = 1;
        ci.num_levels = Uint32(m.levels - levels);
        SDL_GPUTexture* t = SDL_CreateGPUTexture(dev_, &ci);
        if (!t) continue;
        for (int l = 0; l < m.levels - levels; ++l) {
            const SDL_GPUTextureLocation from{*slots[k], Uint32(l + levels), 0, 0, 0, 0}, to{t, Uint32(l), 0, 0, 0, 0};
            SDL_CopyGPUTextureToTexture(cp, &from, &to, Uint32(m.w >> (l + levels)), Uint32(m.h >> (l + levels)), 1, false);
        }
        gpuTexBytes_ -= mapBytes(m.w, m.h, m.levels, m.format);
        SDL_ReleaseGPUTexture(dev_, *slots[k]);
        *slots[k] = t;
        m = {m.w >> levels, m.h >> levels, m.levels - levels, m.format};
        gpuTexBytes_ += mapBytes(m.w, m.h, m.levels, m.format);
        if (k == 0) any = true;
    }
    SDL_EndGPUCopyPass(cp);
    gpuSubmit(cmd, "3D models textures");
    if (any) g.texDensity /= float(1 << levels), g.texFuller = true;
}

void ModelRenderer::prepare(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) {
    draws_.clear();
    if (!active() || !ensurePipelines(dev, f)) return;
    if (!f.camera) abNextFrame();  // (Enhanced: Renderer3D counts its own frames)
    // Types that appeared since (pending, docs/memory.md): read now, uploaded below as a page of their own.
    if (f.world && !streaming_) loadPending(*f.world, f.breaches);
    upload(dev);
    if (f.world && streaming_) stream(*f.world, f.breaches, f.shroudOn);
    if (streaming_) sharpen(f);
    if (pages_.empty()) return;
    beginPalettes();
    const Uint64 t0 = SDL_GetTicksNS();
    const std::uint64_t made = poses_.made();
    levelMemory_.nextFrame();
    collect(f);
    noteTextureNeed(f);
    sortDraws();
    uploadPalette(cmd);
    // D2K_ANIM_STATS=1: animation cost, logged every 120 frames (docs/3d-models.md "Animation").
    static const bool stats = [] {
        const char* e = std::getenv("D2K_ANIM_STATS");
        return e && e[0] == '1';
    }();
    if (stats) {
        static double ns = 0;
        static long frames = 0, posed = 0, drawsN = 0, mats = 0, misses = 0;
        ns += double(SDL_GetTicksNS() - t0);
        ++frames;
        drawsN += long(draws_.size());
        for (const Draw& d : draws_) posed += d.palette >= 0 || d.bodyPose >= 0;
        mats += long(paletteData_.size() / 16);
        misses += long(poses_.made() - made);
        if (frames == 120) {
            SDL_Log("3D models: %.1f models drawn, %.1f posed, %.1f palette matrices (%.1f KB) per frame; %zu poses cached "
                    "(%.2f new per frame); collect + palette %.3f ms per frame",
                    double(drawsN) / 120, double(posed) / 120, double(mats) / 120, double(mats) / 120 * 64 / 1024, poses_.size(),
                    double(misses) / 120, ns / 120 / 1e6);
            ns = 0;
            frames = posed = drawsN = mats = misses = 0;
        }
    }
}

void ModelRenderer::drawnFacing(const game::Unit& u, int type, float& body, float& turret) const {
    const bool barrel = type >= 0 && type < formats::kMaxUnitTypes && t_.bin.units[type].barrelArt >= 0;
    body = float(u.facing & 31);
    turret = float((barrel ? u.facingTurret : u.facing) & 31);
    // (A carryall's cargo is drawn with the carrier's slot: only the unit's own type is eased.)
    if (const render::SmoothDrive::Out* d = drive_ && type == u.type ? drive_->out(u.side, u.index) : nullptr) {
        body = d->facing;  // Smooth driving: the drawn path's facings (also with Classic effects)
        turret = barrel ? d->turret : d->facing;
    } else if (const render::Effects::UnitVisual* v = fx_ && type == u.type ? fx_->unitVisual(u.side, u.index) : nullptr) {
        body = v->facing;
        turret = barrel ? v->turret : v->facing;
    }
}

// The flyer mesh is authored over a horizontal ground plane. Pitch about
// its centre so the booster stays on axis through the whole launch.
Mat4 ModelRenderer::missilePivot(int mi, float scale) const {
    float x0 = 0, x1 = 0, z0 = 0, z1 = 0;
    if (std::size_t(mi) >= gpu_.size() || !planBounds(models_[std::size_t(mi)], x0, z0, x1, z1)) return {};
    const auto& g = gpu_[std::size_t(mi)];
    return scaleXYZ(scale, scale, scale) * translate(-.5f * (x0 + x1), -.5f * (g.top + g.bottom), 0);
}

// A single model and material from inside the shaft into free flight. Packs
// without the flyer retain the palace's self-contained animated mesh.
void ModelRenderer::drawLaunch(Draw& palace, int side, float frame) {
    const auto pm = std::size_t(palace.model);
    const auto& rig = *anim_[pm].launch;
    const int mi = unitModelFor(static_cast<std::uint8_t>(t_.bin.groupIds[19]), side);
    if (mi < 0 || std::size_t(mi) >= gpu_.size() || models_[std::size_t(mi)].ps1 || pm >= fit_.size()) return;
    const auto& m = models_[pm];
    const auto a = std::find_if(m.anchors.begin(), m.anchors.end(),
                                [](const auto& p) { return p.name == render::kDeathHandHatch; });
    if (a == m.anchors.end()) return;
    const int k = std::clamp(int(frame), 0, int(rig.lift.size()) - 1);
    const float h = std::lerp(rig.lift[k], rig.lift[std::min(k + 1, int(rig.lift.size()) - 1)], frame - float(k));
    const auto p = palace.bodyM * Vec4{a->pos[0], a->pos[1], a->pos[2], 1.f};
    const float scale = a->size * fit_[pm][0];
    Draw missile;
    missile.model = mi;
    missile.air = true;
    missile.shadowOnly = palace.shadowOnly;
    std::copy_n(palace.house, 3, missile.house);
    missile.bodyM = translate(p.x, p.y + scale * h, p.z) * yawM(facingAngle(0)) *
                    pitchM(std::atan2(1.f, 0.f)) * missilePivot(mi, scale);
    missile.turretM = missile.bodyM;
    missile.plane[3] = palace.plane[3];
    missile.shadowM = translate(p.x, missile.plane[3] + .6f, p.z);
    // Keep the shutters, but leave the sprite parts at their tiny rest pose.
    // Copy first: occupied and idle buildings can share a cached pose.
    const std::size_t at = paletteData_.size(), n = m.skeleton.nodes.size() * 16;
    const std::size_t start = std::size_t(palace.palette) * 16;
    if (start + n > at) return;
    paletteData_.resize(at + n);
    std::copy_n(paletteData_.data() + start, n, paletteData_.data() + at);
    palace.palette = int(at / 16);
    const Mat4 identity{};
    for (int j : rig.nodes) std::copy_n(identity.m, 16, paletteData_.data() + at + std::size_t(j) * 16);
    draws_.push_back(missile);
}

static bool missileLeg(const ModelHook& models, const Terrain& terr, const game::World& w, const game::Unit& u,
                       render::DeathHandLeg& leg) {
    if (!render::deathHandLeg(w, u, leg)) return false;
    if (leg.palace >= 0) {
        std::vector<ModelHook::AnchorWorld> points;
        if (models.buildingAnchors(w, terr, u.side, leg.palace, render::kDeathHandHatch, points) && !points.empty()) {
            const auto& p = points.front().pos;
            leg.hatch = render::EffectAnchor{p.x, p.z, p.y - terr.height(p.x, p.z), points.front().size};
        }
    }
    return true;
}

bool ModelRenderer::unitPlacement(const Terrain& terr, const game::World& w, const game::Unit& u, int type, float height,
                                  bool flying, Mat4& body, Mat4& turret, Mat4& tilt, Vec3& at, Walkout* path) const {
    if (type < 0 || type >= int(unitModel_.size()) || spriteInfantry(type)) return false;
    const int mi = unitModelFor(type, u.side);
    if (mi < 0 || mi >= int(models_.size())) return false;
    // Sub-pixel (the tick interpolation's positions, render/motion.hpp): whole pixels made a soldier walking
    // 1 px per tick step at the tick rate (20 Hz at GameSpeed 75) instead of gliding.
    float gx = float(u.posX) / 65536.0f, gy = float(u.posY) / 65536.0f;
    if (!flying && u.state == game::UnitState::LeavingBuilding && type == u.type &&
        type < formats::kMaxUnitTypes && t_.bin.units[type].isInfantry) {
        const auto offset = barracksOffset(w, u);
        gx += offset.east;
        gy += offset.south;
    }
    if (!flying && !serviceOffsets_.empty() && factoryWorld_ == &w) {
        const auto it = serviceOffsets_.find(u.side * game::kMaxObjectsUnlimited + u.index);
        if (it != serviceOffsets_.end() && it->second.born == u.bornTick) {
            gx += it->second.offset.x;
            gy += it->second.offset.z;
        }
    }
    // On a building's deck (a refinery's dock pad, a repair pad): on top of it, not inside it. A
    // docking harvester backs onto the refinery's inlet (dockOffset); the deck stays its dock cell's.
    const int cellX = int(std::floor(gx / 32)), cellY = int(std::floor(gy / 32));
    // The Death Hand (render/death_hand_flight.hpp): its 2D path drawn as a climb out of the silo, nose up, and a
    // dive onto the target, nose down.
    if (render::DeathHandLeg leg; flying && type == u.type && missileLeg(*this, terr, w, u, leg)) {
        const float pitch = render::deathHandPitch(leg, gy);
        const float scale = render::deathHandScale(leg, gy);
        const float blend = render::hatchWeight(leg, leg.refY - gy);
        float h = 0;
        render::deathHandPoint(leg, gx, gy, height, gx, gy, h, smoothMotion_ ? tickPhase_ : 1.f);
        float ground = flightGround(terr, gx, gy, height);
        if (blend) ground += blend * (terr.height(leg.hatch->x, leg.hatch->y) - ground);
        at = Vec3{gx, ground + h, gy};
        tilt = Mat4{};
        body = translate(at.x, at.y, at.z) * yawM(facingAngle(leg.climb ? 0 : 16)) * pitchM(pitch);
        if (leg.hatch) body = body * missilePivot(mi, scale);
        turret = body;
        return true;
    }
    if (float ox, oz; !flying && dockOffset(w, u, mi, gx, gy, ox, oz)) gx += ox, gy += oz;
    // Flyers: above the flight ground (render3d/flight.hpp: clear of nearby cliffs, no jumps at their edges).
    Walkout local{terr};
    if (!path) path = &local;
    const bool walker = type < formats::kMaxUnitTypes && t_.bin.units[type].isInfantry;
    const float sole = !walker && mi < int(gpu_.size()) ? std::max(0.f, -gpu_[mi].bottom) : 0.f;
    bool serviceDeck = false;
    const float deck = !flying && active() ? deckAt(w, gx, gy, cellX, cellY, walker ? path : nullptr, sole, &serviceDeck) : 0;
    float ground = !flying                               ? terr.height(gx, gy) + deck
                         : (u.flags & 0x40) && type == u.type ? landingGround(terr, w, u, gx, gy)
                                                              : flyerGround(terr, u);
    const bool leaving = !flying && !departures_.empty() && leaveBay(u, gx, gy, ground);
    if (flying) height += flyerHang(w, u, type, height);
    at = Vec3{gx, ground + height, gy};
    // Ground vehicles lean with the slope. A frame-map pose supplies its own placement.
    const UnitPose placement = unitPose(u, type, mi);
    tilt = Mat4{};
    if (!flying && !placement.framed) {
        const float e = 8;
        const Vec3 n = normalize(Vec3{terr.height(gx - e, gy) - terr.height(gx + e, gy), 2 * e,
                                      terr.height(gx, gy - e) - terr.height(gx, gy + e)});
        tilt = tiltTo(n);
    }
    float bodyF = 0, turretF = 0;
    drawnFacing(u, type, bodyF, turretF);
    if (leaving) turretF = bodyF;
    if (flying && (u.flags & 0x140))  // eased flyer facing (easeInfantryYaw)
        if (const auto it = infantryYaw_.find(std::uint32_t(u.side) << 16 | std::uint32_t(u.index));
            it != infantryYaw_.end() && it->second.type == -2 - int(u.type)) {
            const float d = it->second.yaw - bodyF;
            bodyF += d, turretF += d;
        }
    body = translate(at.x, at.y, at.z) * tilt * yawM(facingAngle(bodyF));
    if (flying) {
        // Carried cargo (a delivery's cargo, drawn with its carrier's slot, or a unit a carryall picked up): hung
        // rigidly under the carrier's drawn body - the same height difference as before, but through the carrier's
        // matrix, so it banks / sways with it (flyer motion) and never slides against it (a picked-up unit's own
        // interpolation slid it across the carryall over the pickup tick). Without flyer motion this is the
        // carrier's translate * yaw: the cargo stays where it was drawn.
        const game::Unit* carrier = type != u.type ? &u : ((u.flags & 0x140) == 0x100 ? carrierOf(w, u) : nullptr);
        Mat4 cb, ct, ctilt;
        Vec3 cat;
        if (carrier && unitPlacement(terr, w, *carrier, carrier->type, flyerAltitude(*carrier), true, cb, ct, ctilt, cat)) {
            // (heights above each one's flight ground, hang included: the same ground for both but at the pickup)
            float lx = 0, ly = 0;
            const float d = height - (cat.y - landingGround(terr, w, *carrier, lx, ly));
            float cbF = 0, ctF = 0;
            drawnFacing(*carrier, carrier->type, cbF, ctF);
            if (const auto it = infantryYaw_.find(std::uint32_t(carrier->side) << 16 | std::uint32_t(carrier->index));
                it != infantryYaw_.end() && it->second.type == -2 - int(carrier->type))
                cbF = it->second.yaw;
            body = cb * translate(0, d, 0);
            turretF += cbF - bodyF;  // (facing as its carrier: dragCargo copies it; the turret keeps its offset)
            bodyF = cbF;
            at = Vec3{body.m[12], body.m[13], body.m[14]};
        } else if (const FlyerMotion* fm = type == u.type ? flyerState(u) : nullptr) {
            // Flyer motion (render3d/flyer_motion.hpp): bank / pitch about the model's middle, hover bob / drift.
            const FlyerMotion::Pose p = fm->pose(float(flyClock_));
            const float yaw = facingAngle(bodyF);
            const float rx = std::cos(yaw), rz = std::sin(yaw);  // the right of the heading (facing 0 = north, -z)
            const float pc = std::size_t(mi) < gpu_.size() ? 0.5f * (gpu_[std::size_t(mi)].top + gpu_[std::size_t(mi)].bottom) : 0.0f;
            body = translate(at.x + rx * p.drift, at.y + p.bob, at.z + rz * p.drift) * yawM(yaw) * translate(0, pc, 0) *
                   rollM(p.roll) * pitchM(p.pitch) * translate(0, -pc, 0);
        }
    }
    // Vehicle animation: Modern (render/vehicle_motion.hpp): the hull's pitch / roll about its
    // ground origin, its bounce and its recoil against the last shot; the turret recoils further.
    float turretKick = 0;
    if (const render::VehicleMotion::Pose* vp = vm_ && !flying ? vm_->pose(u.side, u.index) : nullptr) {
        body = translate(at.x - vp->shotX * vp->recoil, at.y + vp->lift + vp->tremble, at.z - vp->shotY * vp->recoil) * tilt *
               yawM(facingAngle(bodyF)) * rollM(vp->roll) * pitchM(vp->pitch);
        turretKick = vp->turretRecoil;
    }
    // Do not change a factory departure or a neighbouring building's ramp.
    if (!flying && !walker && !leaving && (deck == 0 || serviceDeck) && !serviceBays_.empty() && factoryWorld_ == &w) {
        const ServiceBay* pad = nullptr;
        float range = 100.f * 100.f;
        for (const auto& [id, bay] : serviceBays_) {
            if (bay.last != factoryFrame_) continue;
            const float dx = gx - bay.origin.x, dz = gy - bay.origin.z;
            if (dx * dx + dz * dz < range) {
                range = dx * dx + dz * dz;
                pad = &bay;
            }
        }
        if (pad) {
            if (const auto it = surfaces_.find(mi); it != surfaces_.end()) {
                const auto& rig = serviceRigs_.at(pad->model);
                const float y = body.m[13];
                it->second[0].ride(body, {pad->origin, rig.arms[0].scale}, deck);
                at.y += body.m[13] - y;
            }
        }
    }
    if (placement.framed) {
        tilt = Mat4{};
        body = framedPlacement(u, type, placement, at);
    }
    // Infantry size (setInfantryScale): the soldier grown about his ground origin (the feet stay on the ground).
    if (infantryScale_ != 1.0f && !flying && type >= 0 && type < formats::kMaxUnitTypes && t_.bin.units[type].isInfantry) {
        Mat4 g;
        g.m[0] = g.m[5] = g.m[10] = infantryScale_;
        body = body * g;
    }
    const formats::Model3D& m = models_[std::size_t(mi)];
    turret = body * translate(m.turretPivot[0], m.turretPivot[1], m.turretPivot[2]) * yawM(facingAngle(turretF - bodyF)) *
             translate(0, 0, turretKick) * translate(-m.turretPivot[0], -m.turretPivot[1], -m.turretPivot[2]);
    return true;
}

// Where a flyer comes down (owner 2026-11-27: the delivered harvester jumped at the release). Its flight ground
// (render3d/flight.hpp), low down blended onto the ground a unit is drawn on there - a building's deck included (a
// free harvester is dropped onto the refinery's dock pad). A delivery carryall over its drop cell is also drawn
// moved onto the cell's centre as it comes down (smoothstep from 40 px to 10 px of altitude; back as it climbs):
// carryallDrop puts the unit there, wherever in the cell the carryall stopped, so its cargo touches down exactly
// where the ground unit is drawn the next frame. gx / gy: the drawn position, moved.
float ModelRenderer::landingGround(const Terrain& terr, const game::World& w, const game::Unit& u, float& gx, float& gy) const {
    gx = float(u.posX) / 65536.0f, gy = float(u.posY) / 65536.0f;
    const float cr = terr.flight().smoother.cruise(terr, u);  // (smoothed cruising ground, render3d/flight.hpp)
    const float alt = flyerAltitude(u);
    const float t = std::clamp((alt - 10.0f) / 30.0f, 0.0f, 1.0f), low = 1 - t * t * (3 - 2 * t);
    if (low <= 0 || !active()) return flightGround(terr, gx, gy, alt, 0, &cr);
    const bool carryall = u.type >= 0 && u.type < int(t_.bin.unitCount) && t_.bin.units[u.type].specialBehavior == game::behaviour::kCarryall;
    if (carryall && (u.flags & 0x800)) {  // a delivery's carryall (kDelivery): over its drop cell
        gx += (float(u.blockToX & 0xff) * 32 + 16 - gx) * low;
        gy += (float(u.blockToY & 0xff) * 32 + 16 - gy) * low;
    }
    const float deck = deckAt(w, gx, gy, int(std::floor(gx / 32)), int(std::floor(gy / 32)));
    return flightGround(terr, gx, gy, alt, deck, &cr);
}

const game::Unit* ModelRenderer::carrierOf(const game::World& w, const game::Unit& u) const {
    if (!(u.flags & 0x100) || (u.flags & 0x40) || u.side < 0 || u.side >= int(w.sides().size())) return nullptr;
    const auto& side = w.sides()[std::size_t(u.side)];
    for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
        const auto& c = side.units[std::size_t(i)];
        if (c.alive && (c.flags & 0x40) && (c.flags & 0x100) && c.enemyIndex == u.index && c.type >= 0 &&
            c.type < int(t_.bin.unitCount) && t_.bin.units[c.type].specialBehavior == game::behaviour::kCarryall)
            return &c;
    }
    return nullptr;
}

const FlyerMotion* ModelRenderer::flyerState(const game::Unit& u) const {
    if (!flyerMotion() || !(u.flags & 0x40)) return nullptr;
    const auto it = flyers_.find(std::uint32_t(u.side) << 16 | std::uint32_t(u.index));
    return it != flyers_.end() && it->second.type == u.type && it->second.frame == flyFrame_ ? &it->second.m : nullptr;
}

// Flyer motion (render3d/flyer_motion.hpp): once per drawn frame, before the draws, every flyer with a model
// (not the Death Hand: its own climb / dive) steps its motion from its drawn position, height and eased facing.
// The render clock advances by the frame time while the game runs (paused: everything holds).
void ModelRenderer::updateFlyers(const ModelFrame& f, const game::World& w) {
    if (!flyerMotion()) {
        flyers_.clear();
        return;
    }
    const float dt = flyRunning_ ? std::clamp(f.frameDt, 0.0f, 0.1f) : 0.0f;
    flyClock_ += double(dt);
    ++flyFrame_;
    auto stepOne = [&](std::size_t si, int ui, const game::Unit& u) {
        if (!u.alive || !(u.flags & 0x40) || (u.flags & 0x200000) || !hasUnitModel(u.type)) return;
        if (render::DeathHandLeg leg; render::deathHandLeg(w, u, leg)) return;
        const int mi = unitModelFor(u.type, u.side);
        easeInfantryYaw(f, u, u.type, mi, unitPose(u, u.type, mi));  // (this frame's eased facing; addUnit's call then changes nothing)
        float bodyF = float(u.facing & 31), turretF = 0;
        drawnFacing(u, u.type, bodyF, turretF);
        if (const auto it = infantryYaw_.find(std::uint32_t(si) << 16 | std::uint32_t(ui));
            it != infantryYaw_.end() && it->second.type == -2 - int(u.type))
            bodyF = it->second.yaw;
        FlyerMotion::Input in;
        in.x = float(u.posX) / 65536.0f;
        in.y = float(u.posY) / 65536.0f;
        in.alt = flyerAltitude(u);
        in.yaw = facingAngle(bodyF);
        in.frigate = t_.bin.units[u.type].specialBehavior == game::behaviour::kFrigate;
        FlyerEntry& e = flyers_[std::uint32_t(si) << 16 | std::uint32_t(ui)];
        if (e.type != u.type || e.frame + 1 != flyFrame_) e.m.reset(in, float(ui % 97) * 0.731f);
        e.type = u.type;
        e.frame = flyFrame_;
        e.m.step(in, dt);
        if (static const bool log = std::getenv("D2K_FLYER_LOG") != nullptr; log) {  // (checks: one line per flyer per frame)
            const FlyerMotion::Pose fp = e.m.pose(float(flyClock_));
            SDL_Log("FLY t=%u #%d type %d spd %.1f acc %.0f yawr %.2f roll %.2f pitch %.2f hover %.2f bob %.2f alt %.0f", w.gameTicks(), ui, int(u.type),
                    e.m.speed, e.m.accel, e.m.yawRate, fp.roll * 57.3f, fp.pitch * 57.3f, e.m.hover, fp.bob, in.alt);
        }
    };
    // Render-only ghost flyers (FlyerGhosts, index 2000+): first handed the motion state of the craft they were (before a
    // new unit in that pool slot takes it over), then stepped like any flyer after the real ones.
    auto adoptGhosts = [&](const std::vector<game::Unit>& gu, auto&& origIndex) {
        for (std::size_t k = 0; k < gu.size(); ++k) {
            const std::uint32_t nk = std::uint32_t(gu[k].side) << 16 | std::uint32_t(gu[k].index);
            const std::uint32_t ok = std::uint32_t(gu[k].side) << 16 | std::uint32_t(origIndex(k));
            const auto from = flyers_.find(ok);
            if (flyers_.find(nk) == flyers_.end() && from != flyers_.end() && from->second.type == gu[k].type && from->second.frame + 1 == flyFrame_)
                flyers_[nk] = from->second;
        }
    };
    if (f.ghosts) adoptGhosts(f.ghosts->units(), [&](std::size_t k) { return f.ghosts->origIndex(k); });
    if (f.flyerFade) adoptGhosts(f.flyerFade->ghosts(), [&](std::size_t k) { return f.flyerFade->origIndex(k); });
    for (std::size_t si = 0; si < w.sides().size(); ++si) {
        const auto& side = w.sides()[si];
        for (int ui = side.firstUnit; ui >= 0; ui = side.nextObject(ui)) stepOne(si, ui, side.units[std::size_t(ui)]);
    }
    if (f.ghosts)
        for (const game::Unit& g : f.ghosts->units())
            if (g.side >= 0 && g.side < int(w.sides().size())) stepOne(std::size_t(g.side), g.index, g);
    if (f.flyerFade)
        for (const game::Unit& g : f.flyerFade->ghosts())
            if (g.side >= 0 && g.side < int(w.sides().size())) stepOne(std::size_t(g.side), g.index, g);
    std::erase_if(flyers_, [&](const auto& kv) { return kv.second.frame != flyFrame_; });
}

// Height profile of a unit model (GpuModel::under / over): every triangle rasterized into kProfileRes px columns
// (column centres inside its plan-view projection, plus its corners), keeping the lowest and the highest point.
void ModelRenderer::buildProfile(GpuModel& g, std::initializer_list<const formats::MeshPart*> parts) {
    constexpr float R = GpuModel::kProfileRes;
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (const formats::MeshPart* part : parts)
        for (std::size_t k = 0; k < part->corners(); ++k) {
            const float* p = part->pos(k);
            x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), z0 = std::min(z0, p[2]), z1 = std::max(z1, p[2]);
        }
    if (x0 > x1 || z0 > z1) return;
    g.profX0 = std::floor(x0 / R) * R, g.profZ0 = std::floor(z0 / R) * R;
    g.profW = int(std::floor((x1 - g.profX0) / R)) + 1, g.profH = int(std::floor((z1 - g.profZ0) / R)) + 1;
    if (g.profW > 512 || g.profH > 512) {  // (not a unit-sized model)
        g.profW = g.profH = 0;
        return;
    }
    const std::size_t n = std::size_t(g.profW) * std::size_t(g.profH);
    g.under.assign(n, std::numeric_limits<float>::infinity());
    g.over.assign(n, -std::numeric_limits<float>::infinity());
    auto put = [&](int ix, int iz, float y) {
        if (ix < 0 || iz < 0 || ix >= g.profW || iz >= g.profH) return;
        const std::size_t i = std::size_t(iz) * std::size_t(g.profW) + std::size_t(ix);
        g.under[i] = std::min(g.under[i], y);
        g.over[i] = std::max(g.over[i], y);
    };
    for (const formats::MeshPart* part : parts)
        for (std::size_t k = 0; k + 2 < part->corners(); k += 3) {
            const float* a = part->pos(k);
            const float* b = part->pos(k + 1);
            const float* c = part->pos(k + 2);
            for (const float* p : {a, b, c}) put(int(std::floor((p[0] - g.profX0) / R)), int(std::floor((p[2] - g.profZ0) / R)), p[1]);
            const float den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
            if (std::abs(den) < 1e-6f) continue;  // edge-on from above (its corners are in)
            const int ix0 = int(std::floor((std::min({a[0], b[0], c[0]}) - g.profX0) / R));
            const int ix1 = int(std::floor((std::max({a[0], b[0], c[0]}) - g.profX0) / R));
            const int iz0 = int(std::floor((std::min({a[2], b[2], c[2]}) - g.profZ0) / R));
            const int iz1 = int(std::floor((std::max({a[2], b[2], c[2]}) - g.profZ0) / R));
            for (int iz = iz0; iz <= iz1; ++iz)
                for (int ix = ix0; ix <= ix1; ++ix) {
                    const float px = g.profX0 + (float(ix) + 0.5f) * R, pz = g.profZ0 + (float(iz) + 0.5f) * R;
                    const float l0 = ((b[2] - c[2]) * (px - c[0]) + (c[0] - b[0]) * (pz - c[2])) / den;
                    const float l1 = ((c[2] - a[2]) * (px - c[0]) + (a[0] - c[0]) * (pz - c[2])) / den;
                    const float l2 = 1 - l0 - l1;
                    if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                    put(ix, iz, l0 * a[1] + l1 * b[1] + l2 * c[1]);
                }
        }
}

// Carried cargo (owner 2026-11-25: a carried harvester cut through the PS1 carryall; 2026-11-27: it hung far below
// the carryall). The simulation keeps the cargo 10 px under its carrier (World::dragCargo, a delivery's cargo at
// posZ - 10 px), as the sprites do; a model's height is more than that. The separation the pair needs is measured
// on the two height profiles (both share the facing, so model space lines up): the cargo is raised until, in some
// column, its top comes within kHangGap of the carrier's underside - snug under the fuselage, not under the lowest
// point of the whole craft (the Reimagined carryall's gantry legs at its tail hang 4 px below its belly, behind the
// cargo). Render-only: between 40 px and 10 px of carrier height (smoothstep) the missing separation moves from the
// cargo (lowered in the air) to the carrier (lifted near the ground), so a delivery still touches down on its cell and
// a pickup lands the carryall on the cargo's roof.
float ModelRenderer::hangExtra(int carrierType, int cargoType) const {
    auto model = [&](int t) -> const GpuModel* {
        if (t < 0 || t >= int(unitModel_.size())) return nullptr;
        const int mi = unitModel_[std::size_t(t)];
        return mi >= 0 && mi < int(gpu_.size()) ? &gpu_[std::size_t(mi)] : nullptr;
    };
    const GpuModel* c = model(carrierType);
    const GpuModel* v = model(cargoType);
    if (!c || !v) return 0;
    const std::uint32_t key = std::uint32_t(carrierType) << 16 | std::uint32_t(cargoType & 0xffff);
    if (const auto it = hangPair_.find(key); it != hangPair_.end()) return it->second;
    constexpr float kSimHang = 10, kHangGap = 3;  // px: the simulation's hang, the air under the belly
    float sep = v->top - c->bottom;               // (the bounding boxes: the PS1 models, as before)
    // The PS1 models keep the bounding-box fit (their carryall's open frame would take the small harvester in).
    static const bool boxes = std::getenv("D2K_CARGO_HANG_BOX") != nullptr;  // A/B: the old bounding-box fit
    if (!boxes && source_ == Source::Pack && c->profW > 0 && v->profW > 0) {
        constexpr float R = GpuModel::kProfileRes;
        static const bool maxFit = std::getenv("D2K_CARGO_HANG_MAXFIT") != nullptr;  // A/B: the maximum of the columns
        std::vector<float> cols;
        float s = -std::numeric_limits<float>::infinity();
        for (int iz = 0; iz < v->profH; ++iz)
            for (int ix = 0; ix < v->profW; ++ix) {
                const float top = v->over[std::size_t(iz) * std::size_t(v->profW) + std::size_t(ix)];
                if (!(top > -1e30f)) continue;
                const int cx = int(std::lround((v->profX0 - c->profX0) / R)) + ix, cz = int(std::lround((v->profZ0 - c->profZ0) / R)) + iz;
                if (cx < 0 || cz < 0 || cx >= c->profW || cz >= c->profH) continue;
                const float bottom = c->under[std::size_t(cz) * std::size_t(c->profW) + std::size_t(cx)];
                if (bottom < 1e30f) s = std::max(s, top - bottom), cols.push_back(top - bottom);
            }
        if (s > -1e30f) sep = maxFit ? s : hangSeparation(std::move(cols));
    }
    const float e = std::max(0.0f, sep + kHangGap - kSimHang);
    hangPair_[key] = e;
    return e;
}

float ModelRenderer::flyerHang(const game::World& w, const game::Unit& u, int type, float height) const {
    static const bool off = std::getenv("D2K_CARGO_HANG_OFF") != nullptr;  // A/B: the simulation's 10 px only
    if (off || u.side < 0 || u.side >= int(w.sides().size()) || u.type < 0 || u.type >= int(t_.bin.unitCount)) return 0;
    auto blend = [](float carrierHeight) {  // 0 at 10 px .. 1 at 40 px
        const float t = std::clamp((carrierHeight - 10.0f) / 30.0f, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    };
    const auto& side = w.sides()[std::size_t(u.side)];
    constexpr std::uint32_t kFlyer = 0x40, kCarrying = 0x100, kDeliveryCargo = 0x20000000;
    if (type != u.type)  // a delivery's cargo: u is its carrier, the cargo hangs at height = carrier - 10
        return -std::min(hangExtra(u.type, type) * blend(height + 10), height);
    if (!(u.flags & kFlyer)) {  // a carried unit: find its carryall (World::dragCargo)
        if (!(u.flags & kCarrying)) return 0;
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& c = side.units[std::size_t(i)];
            if (c.alive && (c.flags & kFlyer) && (c.flags & kCarrying) && c.enemyIndex == u.index && c.type >= 0 &&
                c.type < int(t_.bin.unitCount) && t_.bin.units[c.type].specialBehavior == game::behaviour::kCarryall)
                return -std::min(hangExtra(c.type, u.type) * blend(height + 10), height);
        }
        return 0;
    }
    const int sb = t_.bin.units[u.type].specialBehavior;
    if (sb != game::behaviour::kCarryall && sb != game::behaviour::kFrigate) return 0;
    int cargo = -1;
    if (u.flags & kDeliveryCargo) {
        const int c = side.deliveries[std::size_t(u.lastMoved % 10)].units[0];
        if (c < 0xfe) cargo = c;
    } else if (sb == game::behaviour::kCarryall && u.enemyIndex != game::kNoIndex) {
        // carrying it, or coming down to pick it up (it waits for the airlift)
        const auto& v = side.units[std::size_t(u.enemyIndex) % side.units.size()];
        if (v.alive && (((u.flags & kCarrying) && (v.flags & kCarrying)) || v.state == game::UnitState::AwaitingAirlift)) cargo = v.type;
    }
    const std::uint32_t key = std::uint32_t(u.side) << 16 | std::uint32_t(u.index);
    float e = 0;
    if (cargo >= 0) {
        e = hangExtra(u.type, cargo);
        hangExtra_[key] = e;
    } else if (const auto it = hangExtra_.find(key); it != hangExtra_.end() && blend(height) < 1) {
        // Just let go: a delivery carryall waits over its cargo's roof (carryallDrop holds it at 10 px while the
        // dropped unit is still on the cell), then climbs from there - the lift stays until it is up (owner
        // 2026-11-27: dropping it at the release sank the carryall 23 px into the harvester in one frame).
        e = it->second;
    } else {
        hangExtra_.erase(key);
    }
    return e * (1 - blend(height));
}

// A model with a simplified version (Reimagined pack, KEY_lod1.glb) uses it while a tile at its place
// spans fewer than lodPxPerTile_ view pixels (D2K_MODEL_LOD=px: another threshold, 0 = always the full
// model, 9999 = always the simplified one).
bool ModelRenderer::smallOnScreen(const ModelFrame& f, const GpuModel& g, const Vec3& at) const {
    if (!g.hasLod) return false;
    if (abTest("simple")) return true;
    if (abTest("full")) return false;
    if (f.mapView.zoom > 0) return 32 * f.mapView.zoom < lodPxPerTile_;
    float x0, y0, x1, y1, x2, y2;
    if (!f.camera->project(at, x0, y0) || !f.camera->project(Vec3{at.x + 32, at.y, at.z}, x1, y1) ||
        !f.camera->project(Vec3{at.x, at.y, at.z + 32}, x2, y2))
        return false;
    const float px = std::max(std::hypot(x1 - x0, y1 - y0), std::hypot(x2 - x0, y2 - y0));
    return px < lodPxPerTile_;
}

void ModelRenderer::chooseLevel(const ModelFrame& f, Draw& d, const Vec3& at, std::uint64_t key) {
    const GpuModel& g = gpu_[std::size_t(d.model)];
    std::pair<int, int> own{0, g.ownLevels};
    if (d.bodyPose >= 0) own = std::size_t(d.bodyPose) < g.poseLevels.size() ? g.poseLevels[std::size_t(d.bodyPose)] : std::pair{0, 0};
    const auto [first, count] = own;
    if (!g.ownLevels) d.lod = d.bodyPose < 0 && smallOnScreen(f, g, at);
    // The full model: what goes up, is sold, falls or is carried shows more than the sides a standing one shows.
    const bool map = f.mapView.zoom > 0;  // (Enhanced: the sheet of the vehicles and workshops, drawn anew in every frame)
    if (!count || (!map && (sheet_ || !f.camera)) || d.whole || d.build[1] != 0 || d.unfold[0] > 0 || d.unfold[2] > 0 || lodPxPerTile_ <= 0) return;
    if (abTest("full")) return;
    const float* m = d.bodyM.m;
    const float scale = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    LevelView view{f.pixelScale, closest_ * scale, detail_ * 44.0f / lodPxPerTile_};
    const float px = (map ? f.mapView.zoom : f.camera->pixelsPerUnit(std::max(1.0f, f.camera->depthOf(at)))) * scale;
    const auto size = [&, start = std::size_t(first)](int l) { return g.levels[start + std::size_t(l)].size; };
    const bool simplest = lodPxPerTile_ >= 9999 || abTest("simple");
    int l = simplest ? count : levelMemory_.pick(key, LevelMemory::Picture, count, size, view.of(px));
    // (The camera came closer in a hurry: the finest version stays until the full model's sharp textures are there.)
    if (l == 0 && streaming_ && g.texFuller && g.texDensity > 0 && g.texDensity < 0.6f * kTexelsPerPixel * px) l = 1;
    // The shadow map and the depth (half as fine as the picture) never need a finer one than the picture has.
    const int s = f.shadowScale > 0 ? levelMemory_.pick(key, LevelMemory::Shadow, count, size, f.shadowScale * scale * view.detail) : l;
    const int z = levelMemory_.pick(key, LevelMemory::Depth, count, size, 0.5f * view.pixels * px * view.detail);
    const auto place = [&, start = first](int k) { return std::int16_t(k ? start + k : 0); };
    d.level = place(l), d.shadowLevel = place(std::max(l, s)), d.depthLevel = place(std::max(l, z));
}

void ModelRenderer::chooseSoldierLevel(Draw& d, float px) const {
    const GpuModel& g = gpu_[std::size_t(d.model)];
    if (d.bodyPose >= 0 || d.lod || d.piece.count) return;
    if (d.palette >= 0)
        for (const int n : g.growing)
            if (jointGrown(&paletteData_[std::size_t(d.palette + n) * 16])) return;
    for (int k = 0; k < g.soldierLevels && px <= g.levels[std::size_t(g.firstSoldier + k)].size; ++k)
        d.level = d.depthLevel = std::int16_t(g.firstSoldier + k + 1);
    // (the shadow is a soft dark patch: one level coarser)
    if (d.level) d.shadowLevel = std::int16_t(std::min(d.level + 1, g.firstSoldier + g.soldierLevels));
}

// The cheapest unit is the one that is not drawn again: this decides which tiles keep their picture. It is on the safe side: it
// may say more than a point has really moved, never less.
float ModelRenderer::drawnApart(const Draw& a, const float* jointsA, const Draw& b, const float* jointsB, float& gear) const {
    constexpr float kNever = 1e30f;
    const auto what = [](const Draw& d) {
        return std::tuple(d.model, d.tile, d.tileCells, d.bodyPose, d.walkRef, d.level, d.parts, d.piece.first, d.piece.count, d.turret, d.lod, d.ghost,
                          d.air, d.shadowOnly, d.silhouette, d.shell, d.intact, d.palette >= 0);
    };
    if (what(a) != what(b)) return kNever;
    // Numbers that are no places (colours, build-up): the same but for what is less than a step of 8 bits.
    const auto differ = [](const float* p, const float* q, int n) {
        for (int i = 0; i < n; ++i)
            if (!(std::abs(p[i] - q[i]) < 0.002f)) return true;
        return false;
    };
    const float sa[] = {a.flash, a.alpha, a.emit, a.buildK, a.riseSink, a.dustBand}, sb[] = {b.flash, b.alpha, b.emit, b.buildK, b.riseSink, b.dustBand};
    if (differ(sa, sb, 6) || differ(a.house, b.house, 3) || differ(a.ps1Amb, b.ps1Amb, 4) || differ(a.build, b.build, 3) ||
        differ(a.unfold, b.unfold, 3) || differ(a.walk, b.walk, 4) || differ(a.wreck, b.wreck, 2) || differ(a.plane, b.plane, 3))
        return kNever;
    // The farthest a point of the model can have moved.
    const GpuModel& g = gpu_[std::size_t(a.model)];
    const float reach = g.radius, high = std::max(std::abs(g.top), std::abs(g.bottom));
    const auto moved = [&](const float* p, const float* q) {
        float sum = 0;
        for (int row = 0; row < 3; ++row) {
            const auto d = [&](int col) { return std::abs(p[col * 4 + row] - q[col * 4 + row]); };
            const float x = d(3) + (d(0) + d(2)) * reach + d(1) * high;
            sum += x * x;
        }
        return std::sqrt(sum);
    };
    float most = std::max({moved(a.bodyM.m, b.bodyM.m), moved(a.shadowM.m, b.shadowM.m), std::abs(a.plane[3] - b.plane[3])});
    if (a.turret) most = std::max(most, moved(a.turretM.m, b.turretM.m));
    if (a.drive[0] != b.drive[0]) return kNever;
    if (a.drive[0] != 0) gear = std::max({gear, std::abs(a.drive[1] - b.drive[1]), std::abs(a.drive[2] - b.drive[2]) * reach});
    float joints = 0;
    for (std::size_t n = std::min(jointCount(a), g.jointBox.size()), i = 0; i < n; ++i) {  // (the corners of what hangs on it)
        const GpuModel::Box& box = g.jointBox[i];
        if (box.lo[0] > box.hi[0]) continue;
        const float *p = jointsA + i * 16, *q = jointsB + i * 16;
        for (int k = 0; k < 8; ++k) {
            const float x = k & 1 ? box.hi[0] : box.lo[0], y = k & 2 ? box.hi[1] : box.lo[1], z = k & 4 ? box.hi[2] : box.lo[2];
            float sum = 0;
            for (int row = 0; row < 3; ++row) {
                const float d = (p[row] - q[row]) * x + (p[4 + row] - q[4 + row]) * y + (p[8 + row] - q[8 + row]) * z + p[12 + row] - q[12 + row];
                sum += d * d;
            }
            joints = std::max(joints, std::sqrt(sum));
        }
    }
    gear = std::max(gear, joints);
    return most;
}

bool ModelRenderer::sheetBounds(const Draw& d, bool shadow, float lo[2], float hi[2]) const {
    if (d.bodyPose >= 0 || d.piece.count || d.build[1] != 0 || d.unfold[0] != 0 || d.unfold[2] != 0 || d.riseSink != 0 || d.ghost) return false;
    const GpuModel& g = gpu_[std::size_t(d.model)];
    const float ox = sheet_->offsetX(d.tileCells), oy = sheet_->offsetY(d.tileCells) + (sheet_->pivot - .5f) * sheet_->cellSpan;
    const auto reach = [&](const GpuModel::Box& b, const Mat4& m, const float* joint) {
        if (b.lo[0] > b.hi[0]) return;
        for (int k = 0; k < 8; ++k) {
            Vec3 p{k & 1 ? b.hi[0] : b.lo[0], k & 2 ? b.hi[1] : b.lo[1], k & 4 ? b.hi[2] : b.lo[2]};
            const auto by = [&p](const float* a) {
                p = {a[0] * p.x + a[4] * p.y + a[8] * p.z + a[12], a[1] * p.x + a[5] * p.y + a[9] * p.z + a[13], a[2] * p.x + a[6] * p.y + a[10] * p.z + a[14]};
            };
            if (joint) by(joint);
            by(m.m);
            float x = p.x, y = sheet_->sine * p.z - sheet_->cosine * p.y;  // (ModelAtlas::lookAt)
            if (shadow) {  // (as draw() lays it out: along the sun onto the ground, in the middle of the tile)
                const float h = p.y - d.plane[3];
                x = p.x + sheet_->castX * h - ox;
                y = sheet_->sine * p.z + sheet_->castY * h - oy;
            }
            lo[0] = std::min(lo[0], x), lo[1] = std::min(lo[1], y), hi[0] = std::max(hi[0], x), hi[1] = std::max(hi[1], y);
        }
    };
    reach(g.bodyBox, d.bodyM, nullptr);
    if (d.turret) reach(g.turretBox, d.turretM, nullptr);
    if (d.palette >= 0)
        for (std::size_t n = 0; n < g.jointBox.size(); ++n) reach(g.jointBox[n], d.bodyM, &paletteData_[(std::size_t(d.palette) + n) * 16]);
    return lo[0] < hi[0];
}

std::size_t ModelRenderer::jointCount(const Draw& d) const {
    return d.palette >= 0 ? models_[std::size_t(d.model)].skeleton.nodes.size() : 0;
}

void ModelRenderer::ageFacings() {
    if (++facingFrame_ % 64 == 0)
        std::erase_if(infantryYaw_, [&](const auto& entry) { return facingFrame_ - entry.second.seen > 64; });
}

Mat4 ModelRenderer::framedPlacement(const game::Unit& u, int type, const UnitPose& p, const Vec3& at) const {
    // A frame-map frame (infantry): its own turn, shift and size, as the 2D frame draws the
    // figure; upright (the original's soldiers do not lean with the ground).
    float yaw = p.yaw, east = p.shiftE, north = p.shiftN, scale = p.scale;
    if (const auto it = infantryYaw_.find(std::uint32_t(u.side) << 16 | std::uint32_t(u.index));
        it != infantryYaw_.end() && it->second.type == type) {
        const InfantryYaw& y = it->second;
        yaw = y.yaw;
        if (y.motion) east = y.east, north = y.north, scale = y.scale;
    }
    Mat4 s;
    s.m[0] = s.m[5] = s.m[10] = scale;
    // Crushed (CrushInfantry 0x49f8f0: anim 13): the 2D squash frames lie under the vehicle that ran the
    // soldier over (drawn before it). The upright death pose stood inside the hull and poked out through
    // it, so it is flattened onto the ground here (the tank's hull and tracks then cover it).
    if (u.animType == 13) s.m[5] = p.scale * 0.08f;
    return translate(at.x + east, at.y, at.z - north) * yawM(radians(yaw)) * s;
}

void ModelRenderer::poseUnit(Draw& d, int mi, const UnitPose& p, InfantryMotion* motion,
                             const InfantryRig::Ground& ground, const InfantryRig::Ground& paving) {
    const auto& g = gpu_[std::size_t(mi)];
    const auto& rig = anim_[std::size_t(mi)].rig;
    if (motion && motion->locomotion()) {
        const int upperBase = motion->lowAction() ? paletteFor(mi, p.anim, p.time) : -1;
        d.palette = int(paletteData_.size() / 16);
        rig->pose(*motion, ground, paletteData_, upperBase, paving);
    } else {
        d.palette = paletteFor(mi, p.anim, p.time);
    }
    if (motion) d.palette = rig->transition(*motion, d.palette, paletteData_);
    if (p.bodyPose >= 0 && std::size_t(p.bodyPose) < g.bodyPoses.size() && g.bodyPoses[std::size_t(p.bodyPose)].count)
        d.bodyPose = p.bodyPose;
    d.alpha *= p.alpha;
}

// The existing screen margins keep nearby animations and stereo draws warm.
// Beyond them, check the actual model extent and the sun's separate view.
static ModelVisibility modelVisibility(const ModelFrame& f, Vec3 origin, const Mat4& body,
                                       ModelBounds bounds, float margin, const float* projectedPlane) {
    if (f.mapView.zoom > 0) {
        const auto& v = f.mapView;
        const float reach = std::max(64.f, bounds.radius + bounds.top * 1.5f);
        return origin.x >= v.left - reach && origin.x <= v.right + reach &&
               origin.z >= v.top - reach && origin.z <= v.bottom + reach ? ModelVisibility::Camera : ModelVisibility::Outside;
    }
    float x, y;
    const float w = float(f.camera->viewW());
    if (f.camera->project(origin, x, y) && x >= -margin - f.cullMarginX && y >= -margin &&
        x <= w + margin + f.cullMarginX && y <= float(f.camera->viewH()) + margin)
        return ModelVisibility::Camera;
    const Mat4* sun = f.shadowFormat == SDL_GPU_TEXTUREFORMAT_INVALID ? nullptr : &f.lightViewProj;
    const float width = 1 + 2 * f.cullMarginX / std::max(1.f, w);
    const auto visible = bounds.visibility(body, f.viewProj, sun, width);
    if (!sun && visible == ModelVisibility::Outside && projectedPlane &&
        bounds.projects(body, f.viewProj, projectedPlane, f.sun, width)) return ModelVisibility::Shadow;
    return visible;
}

void ModelRenderer::addUnit(const ModelFrame& f, const game::World& w, int sideIdx, const game::Unit& u, int type,
                            float height, bool flying) {
    if (type < 0 || type >= int(unitModel_.size()) || spriteInfantry(type)) return;
    const int mi = unitModelFor(type, u.side);
    if (mi < 0 || mi >= int(gpu_.size())) return;
    Draw d;
    if (machineryOnly_) d.tile = render::MachinerySheet::key(sideIdx, u.index);
    d.model = mi;
    d.alpha = 1;
    if (u.flags & 0x4) {
        if (u.side != f.playerSide) return;
        d.alpha = 0.5f;
    } else if (u.stealthTimer != 0) {
        d.alpha = 0.5f;
    }
    if (flying) {
        d.air = true;
        d.alpha *= flyerFade_;  // (collect: the fade at the edge of the shroud; 1 elsewhere)
    }
    d.flash = (u.flicker & 2) ? 0.43f : 0.0f;
    Mat4 tilt;
    Vec3 at;
    const UnitPose p = unitPose(u, type, mi);
    InfantryMotion* motion = easeInfantryYaw(f, u, type, mi, p);
    Walkout path{*f.terrain};
    if (!unitPlacement(*f.terrain, w, u, type, height, flying, d.bodyM, d.turretM, tilt, at, &path)) return;
    const float gx = at.x, gy = at.z;  // (a docking harvester: shifted)
    const float ground = flying ? f.terrain->height(gx, gy) : at.y - height;  // the shadow's ground (a flyer's: the real one)
    const GpuModel& g = gpu_[std::size_t(mi)];
    {  // projected shadow plane: the ground under the unit (sloped like the unit; flyers: level)
        Vec3 n{0, 1, 0};
        if (!flying) n = Vec3{tilt.m[4], tilt.m[5], tilt.m[6]};
        d.plane[0] = n.x;
        d.plane[1] = n.y;
        d.plane[2] = n.z;
        d.plane[3] = n.x * gx + n.y * ground + n.z * gy;
    }
    const auto visibility = modelVisibility(f, at, d.bodyM, {g.radius, g.bottom, g.top}, d.cullReach,
                                            g.projectShadow ? d.plane : nullptr);
    if (visibility == ModelVisibility::Outside) return;
    d.shadowOnly = visibility == ModelVisibility::Shadow;
    // The mask belongs to the drawn mesh. Keep small lit windows and instruments on
    // the same night curve as the vehicle lamps, off for cloaked units and wrecks.
    if (g.emissive && !flying && d.alpha == 1.0f && !(u.flags & 0x1000000u) && u.state != game::UnitState::Dead)
        d.emit = 0.67f * f.lamps;
    d.turret = g.turret.count > 0;
    if (p.anim >= 0 || p.bodyPose >= 0 || p.framed) {
        InfantryRig::Ground paving;
        if (path.deck && motion && motion->locomotion()) paving = [&](float x, float z) { return path.top(x, z); };
        poseUnit(d, mi, p, motion, [&](float x, float z) { return f.terrain->height(x, z); }, paving);
    }
    // Flyer motion's wing beat (docs/3d-models.md "Wing beat"): the blended pose of this frame's beat phase.
    const AnimInfo* beat = nullptr;
    if (flying && type == u.type && (u.flags & 0x40) && flyerMotion() && std::size_t(mi) < anim_.size() &&
        anim_[std::size_t(mi)].beatFirst >= 0) {
        beat = &anim_[std::size_t(mi)];
        const float ph = WingBeat::phase(float(flyClock_), u.index);
        const int k = beat->beatFirst + int(ph * float(WingBeat::kPhases) + 0.5f) % WingBeat::kPhases;
        if (std::size_t(beat->ghostFirst + 1) < g.bodyPoses.size() && g.bodyPoses[std::size_t(k)].count) {
            d.bodyPose = k;
            d.palette = -1;
        } else {
            beat = nullptr;
        }
    }
    if (const render::SmoothDrive::Out* dr = drive_ && type == u.type ? drive_->out(u.side, u.index) : nullptr) {
        // Smooth driving: the wheels turn and the tracks run as it drives (skeleton wheel nodes: the
        // palette; wheels / links baked into the body: model_vs, render3d/model_drive.hpp).
        const float spin = dr->spin * (3.14159265f / 16.0f);
        if (d.palette < 0 && d.bodyPose < 0) d.palette = wheelPalette(mi, -1, 0, dr->odometer, spin);
        // D2K_GEAR_ODO=px[,radians] (checks): added to every vehicle's odometer / spin (parked ones show the motion).
        static const std::pair<float, float> extra = [] {
            float v[2] = {0, 0};
            if (const char* e = std::getenv("D2K_GEAR_ODO")) std::sscanf(e, "%f,%f", &v[0], &v[1]);
            return std::pair<float, float>{v[0], v[1]};
        }();
        if (d.bodyPose < 0) d.drive[0] = 1, d.drive[1] = dr->odometer + extra.first, d.drive[2] = spin + extra.second;
    }
    float bodyF = 0, turretF = 0;
    drawnFacing(u, type, bodyF, turretF);
    d.shadowM = translate(gx, ground + 0.6f, gy) * tilt * yawM(facingAngle(bodyF));
    if (!flying) d.dustBand = std::clamp(0.15f * g.top, 2.5f, 6.0f);  // Realistic grade: sand over the running gear
    const int house = render::sideColour(w, sideIdx);
    const formats::Rgba c = colours_[std::size_t(std::clamp(house, 0, formats::kColourRows - 1))][8];
    d.house[0] = float(c & 0xFF) / 255.0f;
    d.house[1] = float((c >> 8) & 0xFF) / 255.0f;
    d.house[2] = float((c >> 16) & 0xFF) / 255.0f;
    if (models_[std::size_t(d.model)].ps1) ps1Light(models_[std::size_t(d.model)], house, false, false, d.house, d.ps1Amb);
    d.whole = flying && (type != u.type || !(u.flags & 0x40));  // (cargo leans with its carryall: seen from below)
    chooseLevel(f, d, at, objectKey(Kind::Unit, mi, u.side, u.index));
    if (!flying && !d.shadowOnly && !serviceBays_.empty()) serviceUnit(w, u, d);
    if (silOn_ && sideIdx == silSide_ && !flying && !d.shadowOnly && d.alpha >= 1 && !silNear_.empty()) {
        const int cx = u.posX >> 21, cy = u.posY >> 21;
        d.silhouette = w.inBounds(cx, cy) && silNear_[std::size_t(cy * silNearW_ + cx)] != 0;
    }
    draws_.push_back(d);
    if (beat && !d.shadowOnly)  // the faint wings at both stroke ends: the beat reads as a blur at 60 fps instead of strobing
        for (int e = 0; e < 2; ++e) {
            Draw gd = d;
            gd.bodyPose = beat->ghostFirst + e;
            gd.alpha = d.alpha * WingBeat::kGhostAlpha;
            gd.ghost = true;
            gd.turret = false;
            gd.walkRef = 0;
            if (g.bodyPoses[std::size_t(gd.bodyPose)].count) draws_.push_back(gd);
        }
}

// Drop-in (render/building_dropin.hpp): the build-up / sale progress of a building whose model drops
// in (the setting on, a model, not a wall / concrete), else < 0.
float ModelRenderer::dropInProgress(const game::Building& b) const {
    if (!dropIn_ || !active() || b.type < 0 || b.type >= int(buildingModel_.size()) || buildingModel_[std::size_t(b.type)] < 0)
        return -1;
    if (!render::dropInType(t_.bin.buildings[b.type])) return -1;
    return render::buildupProgress(t_, b, tickFrac_);
}

float ModelRenderer::buildingDropIn(const game::World& w, int side, int building) const {
    if (side < 0 || side >= int(w.sides().size())) return -1;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return -1;
    const game::Building& b = sd.buildings[std::size_t(building)];
    if (!b.alive) return -1;
    if (assemble_) {  // the lamps of an assembling building fade in with the same curve (dropInPose.light)
        const float p = assembleProgress(side, building, b);
        return p == -2.0f ? 1.0f : p;
    }
    if (rise_) return riseProgress(b);  // (the lamps of a rising building: the same fade)
    return dropInProgress(b);
}

// Rise from rock (render/building_rise.hpp): the build-up / sale progress of a building whose model rises out of
// the ground (the setting on, a model, not a concrete slab), else < 0.
float ModelRenderer::riseProgress(const game::Building& b) const {
    // (a wall on its site rises too, whatever the setting: the crane is for buildings only)
    const bool wallSite = b.type >= 0 && game::isSite(b) && !render::dropInType(t_.bin.buildings[b.type]);
    if ((!wallSite && (!rise_ || dropIn_ || assemble_)) || !active() || b.type < 0 || b.type >= int(buildingModel_.size()) ||
        buildingModel_[std::size_t(b.type)] < 0)
        return -1;
    if (!render::riseType(t_.bin.buildings[b.type])) return -1;
    return render::buildupProgress(t_, b, tickFrac_);
}

float ModelRenderer::buildingRise(const game::World& w, int side, int building, float* height) const {
    if (side < 0 || side >= int(w.sides().size())) return -1;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return -1;
    const game::Building& b = sd.buildings[std::size_t(building)];
    if (!b.alive) return -1;
    const float p = riseProgress(b);
    if (p >= 0 && height) {
        const int mi = modelOf(b);
        *height = std::max(mi >= 0 && std::size_t(mi) < modelTop_.size() ? modelTop_[std::size_t(mi)] : 0.0f, 2.0f);
    }
    return p;
}

// Assemble (render/building_assemble.hpp): buildings in build-up when the renderer first sees a world
// (mission start, a loaded save, the models arriving late) stand finished; an entry goes once its
// building is complete or gone.
bool ModelRenderer::isSettled(int side, int index, const game::Building& b) const {
    for (const Settled& s : settled_)
        if (s.side == side && s.index == index && s.type == b.type && s.tileX == b.tileX && s.tileY == b.tileY) return true;
    return false;
}

void ModelRenderer::updateSettled(const game::World& w) {
    constexpr std::uint32_t kBusy = game::building_flags::kBuildup | game::building_flags::kSelling;
    if (settleNext_) {
        settleNext_ = false;
        settled_.clear();
        // D2K_BUILDUP (the build-up check, platform/session.cpp) puts buildings into build-up before the
        // first frame on purpose: they are shown, not settled.
        static const bool check = std::getenv("D2K_BUILDUP") != nullptr;
        if (!check)
            for (int s = 0; s < int(w.sides().size()); ++s) {
                const auto& sd = w.sides()[std::size_t(s)];
                for (int i = sd.firstBuilding; i >= 0; i = sd.nextObject(i)) {
                    const auto& b = sd.buildings[std::size_t(i)];
                    if (b.alive && (b.flags & kBusy)) settled_.push_back({s, i, b.type, b.tileX, b.tileY});
                }
            }
        return;
    }
    std::erase_if(settled_, [&](const Settled& e) {
        if (e.side < 0 || e.side >= int(w.sides().size())) return true;
        const auto& sd = w.sides()[std::size_t(e.side)];
        if (e.index < 0 || e.index >= int(sd.buildings.size())) return true;
        const auto& b = sd.buildings[std::size_t(e.index)];
        return !b.alive || !(b.flags & game::building_flags::kBuildup) || b.type != e.type || b.tileX != e.tileX ||
               b.tileY != e.tileY;
    });
}

float ModelRenderer::assembleProgress(int side, int index, const game::Building& b) const {
    if (!assemble_ || !active() || b.type < 0 || b.type >= int(buildingModel_.size())) return -1;
    const int mi = modelOf(b);
    if (mi < 0 || std::size_t(mi) >= assembly_.size() || assembly_[std::size_t(mi)].empty()) return -1;
    if (!render::dropInType(t_.bin.buildings[b.type])) return -1;  // walls / concrete keep the rising cut
    const float p = render::buildupProgress(t_, b, tickFrac_);
    if (p < 0) return -1;
    if ((b.flags & game::building_flags::kBuildup) && isSettled(side, index, b)) return -2;
    return p;
}

float ModelRenderer::buildingAssembly(const game::World& w, int side, int building,
                                      std::vector<render::AssemblyPartWorld>* parts) const {
    if (parts) parts->clear();
    if (side < 0 || side >= int(w.sides().size())) return -1;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return -1;
    const game::Building& b = sd.buildings[std::size_t(building)];
    if (!b.alive) return -1;
    const float p = assembleProgress(side, building, b);
    if (p < 0 || !parts) return p < 0 ? -1.0f : p;
    static const Terrain kFlat;  // only the origin is needed (heights are above the building's ground)
    Mat4 body, turret;
    float groundY = 0;
    if (!buildingPlacement(kFlat, b, body, turret, groundY)) return -1;
    auto xf = [&](const float* q) {
        const float* m = body.m;
        return Vec3{m[0] * q[0] + m[4] * q[1] + m[8] * q[2] + m[12], m[1] * q[0] + m[5] * q[1] + m[9] * q[2] + m[13],
                    m[2] * q[0] + m[6] * q[1] + m[10] * q[2] + m[14]};
    };
    for (const AssemblyPart& a : assembly_[std::size_t(modelOf(b))].parts) {
        render::AssemblyPartWorld o;
        const Vec3 foot = xf(a.pivot);
        o.x = foot.x;
        o.y = foot.z;
        o.z = foot.y - groundY;
        o.w = a.hi[0] - a.lo[0];
        o.d = a.hi[2] - a.lo[2];
        o.h = a.hi[1] - a.lo[1];
        o.t0 = onSite_ ? render::site::siteTime(a.t0) : a.t0;
        o.t1 = onSite_ ? render::site::siteTime(a.t0 + a.dur) : a.t0 + a.dur;
        o.motion = a.motion;
        parts->push_back(o);
    }
    return p;
}

// Where a building's model stands (docs/3d-models.md "Placement"): the origin by the model's
// anchor (glTF: the centre of the occupied cells, the model already moved onto them at load), on
// the levelled foundation of its cells (Terrain::updateFoundations; the highest ground of the art
// box before the terrain has levelled a new building), lifted 0.75 px against z-fighting of flat
// parts (build-up / selling: model_fs cuts it, render/buildup_fx.hpp).
bool ModelRenderer::buildingPlacement(const Terrain& terr, const game::Building& b, Mat4& body, Mat4& turret,
                                      float& groundY) const {
    if (!b.alive || b.type < 0 || b.type >= int(buildingModel_.size())) return false;
    const int mi = modelOf(b);
    if (mi < 0 || mi >= int(models_.size())) return false;
    const formats::Model3D& m = models_[std::size_t(mi)];
    const auto& t = t_.bin.buildings[b.type];
    const int fw = std::max(1, int(t.artWidth) / 32), fh = std::max(1, int(t.artHeight) / 32);
    float ox, oz, cox, coz;
    int cx0, cy0, cx1, cy1;
    footprintOrigin(t, cox, coz, cx0, cy0, cx1, cy1);
    if (m.anchor == formats::Model3D::Anchor::ArtTopLeft) {
        ox = float(b.tileX * 32);
        oz = float(b.tileY * 32);
    } else if (m.anchor == formats::Model3D::Anchor::ArtBottomLeft) {
        ox = float(b.tileX * 32);
        oz = float((b.tileY + fh) * 32);
    } else {  // centre of the occupied cells
        ox = float(b.tileX * 32) + cox;
        oz = float(b.tileY * 32) + coz;
    }
    const int cell = foundationCell(t.tilesOccupiedAll);
    const float fallback = terr.maxHeight(b.tileX, b.tileY, b.tileX + fw - 1, b.tileY + fh - 1);
    groundY = cell < 0 ? fallback : terr.foundationAt(b.tileX + cell % 4, b.tileY + cell / 4, fallback);
    // (build-up / selling: the whole model stands; the draw cuts it, render/buildup_fx.hpp)
    body = translate(ox, groundY + kFoundationLift, oz);
    // Drop-in (render/building_dropin.hpp): lifted while it falls, squashed on landing, the footprint
    // spreading about its centre while it unfolds (model_vs unfolds the height bands).
    if (const float p = dropInProgress(b); p >= 0) {
        const render::DropInPose dp = render::dropInPose(p, render::dropInFromGround(t), std::max(std::size_t(mi) < modelTop_.size() ? modelTop_[std::size_t(mi)] : 0.0f, 2.0f));
        const float cx = float(b.tileX * 32) + cox, cz = float(b.tileY * 32) + coz, cy = groundY + kFoundationLift;
        body = translate(cx, cy + dp.lift, cz) * scaleXYZ(dp.spread, dp.squash, dp.spread) * translate(-cx, -cy, -cz) * body;
    }
    // Rise from rock (render/building_rise.hpp): lowered into the ground, shaking a little while it pushes up
    // (model_fs clips it at the ground; so the anchors and the effects follow it).
    if (const float p = riseProgress(b); p >= 0) {
        const render::RisePose rp = render::risePose(p, std::max(std::size_t(mi) < modelTop_.size() ? modelTop_[std::size_t(mi)] : 0.0f, 2.0f));
        body = translate(rp.jx, -rp.sink, rp.jz) * body;
    }
    const bool turns = t.barrelArt >= 0 || t.actLikeTurret;
    // PS1 turret heads rest facing north (PS1 +z), as facing 0.
    const float a = turns ? facingAngle(b.facing) : 0.0f;
    turret = body * translate(m.turretPivot[0], m.turretPivot[1], m.turretPivot[2]) * yawM(a) *
             translate(-m.turretPivot[0], -m.turretPivot[1], -m.turretPivot[2]);
    return true;
}

// The deck of a building model under (wx, wy): the highest of its surfaces at most Deck::kCap px
// above its ground near there (a pad, a dock, a platform), as extra height above the terrain (the
// levelled foundation under the building). 0 = no building model / no deck there.
float ModelRenderer::groundOffset(const game::World& w, float wx, float wy) const {
    if (!active()) return 0;
    return deckAt(w, wx, wy, int(std::floor(wx / 32)), int(std::floor(wy / 32)));
}

// Walkable cells (docs/3d-models.md "Walkable cells"): the footprint cells units drive over (the
// front row of most buildings, the refinery's dock and back corner, the repair pad's corners).
std::uint32_t ModelRenderer::walkMask(int type) const {
    if (type < 0 || type >= int(buildingModel_.size()) || buildingModel_[std::size_t(type)] < 0) return 0;
    const auto& bt = t_.bin.buildings[type];
    return bt.tilesOccupiedAll & ~bt.tilesOccupiedSolid & 0xFFFFu;
}

// A unit billboard (types without a model) on a walkable cell of a building model: pulled 14 px
// towards the eye, about the depth of the model's parts over the cell in front of it.
float ModelRenderer::walkableBias(const game::World& w, float wx, float wy) const {
    if (!active() || !walkPipe_) return 0;
    const int cx = int(std::floor(wx / 32)), cy = int(std::floor(wy / 32));
    for (const auto& side : w.sides())
        for (int bi = side.firstBuilding; bi >= 0; bi = side.nextObject(bi)) {
            const game::Building& b = side.buildings[std::size_t(bi)];
            if (!b.alive) continue;
            const int dx = cx - b.tileX, dy = cy - b.tileY;
            if (dx < 0 || dy < 0 || dx > 3 || dy > 3) continue;
            if (walkMask(b.type) & (1u << (dy * 4 + dx))) return 14.0f;
        }
    return 0;
}

// Only where the original game has units standing on a building (its 2D drawing puts them over
// the building's base frame): the refinery's dock cell (exit point 1: World::refineryDock), every
// cell of a repair pad, the exit cell of a light / heavy factory (the cells spawn.cpp marks
// kExitTile). Foot traffic can also use a marked barracks path. Keep that
// narrow strip separate from vehicle decks and their broad sampling radius.
float ModelRenderer::deckAt(const game::World& w, float wx, float wy, int cx, int cy, Walkout* path, float sole,
                            bool* serviceDeck) const {
    float edge = 0;
    for (const auto& side : w.sides())
        for (int bi = side.firstBuilding; bi >= 0; bi = side.nextObject(bi)) {
            const game::Building& b = side.buildings[std::size_t(bi)];
            if (!b.alive || b.type < 0 || b.type >= int(buildingModel_.size())) continue;
            const int dx = cx - b.tileX, dy = cy - b.tileY;
            // The fittings lower into their own pits. Driving height follows
            // the load-bearing deck even when the folded machinery is higher.
            if (!serviceRigs_.empty() && factoryWorld_ == &w && dx >= -1 && dy >= -1 && dx <= 3 && dy <= 3 &&
                t_.bin.buildings[b.type].specialBehavior == game::building_behaviour::kRepairPad) {
                const auto rig = serviceRigs_.find(modelOf(b));
                if (rig != serviceRigs_.end()) {
                    const float x = wx - (b.tileX + 1.5f) * 32, z = wy - (b.tileY + 1.5f) * 32;
                    const float weight = repair::approach({x, 0, z});
                    // A sloped edge can share space with a neighbouring
                    // exit. An occupied deck takes priority in either list order.
                    edge = std::max(edge, weight * (kFoundationLift + 2.93f * rig->second.arms[0].scale + sole));
                    continue;
                }
            }
            if (dx < 0 || dy < 0 || dx > 3 || dy > 3) continue;
            const auto& bt = t_.bin.buildings[b.type];
            if (!(bt.tilesOccupiedAll & (1u << (dy * 4 + dx)))) continue;
            namespace bb = game::building_behaviour;
            const bool deck = (bt.specialBehavior == bb::kRefinery && dx == bt.exitPoint1X && dy == bt.exitPoint1Y) ||
                              bt.specialBehavior == bb::kRepairPad ||
                              (bt.specialBehavior == bb::kHeavyFactory && dx == 0 && dy == 2) ||
                              (bt.specialBehavior == bb::kLightFactory && dx == 2 && dy == 1);
            const bool barracks = path && isBarracksType(b.type);
            if (!deck && !barracks) return 0;
            const int mi = modelOf(b);
            if (mi < 0 || mi >= int(decks_.size()) || decks_[std::size_t(mi)].y.empty()) return 0;
            const Deck& dk = decks_[std::size_t(mi)];
            Mat4 body, turret;
            float groundY = 0;
            if (barracks && !dk.paving.empty()) {
                if (!buildingPlacement(path->terrain, b, body, turret, groundY)) return 0;
                path->deck = &dk;
                path->origin = {body.m[12], body.m[13] - kFoundationLift, body.m[14]};
                return std::max(0.f, path->top(wx, wy) - path->terrain.height(wx, wy));
            }
            if (!deck) return 0;
            static const Terrain kFlat;  // only the origin and the growth are needed here
            if (!buildingPlacement(kFlat, b, body, turret, groundY)) return 0;
            const float grow = body.m[5];
            const float mx = wx - body.m[12], mz = wy - body.m[14];
            float best = -1;
            for (const float o : {0.0f, -5.0f, 5.0f})
                for (const float p : {0.0f, -5.0f, 5.0f}) {
                    const int ix = int(std::floor((mx + o - dk.x0) / Deck::kRes));
                    const int iz = int(std::floor((mz + p - dk.z0) / Deck::kRes));
                    if (ix < 0 || iz < 0 || ix >= dk.w || iz >= dk.h) continue;
                    best = std::max(best, dk.y[std::size_t(iz) * std::size_t(dk.w) + std::size_t(ix)]);
                }
            return best > 0 ? 0.75f + best * grow : 0.0f;
        }
    if (serviceDeck) *serviceDeck = edge > 0;
    return edge;
}

// A harvester docking / unloading at its refinery (states 14-16: animFrame 1..10 on the dock cell,
// facing 12; MapRenderer::drawUnit draws its EX_HARV frames at its own position): the redesigned
// refineries and the harvester were matched in the 45-degree 2D picture, where a point further
// north and lower lands on the same pixel as one further south and higher; in 3D the pipe of a
// harvester on the dock cell's centre ends ~15 px north of the inlet. So the model backs onto the
// inlet: the plan shift from the pipe's nozzle (final pose) to the refinery model's fx_inlet anchor,
// eased in over the first 7 docking frames (the pipe telescopes out in frames 8-10).
bool ModelRenderer::dockOffset(const game::World& w, const game::Unit& u, int mi, float gx, float gy, float& ox, float& oz) const {
    ox = oz = 0;
    if (u.animFrame == 0 || mi < 0 || std::size_t(mi) >= dockTip_.size() || !dockTip_[std::size_t(mi)].valid) return false;
    if (u.side >= w.sides().size()) return false;
    const auto& sd = w.sides()[u.side];
    if (u.refineryIndex < 0 || u.refineryIndex >= int(sd.buildings.size())) return false;
    const game::Building& b = sd.buildings[std::size_t(u.refineryIndex)];
    if (!b.alive || b.type < 0 || b.type >= int(buildingModel_.size())) return false;
    const auto& bt = t_.bin.buildings[b.type];
    if (bt.specialBehavior != game::building_behaviour::kRefinery) return false;
    if (u.blockFromX != b.tileX + bt.exitPoint1X || u.blockFromY != b.tileY + bt.exitPoint1Y) return false;
    const int bm = modelOf(b);
    if (bm < 0) return false;
    const formats::Model3D* rm = &models_[std::size_t(bm)];
    const formats::Model3D::AnchorPoint* inlet = nullptr;
    for (const auto& an : rm->anchors)
        if (an.name.rfind("fx_inlet", 0) == 0) {
            inlet = &an;
            break;
        }
    if (!inlet) return false;
    Mat4 body, turret;
    float groundY = 0;
    static const Terrain kFlat;
    if (!buildingPlacement(kFlat, b, body, turret, groundY)) return false;
    const Vec4 target = body * Vec4{inlet->pos[0], inlet->pos[1], inlet->pos[2], 1};
    const DockTip& tip = dockTip_[std::size_t(mi)];
    const float a = facingAngle(u.facing), c = std::cos(a), s = std::sin(a);
    const float nx = gx + c * tip.x - s * tip.z, nz = gy + s * tip.x + c * tip.z;
    float dx = target.x - nx, dz = target.z - nz;
    const float len = std::sqrt(dx * dx + dz * dz);
    constexpr float kMax = 32;  // px: a refinery model without a matching inlet does not drag it away
    if (len > kMax) return false;
    const float k = std::min(1.0f, float(u.animFrame) / 7.0f);
    ox = dx * k;
    oz = dz * k;
    return true;
}

float ModelRenderer::Walkout::top(float x, float z) const {
    const float h = deck->step(x - origin.x, z - origin.z);
    return h > 0 ? origin.y + h : -1e20f;
}

float ModelRenderer::Deck::step(float x, float z) const {
    const int row = int(std::floor((z - z0) / kRes));
    if (row < 0 || row >= int(paving.size())) return 0;
    float highest = 0;
    for (const auto& t : paving[std::size_t(row)]) {
        if (highest >= t.top) continue;
        const float dx = x - t.x, dz = z - t.z;
        const float a = t.ux * dx + t.uz * dz;
        const float b = t.vx * dx + t.vz * dz;
        if (a >= -1e-5f && b >= -1e-5f && a + b <= 1.00001f)
            highest = std::max(highest, t.y + a * t.ay + b * t.by);
    }
    return highest;
}

void ModelRenderer::buildDeck(int mi) {
    if (decks_.size() <= std::size_t(mi)) decks_.resize(std::size_t(mi) + 1);
    Deck& dk = decks_[std::size_t(mi)];
    dk = Deck{};
    const formats::Model3D& m = models_[std::size_t(mi)];
    float x0, z0, x1, z1;
    if (!planBounds(m, x0, z0, x1, z1)) return;
    // Resolve the paving of marked barracks, including sloping plate
    // edges and chips of rubble. Keep plinths, stairs and walls out.
    const auto door = std::find_if(m.anchors.begin(), m.anchors.end(), [](const auto& a) { return a.name == "fx_lintel_0"; });
    dk.x0 = std::floor(x0);
    dk.z0 = std::floor(z0);
    dk.w = int(std::ceil((x1 - dk.x0) / Deck::kRes)) + 1;
    dk.h = int(std::ceil((z1 - dk.z0) / Deck::kRes)) + 1;
    if (dk.w <= 0 || dk.h <= 0 || dk.w * dk.h > (1 << 20)) {
        dk = Deck{};
        return;
    }
    dk.y.assign(std::size_t(dk.w) * std::size_t(dk.h), -1.0f);
    // Rasterise every triangle top-down; keep per cell the highest surface at most kCap.
    for (const auto* part : {&m.body, &m.house})
        for (std::size_t t = 0; t + 2 < part->corners(); t += 3) {
            const float* a = part->pos(t);
            const float* b = part->pos(t + 1);
            const float* c = part->pos(t + 2);
            if (std::min({a[1], b[1], c[1]}) > Deck::kCap) continue;
            const float ax = (a[0] - dk.x0) / Deck::kRes, az = (a[2] - dk.z0) / Deck::kRes;
            const float bx = (b[0] - dk.x0) / Deck::kRes, bz = (b[2] - dk.z0) / Deck::kRes;
            const float cx = (c[0] - dk.x0) / Deck::kRes, cz = (c[2] - dk.z0) / Deck::kRes;
            const float den = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
            if (std::abs(den) < 1e-6f) continue;  // vertical (walls): no deck
            const int i0 = std::max(0, int(std::floor(std::min({ax, bx, cx}))));
            const int i1 = std::min(dk.w - 1, int(std::ceil(std::max({ax, bx, cx}))));
            const int j0 = std::max(0, int(std::floor(std::min({az, bz, cz}))));
            const int j1 = std::min(dk.h - 1, int(std::ceil(std::max({az, bz, cz}))));
            if (door != m.anchors.end()) {
                const float y = std::max({a[1], b[1], c[1]});
                const float x = door->pos[0], radius = door->size + 3;
                if (y >= .04f && y <= .5f &&
                    std::min({a[0], b[0], c[0]}) <= x + radius && std::max({a[0], b[0], c[0]}) >= x - radius) {
                    const float k = 1 / (den * Deck::kRes);
                    const Deck::Paver face{c[0], c[2], (bz - cz) * k, (cx - bx) * k, (cz - az) * k, (ax - cx) * k,
                                           kFoundationLift + y, kFoundationLift + c[1], a[1] - c[1], b[1] - c[1]};
                    if (dk.paving.empty()) dk.paving.resize(std::size_t(dk.h));
                    for (int j = j0; j <= j1; ++j) dk.paving[std::size_t(j)].push_back(face);
                }
            }
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    const float px = float(i) + 0.5f, pz = float(j) + 0.5f;
                    const float l0 = ((bz - cz) * (px - cx) + (cx - bx) * (pz - cz)) / den;
                    const float l1 = ((cz - az) * (px - cx) + (ax - cx) * (pz - cz)) / den;
                    const float l2 = 1 - l0 - l1;
                    if (l0 < -1e-4f || l1 < -1e-4f || l2 < -1e-4f) continue;
                    const float y = l0 * a[1] + l1 * b[1] + l2 * c[1];
                    if (y > Deck::kCap) continue;
                    float& d = dk.y[std::size_t(j) * std::size_t(dk.w) + std::size_t(i)];
                    d = std::max(d, y);
                }
        }
}

const ModelRenderer::Roof& ModelRenderer::roof(int mi) const {
    if (roofs_.size() <= std::size_t(mi)) roofs_.resize(std::size_t(mi) + 1);
    Roof& rf = roofs_[std::size_t(mi)];
    if (rf.built) return rf;
    rf.built = true;
    const formats::Model3D& m = models_[std::size_t(mi)];
    float x0, z0, x1, z1;
    if (!planBounds(m, x0, z0, x1, z1)) return rf;
    rf.x0 = std::floor(x0);
    rf.z0 = std::floor(z0);
    rf.w = int(std::ceil((x1 - rf.x0) / Roof::kRes)) + 1;
    rf.h = int(std::ceil((z1 - rf.z0) / Roof::kRes)) + 1;
    if (rf.w <= 0 || rf.h <= 0 || rf.w * rf.h > (1 << 18)) {
        rf.w = rf.h = 0;
        return rf;
    }
    rf.y.assign(std::size_t(rf.w) * std::size_t(rf.h), -1.0f);
    // As buildDeck: rasterise every (non-vertical) triangle top-down, keep the highest surface.
    for (const auto* part : {&m.body, &m.house, &m.turret})
        for (std::size_t t = 0; t + 2 < part->corners(); t += 3) {
            const float* a = part->pos(t);
            const float* b = part->pos(t + 1);
            const float* c = part->pos(t + 2);
            const float ax = (a[0] - rf.x0) / Roof::kRes, az = (a[2] - rf.z0) / Roof::kRes;
            const float bx = (b[0] - rf.x0) / Roof::kRes, bz = (b[2] - rf.z0) / Roof::kRes;
            const float cx = (c[0] - rf.x0) / Roof::kRes, cz = (c[2] - rf.z0) / Roof::kRes;
            const float den = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
            if (std::abs(den) < 1e-6f) continue;
            const int i0 = std::max(0, int(std::floor(std::min({ax, bx, cx}))));
            const int i1 = std::min(rf.w - 1, int(std::ceil(std::max({ax, bx, cx}))));
            const int j0 = std::max(0, int(std::floor(std::min({az, bz, cz}))));
            const int j1 = std::min(rf.h - 1, int(std::ceil(std::max({az, bz, cz}))));
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    const float px = float(i) + 0.5f, pz = float(j) + 0.5f;
                    const float l0 = ((bz - cz) * (px - cx) + (cx - bx) * (pz - cz)) / den;
                    const float l1 = ((cz - az) * (px - cx) + (ax - cx) * (pz - cz)) / den;
                    const float l2 = 1 - l0 - l1;
                    if (l0 < -1e-4f || l1 < -1e-4f || l2 < -1e-4f) continue;
                    const float y = l0 * a[1] + l1 * b[1] + l2 * c[1];
                    float& d = rf.y[std::size_t(j) * std::size_t(rf.w) + std::size_t(i)];
                    d = std::max(d, y);
                    rf.maxY = std::max(rf.maxY, y);
                }
        }
    return rf;
}

// The model's top surface near (gx, gy): the nearest roof cell within 16 px that stands at least a
// third of the model's height (fires burn on the building, not on its low apron or the ground).
bool ModelRenderer::buildingSurface(const game::World& w, const Terrain& terr, int side, int building, float& gx,
                                    float& gy, float& top) const {
    if (!active() || side < 0 || side >= int(w.sides().size())) return false;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return false;
    const game::Building& b = sd.buildings[std::size_t(building)];
    Mat4 body, turret;
    float groundY = 0;
    if (!buildingPlacement(terr, b, body, turret, groundY)) return false;
    const int mi = modelOf(b);
    const Roof& rf = roof(mi);
    if (rf.w == 0 || rf.maxY <= 1) return false;
    const float mx = gx - body.m[12], mz = gy - body.m[14];
    const float want = std::max(4.0f, rf.maxY * 0.33f);
    const int ci = int(std::floor((mx - rf.x0) / Roof::kRes)), cj = int(std::floor((mz - rf.z0) / Roof::kRes));
    const int R = int(std::ceil(16.0f / Roof::kRes));
    float best = 1e30f;
    int bi = -1, bj = -1;
    for (int j = cj - R; j <= cj + R; ++j)
        for (int i = ci - R; i <= ci + R; ++i) {
            if (i < 0 || j < 0 || i >= rf.w || j >= rf.h) continue;
            if (rf.y[std::size_t(j) * std::size_t(rf.w) + std::size_t(i)] < want) continue;
            const float d = float((i - ci) * (i - ci) + (j - cj) * (j - cj));
            if (d < best) best = d, bi = i, bj = j;
        }
    if (bi < 0) return false;
    gx = body.m[12] + rf.x0 + (float(bi) + 0.5f) * Roof::kRes;
    gy = body.m[14] + rf.z0 + (float(bj) + 0.5f) * Roof::kRes;
    top = body.m[13] + rf.y[std::size_t(bj) * std::size_t(rf.w) + std::size_t(bi)] * body.m[5];
    return true;
}

// ---- Picking (docs/3d-mode.md "Picking") ----
namespace {
// The ray (o, d) in the model space of the affine matrix M (column-major): o' = M^-1 o, d' = A^-1 d
// (A = M's 3x3 part), so the ray parameter t is the same in both spaces. False = singular.
bool rayToModel(const Mat4& M, const Vec3& o, const Vec3& d, Vec3& mo, Vec3& md) {
    const float a = M.at(0, 0), b = M.at(0, 1), c = M.at(0, 2);
    const float e = M.at(1, 0), f = M.at(1, 1), g = M.at(1, 2);
    const float h = M.at(2, 0), i = M.at(2, 1), j = M.at(2, 2);
    const float det = a * (f * j - g * i) - b * (e * j - g * h) + c * (e * i - f * h);
    if (std::abs(det) < 1e-9f) return false;
    const float k = 1.0f / det;
    const float inv[9] = {(f * j - g * i) * k, (c * i - b * j) * k, (b * g - c * f) * k,
                          (g * h - e * j) * k, (a * j - c * h) * k, (c * e - a * g) * k,
                          (e * i - f * h) * k, (b * h - a * i) * k, (a * f - b * e) * k};
    auto mul = [&](const Vec3& v) {
        return Vec3{inv[0] * v.x + inv[1] * v.y + inv[2] * v.z, inv[3] * v.x + inv[4] * v.y + inv[5] * v.z,
                    inv[6] * v.x + inv[7] * v.y + inv[8] * v.z};
    };
    mo = mul(o - Vec3{M.m[12], M.m[13], M.m[14]});
    md = mul(d);
    return true;
}

// Slab test: the entry parameter of the ray into the box (0 when it starts inside), < 0 = missed.
float rayBox(const Vec3& o, const Vec3& d, const Vec3& lo, const Vec3& hi) {
    if (lo.x > hi.x) return -1;
    float t0 = 0, t1 = 1e30f;
    const float os[3] = {o.x, o.y, o.z}, ds[3] = {d.x, d.y, d.z};
    const float los[3] = {lo.x, lo.y, lo.z}, his[3] = {hi.x, hi.y, hi.z};
    for (int k = 0; k < 3; ++k) {
        if (std::abs(ds[k]) < 1e-12f) {
            if (os[k] < los[k] || os[k] > his[k]) return -1;
            continue;
        }
        float ta = (los[k] - os[k]) / ds[k], tb = (his[k] - os[k]) / ds[k];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return -1;
    }
    return t0;
}

// Nearest hit of the ray on triangles [first, first + count) of a triangle list (both faces;
// Moller-Trumbore), < 0 = none.
float rayTris(const Vec3& o, const Vec3& d, const formats::MeshPart& part, std::size_t first, std::size_t count) {
    float best = -1;
    const std::size_t end = std::min(part.corners() / 3, first + count);
    for (std::size_t t = first * 3; t / 3 < end; t += 3) {
        const float* pa = part.pos(t);
        const float* pb = part.pos(t + 1);
        const float* pc = part.pos(t + 2);
        const Vec3 a{pa[0], pa[1], pa[2]};
        const Vec3 e1 = Vec3{pb[0], pb[1], pb[2]} - a, e2 = Vec3{pc[0], pc[1], pc[2]} - a;
        const Vec3 p = cross(d, e2);
        const float det = dot(e1, p);
        if (std::abs(det) < 1e-9f) continue;
        const float inv = 1.0f / det;
        const Vec3 s = o - a;
        const float u = dot(s, p) * inv;
        if (u < 0 || u > 1) continue;
        const Vec3 q = cross(s, e1);
        const float v = dot(d, q) * inv;
        if (v < 0 || u + v > 1) continue;
        const float hit = dot(e2, q) * inv;
        if (hit > 0 && (best < 0 || hit < best)) best = hit;
    }
    return best;
}

void growBox(const formats::MeshPart& part, Vec3& lo, Vec3& hi) {
    for (std::size_t i = 0; i < part.corners(); ++i) {
        const float* v = part.pos(i);
        lo = Vec3{std::min(lo.x, v[0]), std::min(lo.y, v[1]), std::min(lo.z, v[2])};
        hi = Vec3{std::max(hi.x, v[0]), std::max(hi.y, v[1]), std::max(hi.z, v[2])};
    }
}
}  // namespace

const ModelRenderer::PickBox& ModelRenderer::pickBox(int mi) const {
    if (pickBoxes_.size() <= std::size_t(mi)) pickBoxes_.resize(std::size_t(mi) + 1);
    PickBox& pb = pickBoxes_[std::size_t(mi)];
    if (pb.built) return pb;
    pb.built = true;
    const formats::Model3D& m = models_[std::size_t(mi)];
    growBox(m.body, pb.bodyLo, pb.bodyHi);
    growBox(m.turret, pb.turretLo, pb.turretHi);
    growBox(m.house, m.houseOnTurret && !m.turret.empty() ? pb.turretLo : pb.bodyLo,
            m.houseOnTurret && !m.turret.empty() ? pb.turretHi : pb.bodyHi);
    constexpr std::uint32_t kRun = 32;
    const formats::MeshPart* parts[3] = {&m.body, &m.house, &m.turret};
    for (std::uint8_t k = 0; k < 3; ++k) {
        const std::uint32_t n = std::uint32_t(parts[k]->corners() / 3);
        for (std::uint32_t f = 0; f < n; f += kRun) {
            PickBox::Run r;
            r.part = k;
            r.first = f;
            r.count = std::min(kRun, n - f);
            r.lo = Vec3{1e30f, 1e30f, 1e30f};
            r.hi = Vec3{-1e30f, -1e30f, -1e30f};
            for (std::uint32_t v = f * 3; v < (f + r.count) * 3; ++v) {
                const float* q = parts[k]->pos(v);
                r.lo = Vec3{std::min(r.lo.x, q[0]), std::min(r.lo.y, q[1]), std::min(r.lo.z, q[2])};
                r.hi = Vec3{std::max(r.hi.x, q[0]), std::max(r.hi.y, q[1]), std::max(r.hi.z, q[2])};
            }
            pb.runs.push_back(r);
        }
    }
    return pb;
}

// A building model: the exact triangles (rest pose) through this frame's body / turret placement.
float ModelRenderer::rayBuilding(const game::World& w, const Terrain& terr, int side, int building, const Vec3& o,
                                 const Vec3& d) const {
    if (!active() || side < 0 || side >= int(w.sides().size())) return -1;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return -1;
    const game::Building& b = sd.buildings[std::size_t(building)];
    Mat4 body, turret;
    float groundY = 0;
    if (!buildingPlacement(terr, b, body, turret, groundY)) return -1;
    const int mi = modelOf(b);
    const formats::Model3D& m = models_[std::size_t(mi)];
    const PickBox& pb = pickBox(mi);
    const bool houseTurret = m.houseOnTurret && !m.turret.empty();
    float best = -1;
    auto take = [&](float t) {
        if (t > 0 && (best < 0 || t < best)) best = t;
    };
    const formats::MeshPart* parts[3] = {&m.body, &m.house, &m.turret};
    // Pass 0: the parts drawn with the body matrix, pass 1: with the turret matrix.
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1 && m.turret.empty()) break;
        Vec3 mo, md;
        if (!rayToModel(pass == 0 ? body : turret, o, d, mo, md)) continue;
        if (rayBox(mo, md, pass == 0 ? pb.bodyLo : pb.turretLo, pass == 0 ? pb.bodyHi : pb.turretHi) < 0) continue;
        for (const auto& r : pb.runs) {
            const bool onTurret = r.part == 2 || (r.part == 1 && houseTurret);
            if (onTurret != (pass == 1)) continue;
            const float tb = rayBox(mo, md, r.lo, r.hi);
            if (tb < 0 || (best >= 0 && tb > best)) continue;
            take(rayTris(mo, md, *parts[r.part], r.first, r.count));
        }
    }
    return best;
}

// A unit model: its box (body + turret) through this frame's placement (animated poses move the
// mesh, so the box is the forgiving, stable target for small moving objects).
float ModelRenderer::rayUnit(const game::World& w, const Terrain& terr, int side, int unit, const Vec3& o,
                             const Vec3& d) const {
    if (!active() || side < 0 || side >= int(w.sides().size())) return -1;
    const auto& sd = w.sides()[std::size_t(side)];
    if (unit < 0 || unit >= int(sd.units.size())) return -1;
    const game::Unit& u = sd.units[std::size_t(unit)];
    if (!hasUnitModel(u.type)) return -1;
    // As collect(): ground units at their height, flyers (0x140) at the low byte of it.
    const bool flying = (u.flags & 0x200140) != 0;
    if (flying && (!(u.flags & 0x140) || (u.flags & 0x200000))) return -1;
    const float height = flying ? float(game::fixToPixel(u.posZ) & 0xff) : float(game::fixToPixel(u.posZ));
    Mat4 body, turret, tilt;
    Vec3 at;
    if (!unitPlacement(terr, w, u, u.type, height, flying, body, turret, tilt, at)) return -1;
    const PickBox& pb = pickBox(unitModelFor(u.type, u.side));
    float best = -1;
    Vec3 mo, md;
    if (rayToModel(body, o, d, mo, md)) best = rayBox(mo, md, pb.bodyLo, pb.bodyHi);
    if (rayToModel(turret, o, d, mo, md))
        if (const float t = rayBox(mo, md, pb.turretLo, pb.turretHi); t >= 0 && (best < 0 || t < best)) best = t;
    return best;
}

// Anchor points in world space (docs/3d-models.md "Anchors"): the model's fx_* points through the
// object's body / turret transform this frame.
bool ModelRenderer::buildingAnchors(const game::World& w, const Terrain& terr, int side, int building,
                                    std::string_view prefix, std::vector<AnchorWorld>& out) const {
    out.clear();
    if (!active() || side < 0 || side >= int(w.sides().size())) return false;
    const auto& sd = w.sides()[std::size_t(side)];
    if (building < 0 || building >= int(sd.buildings.size())) return false;
    const game::Building& b = sd.buildings[std::size_t(building)];
    Mat4 body, turret;
    float groundY = 0;
    if (!buildingPlacement(terr, b, body, turret, groundY)) return false;
    const int mi = modelOf(b);
    const formats::Model3D& m = models_[std::size_t(mi)];
    if (prefix == "fx_weld" && factoryWorld_ == &w && equipped(w, b)) return false;
    // An anchor under a searchlight (fx_beam) turns with it (Building life: its pose this frame, models_life.cpp).
    const Life* L = std::size_t(mi) < life_.size() && !life_[std::size_t(mi)].spin.empty() ? &life_[std::size_t(mi)] : nullptr;
    const std::size_t slot = std::size_t(side) * std::size_t(kLifePool) + std::size_t(building);
    const LifeState* st = L && slot < lifeState_.size() && lifeState_[slot].searchValid && lifeState_[slot].type == b.type &&
                                  lifeState_[slot].timeAdded == b.timeAdded
                              ? &lifeState_[slot]
                              : nullptr;
    for (const auto& a : m.anchors)
        if (a.name.compare(0, prefix.size(), prefix) == 0) {
            Vec4 lp{a.pos[0], a.pos[1], a.pos[2], 1}, ld{a.dir[0], a.dir[1], a.dir[2], 0};
            if (factoryWorld_ == &w && serviceRigs_.contains(mi) && !serviceLamp(b, mi, a.name, lp)) continue;
            if (st && a.node >= 0 && std::size_t(a.node) < L->owner.size())
                for (int k = L->owner[std::size_t(a.node)]; k >= 0; k = L->spin[std::size_t(k)].outer)
                    if (L->spin[std::size_t(k)].kind == kLifeSearch) {
                        const float* M = st->searchM;
                        auto mul = [M](const Vec4& v) {
                            return Vec4{M[0] * v.x + M[4] * v.y + M[8] * v.z + M[12] * v.w, M[1] * v.x + M[5] * v.y + M[9] * v.z + M[13] * v.w,
                                        M[2] * v.x + M[6] * v.y + M[10] * v.z + M[14] * v.w, v.w};
                        };
                        lp = mul(lp), ld = mul(ld);
                        break;
                    }
            const Mat4& T = a.onTurret ? turret : body;
            const Vec4 p = T * lp;
            Vec3 fwd{};
            if (a.dir[0] != 0 || a.dir[1] != 0 || a.dir[2] != 0) {  // the node's own axis (fx_snort, fx_beam, ...)
                const Vec4 f = T * ld;
                fwd = normalize(Vec3{f.x, f.y, f.z});
            }
            // The release height and rocket size must follow fitToFootprint.
            float size = a.size;
            if (a.name == render::kDeathHandHatch && std::size_t(mi) < fit_.size()) size *= fit_[std::size_t(mi)][0];
            out.push_back(AnchorWorld{Vec3{p.x, p.y, p.z}, size, fwd});
        }
    return !out.empty();
}

bool ModelRenderer::unitAnchors(const game::World& w, const Terrain& terr, int side, int unit, std::string_view prefix,
                                std::vector<AnchorWorld>& out) const {
    out.clear();
    if (!active() || side < 0 || side >= int(w.sides().size())) return false;
    const auto& sd = w.sides()[std::size_t(side)];
    if (unit < 0 || unit >= int(sd.units.size())) return false;
    const game::Unit& u = sd.units[std::size_t(unit)];
    if (!u.alive) return false;
    const bool flying = (u.flags & 0x140) != 0;
    const float h = flying ? float(game::fixToPixel(u.posZ) & 0xff) : float(game::fixToPixel(u.posZ));
    Mat4 body, turret, tilt;
    Vec3 at;
    if (!unitPlacement(terr, w, u, u.type, h, flying, body, turret, tilt, at)) return false;
    posedAnchors(unitModelFor(u.type, u.side), body, turret, prefix, out);
    // Effects update before this frame's draws. The last visible carry
    // transform includes the stance, both hands and any ongoing blend.
    // Prefer explicit model anchors and keep the sprite fallback for a
    // hidden unit, reused slot, rigid pack or first frame.
    if (out.empty() && prefix == "fx_muzzle" && t_.bin.units[u.type].isInfantry && !spriteInfantry(u.type)) {
        const auto key = std::uint32_t(side) << 16 | std::uint32_t(unit);
        const auto it = infantryYaw_.find(key);
        const auto& rig = anim_[std::size_t(unitModelFor(u.type, u.side))].rig;
        Vec3 tip;
        if (rig && it != infantryYaw_.end() && it->second.type == u.type && it->second.motion &&
            facingFrame_ - it->second.seen <= 1 && rig->effectPoint(*it->second.motion, key ^ u.bornTick, tip)) {
            const Vec4 p = body * Vec4{tip.x, tip.y, tip.z, 1};
            out.push_back(AnchorWorld{Vec3{p.x, p.y, p.z}, infantryScale_, {}});
        }
    }
    return !out.empty();
}

void ModelRenderer::posedAnchors(int model, const Mat4& body, const Mat4& turret, std::string_view prefix,
                                 std::vector<AnchorWorld>& out) const {
    const formats::Model3D& m = models_[std::size_t(model)];
    for (const auto& a : m.anchors)
        if (a.name.compare(0, prefix.size(), prefix) == 0) {
            const Mat4& M = a.onTurret ? turret : body;
            const Vec4 p = M * Vec4{a.pos[0], a.pos[1], a.pos[2], 1};
            // Only the optional flash markers use a node's own +Y direction.
            // Keep the existing forward axis for headlights and older models.
            const bool oriented = prefix == "fx_flash_";
            if (oriented && a.node < 0) continue;
            const Vec4 axis = oriented ? Vec4{a.dir[0], a.dir[1], a.dir[2], 0} : Vec4{0, 0, -1, 0};
            const Vec4 f = M * axis;
            out.push_back(AnchorWorld{Vec3{p.x, p.y, p.z}, a.size, normalize(Vec3{f.x, f.y, f.z})});
        }
}

// The site rig is another draw of a visible building, with the same
// ground plane, fog, light and shadow pass. There is no game object.
void ModelRenderer::drawSite(const game::Building& b, const Draw& d, float p) {
    using namespace render::site;
    if (siteKit_ < 0 || siteKit_ >= int(gpu_.size())) return;
    const auto rect = render::buildupFootprint(t_.bin.buildings[b.type], b.tileX, b.tileY);
    const float x = (rect.x0 + rect.x1) * .5f, z = (rect.y0 + rect.y1) * .5f;
    Layout l{rect.x1 - rect.x0, rect.y1 - rect.y0, std::max(gpu_[d.model].top, 6.f)};
    // Pick the highest accessible roof module. Reject spots under a
    // taller part. Match the UNORM8 timing used by the vertex shader.
    const auto& parts = assembly_[d.model].parts;
    auto timeByte = [](float val) { return std::round(val * 255) / 255; };
    for (const auto& a : parts) {
        if (a.motion != render::AssembleMotion::Lower || a.hi[1] <= l.lift.top) continue;
        const Lift load{d.bodyM.m[12] + a.pivot[0] - x, a.hi[1], d.bodyM.m[14] + a.pivot[2] - z,
                        siteTime(timeByte(a.t0)), timeByte(a.dur) * kSpan, a.param, a.hi[1] - a.lo[1]};
        if (!canLift(l, load)) continue;
        const bool blocked = std::any_of(parts.begin(), parts.end(), [&](const AssemblyPart& o) {
            return o.hi[1] > load.top && o.lo[0] < a.pivot[0] + 5 && o.hi[0] > a.pivot[0] - 5 &&
                   o.lo[2] < a.pivot[2] + 2 && o.hi[2] > a.pivot[2] - 2;
        });
        if (!blocked) l.lift = load;
    }
    const auto frame = pose(l, p);
    for (int i = 0; i < frame.count; ++i) {
        const auto& a = frame.items[i];
        Draw part;
        part.model = siteKit_;
        part.bodyPose = int(a.piece);
        part.bodyM = translate(x + a.x, d.plane[3] + kFoundationLift + a.y, z + a.z);
        part.bodyM.m[0] = a.sx;
        part.bodyM.m[5] = a.sy;
        part.bodyM.m[10] = a.sz;
        part.plane[3] = d.plane[3];
        part.shadowOnly = d.shadowOnly;
        part.alpha = d.alpha;
        part.cullReach = d.cullReach;
        std::copy_n(d.house, 3, part.house);
        draws_.push_back(part);
    }
}

void ModelRenderer::collect(const ModelFrame& f) {
    const game::World& w = *f.world;
    frameWorld_ = &w;  // (modelOf: the PS1 walls' link frames)
    auto hidden = [&](int cx, int cy) {
        if (!w.inBounds(cx, cy)) return true;
        return f.shroudOn && (w.cell(cx, cy).shroud & 0xF) == 1;
    };
    // Buildings with walkable cells (docs/3d-models.md "Walkable cells"): their draws, for the
    // units standing on those cells below.
    struct WalkBuilding {
        int tileX, tileY;
        std::uint32_t mask;
        std::size_t draw;
    };
    std::vector<WalkBuilding> walkers;
    tickFrac_ = float(f.time * 20.0 - double(w.gameTicks()));  // (buildupProgress clamps it)
    tickClock_ += std::clamp(double(f.frameDt), 0.0, 0.1);
    if (w.gameTicks() != tickSeen_) {
        if (tickSeen_ != 0xFFFFFFFFu && w.gameTicks() == tickSeen_ + 1 && tickClock_ > tickStart_)
            tickPeriod_ += (std::clamp(tickClock_ - tickStart_, 0.005, 0.2) - tickPeriod_) * 0.2;
        tickSeen_ = w.gameTicks();
        tickStart_ = tickClock_;
    }
    smoothTickFrac_ = float(std::clamp((tickClock_ - tickStart_) / tickPeriod_, 0.0, 1.0));
    updateSettled(w);
    lifeFrame(f);
    silNear_.clear();
    silNearW_ = w.width();
    if (silOn_ && !sheet_ && !machineryOnly_) {
        silNear_.assign(std::size_t(w.width() * w.height()), 0);
        for (const auto& side : w.sides())
            for (int i = side.firstBuilding; i >= 0; i = side.nextObject(i)) {
                const auto& b = side.buildings[std::size_t(i)];
                if (!b.alive) continue;
                const auto& t = t_.bin.buildings[b.type];
                if (t.specialBehavior == game::building_behaviour::kConcrete) continue;
                const int bw = std::max(1, int(t.artWidth) / 32), bh = std::max(1, int(t.artHeight) / 32);
                for (int y = std::max(0, b.tileY - 2); y < std::min(w.height(), b.tileY + bh + 2); ++y)
                    for (int x = std::max(0, b.tileX - 2); x < std::min(w.width(), b.tileX + bw + 2); ++x)
                        silNear_[std::size_t(y * w.width() + x)] = 1;
            }
    }
    beginFactories(f);
    const bool life = f.buildingLife && !lifeOff_;
    // Buildings (a lambda: also the fog of war's remembered ghosts, render/fog_view.hpp).
    {
        auto addBuilding = [&](std::size_t si, const game::Side& side, int bi, const game::Building& b) {
            if (!b.alive || b.type < 0 || b.type >= int(buildingModel_.size())) return;
            if (machineryOnly_ && (b.flags & 0x100000)) return;
            const int mi = modelOf(b);  // (damaged models: below half health)
            if (mi < 0 || mi >= int(gpu_.size())) return;
            const auto& t = t_.bin.buildings[b.type];
            const int fw = std::max(1, int(t.artWidth) / 32), fh = std::max(1, int(t.artHeight) / 32);
            bool vis = false;
            for (int y = 0; y < fh && !vis; ++y)
                for (int x = 0; x < fw && !vis; ++x) vis = !hidden(b.tileX + x, b.tileY + y);
            if (!vis) return;
            const GpuModel& g = gpu_[std::size_t(mi)];
            Draw d;
            float groundY = 0;
            if (!buildingPlacement(*f.terrain, b, d.bodyM, d.turretM, groundY)) return;
            d.cullReach = 600;
            const Vec3 at{d.bodyM.m[12], groundY, d.bodyM.m[14]};
            d.plane[3] = groundY;
            ModelBounds bounds{g.radius, g.bottom, g.top};
            if (onSite_ && (b.flags & game::building_flags::kRising) && render::dropInType(t)) {
                // Both the camera and the shadow map must keep the bridge
                // until it too leaves the frame, even at maximum zoom.
                const auto r = render::buildupFootprint(t, b.tileX, b.tileY);
                const float rx = std::max(at.x - r.x0, r.x1 - at.x) + render::site::kSideSpace;
                const float rz = std::max(at.z - r.y0, r.y1 - at.z) + render::site::kSideSpace;
                bounds.radius = std::max(bounds.radius, std::hypot(rx, rz));
                bounds.top = std::max(bounds.top, 6.f) + render::site::kOverhead;
            }
            const auto visibility = modelVisibility(f, at, d.bodyM, bounds, d.cullReach,
                                                    g.projectShadow ? d.plane : nullptr);
            if (visibility == ModelVisibility::Outside) return;
            d.shadowOnly = visibility == ModelVisibility::Shadow;
            d.model = mi;
            d.flash = (b.flicker & 2) ? 0.43f : 0.0f;
            d.shadowM = translate(d.bodyM.m[12], groundY + 0.6f, d.bodyM.m[14]);
            d.dustBand = std::clamp(0.15f * g.top, 3.0f, 12.0f);  // Realistic grade: sand drifted against the walls
            d.turret = g.turret.count > 0;
            if (g.emissive)  // thin strips: a bit more
                d.emit = 1.6f * render::buildingGlow(w, t_, int(si), bi, f.lamps, f.time, true,
                                                     std::size_t(mi) < glowBlink_.size() ? glowBlink_[std::size_t(mi)] : 0);
            // Build-up / selling: a plane rising from the foundation (the flat parts up to 1.5 px stand
            // from the start) to the top of the model. Drop-in: buildingPlacement lifted / squashed the
            // matrices, model_vs unfolds the height bands; the lamps / emission fade in at the end.
            const float pa = assembleProgress(int(si), bi, b);
            if (pa >= 0 || pa == -2.0f) {
                // Assemble (render/building_assemble.hpp): model_vs moves the parts (skin.w = 1 + p); a
                // settled building (mission start, a save) stands finished.
                if (pa >= 0) {
                    d.unfold[1] = std::max(g.top, 2.0f);
                    d.unfold[2] = 1.0f + (onSite_ ? render::site::meshTime(pa) : pa);
                    d.emit *= render::assembleLight(pa);
                }
            } else if (const float p = dropInProgress(b); p >= 0) {
                const render::DropInPose dp = render::dropInPose(p, render::dropInFromGround(t), std::max(g.top, 2.0f));
                d.unfold[0] = 1.0f + dp.unfold;
                d.unfold[1] = std::max(g.top, 2.0f);
                d.emit *= dp.light;
            } else if (const float pr = riseProgress(b); pr >= 0) {
                // Rise from rock (render/building_rise.hpp): buildingPlacement lowered the matrices; model_fs clips
                // what is still below the ground (build[0]) and dusts the walls just above it with rock (build[1] < 0:
                // the band's height); the shadows are cast by the part that stands (riseSink undone, squashed).
                const render::RisePose rp = render::risePose(pr, std::max(g.top, 2.0f));
                d.build[0] = groundY + 0.5f;
                d.build[1] = -std::max(rp.rock * std::clamp(0.3f * g.top, 4.0f, 14.0f), 0.001f);
                d.build[2] = rp.rock;
                d.buildK = std::max(rp.stands, 0.02f);
                d.riseSink = rp.sink;
                d.emit *= rp.light;
            } else if (const float p2 = render::buildupProgress(t_, b, tickFrac_); p2 >= 0) {
                const float p = p2;
                d.build[0] = groundY + kFoundationLift + 1.5f + p * (std::max(g.top, 2.0f) - 1.5f + 0.5f);
                d.build[1] = 4.0f * std::clamp(std::min(p, 1.0f - p) * 12.0f, 0.0f, 1.0f) + 0.001f;
                d.build[2] = float(std::fmod(f.time * 6.0, 3.0));
                d.buildK = std::max(p, 0.02f);
            }
            // A destroyed building (docs/3d-mode.md "Building death"): the original draws it whole for its 30-tick
            // death and removes it on the last one - with the explosions gone that is a whole model and its shadow
            // popping out of the frame. Here it chars, then crumbles and sinks into its footprint over the death
            // timer (the vehicle hulks' shader), so the last drawn frame is already empty. Render only.
            // (deadTimer 0 / 1 are also the sold / removed ones: only a building seen dying from >= 2 goes on.)
            // (one row per side as large as the largest pool: "Unit limit: Unlimited" has 10000 slots, not 1000)
            constexpr std::size_t kDyingRow = game::kMaxObjectsUnlimited;
            if (dying_.size() < w.sides().size() * kDyingRow) dying_.assign(w.sides().size() * kDyingRow, 0);
            std::uint8_t& dyingFlag = dying_[si * kDyingRow + std::size_t(bi)];
            if (b.state != 17) dyingFlag = 0;
            else if (b.deadTimer >= 2 && b.deadTimer <= 30) dyingFlag = 1;
            if (life && dyingFlag && b.state == 17 && !deathFadeOff()) {
                const float prog = std::clamp(1.0f - (float(b.deadTimer) + 1.0f - smoothTickFrac_) / 31.0f, 0.0f, 1.0f);
                const auto sstep = [](float a, float c, float x) {
                    const float k = std::clamp((x - a) / (c - a), 0.0f, 1.0f);
                    return k * k * (3 - 2 * k);
                };
                const float dissolve = sstep(0.4f, 0.95f, prog);
                if (prog >= 0.95f) return;  // nothing left of it
                d.wreck[0] = sstep(0.0f, 0.4f, prog);
                d.wreck[1] = dissolve > 0.0f ? -dissolve : 0.7f * (1.0f - prog);
                const Mat4 sink = squashAbove(groundY, 1.0f - 0.9f * sstep(0.35f, 0.95f, prog));  // sinks into its footprint
                d.bodyM = sink * d.bodyM;
                d.turretM = sink * d.turretM;
                if (dissolve > 0.55f) d.alpha = 0.999f;  // (mostly crumbled: out of the shadow casters, like a hulk)
                d.emit *= 1.0f - sstep(0.0f, 0.5f, prog);
                d.whole = true;
            }
            // Building life (docs/3d-mode.md "Building life"; models_life.cpp): spinning parts by node name (a dish
            // replaces the original animation's stepped pose), the idle turret's scan.
            const bool lifeDish = life && std::size_t(mi) < life_.size() && life_[std::size_t(mi)].dish;
            float launchFrame = -1;
            if (const int pose = lifeDish ? -1 : buildingPose(w, b, mi); pose >= 0) {  // animation frame / silo level
                const auto& ai = anim_[std::size_t(mi)];
                // The live flyer is interpolated from the previous tick. Sample
                // the shaft on that same clock to avoid holding the release twice.
                const float frame = ai.launch && smoothMotion_ ? std::max(0.f, float(pose - 1) + tickPhase_) : float(pose);
                d.palette = paletteFor(mi, ai.poseAnim, frame / kPoseFps);
                if (ai.launch && d.palette >= 0) launchFrame = frame;
                if (std::size_t(pose) < g.bodyPoses.size() && g.bodyPoses[std::size_t(pose)].count) d.bodyPose = pose;
            }
            if (life) {
                const bool turns = d.turret && (t.barrelArt >= 0 || t.actLikeTurret);
                const bool building = (b.flags & game::building_flags::kRising) || d.unfold[0] > 0 || d.unfold[2] > 0 || d.build[1] != 0;
                float off = 0;
                const int pal = buildingLife(w, int(si), bi, b, mi, building, turns, off);
                if (pal >= 0 && d.palette < 0) d.palette = pal;
                if (off != 0) {
                    const formats::Model3D& m = models_[std::size_t(mi)];
                    d.turretM = d.bodyM * translate(m.turretPivot[0], m.turretPivot[1], m.turretPivot[2]) *
                                yawM(facingAngle(b.facing) + off) *
                                translate(-m.turretPivot[0], -m.turretPivot[1], -m.turretPivot[2]);
                }
            }
            const int colour = render::sideColour(w, side.id);
            const formats::Rgba c = colours_[std::size_t(std::clamp(colour, 0, formats::kColourRows - 1))][8];
            d.house[0] = float(c & 0xFF) / 255.0f;
            d.house[1] = float((c >> 8) & 0xFF) / 255.0f;
            d.house[2] = float((c >> 16) & 0xFF) / 255.0f;
            if (models_[std::size_t(mi)].ps1)
                ps1Light(models_[std::size_t(mi)], colour, true, b.health * 2 < game::wholeHealth(b, std::int32_t(t.hitPoints)), d.house, d.ps1Amb);
            chooseLevel(f, d, Vec3{d.bodyM.m[12], groundY, d.bodyM.m[14]}, objectKey(Kind::Building, mi, int(si), bi));
            const auto firstPiece = draws_.size();
            if (launchFrame >= 0 && !machineryOnly_) drawLaunch(d, int(si), launchFrame);
            if (onSite_ && pa >= 0 && b.state != 17) drawSite(b, d, pa);
            if (!d.shadowOnly && life && !animOff_ && d.palette >= 0 && b.state != 17 && !(b.flags & game::building_flags::kRising)
                && d.unfold[0] == 0 && d.unfold[2] == 0 && d.build[1] == 0) {
                if (workshop_.contains(mi)) factoryDraw(f, b, d);
                if (serviceRigs_.contains(mi)) servicePad(f, b, d);
            }
            if (machineryOnly_) {
                d.tile = render::MachinerySheet::key(int(si), bi);
                d.tileCells = 3;
                for (auto k = firstPiece; k < draws_.size(); ++k) {
                    draws_[k].tile = d.tile;
                    draws_[k].tileCells = 3;
                }
            }
            if (walkPipe_ && !d.shadowOnly)
                if (const std::uint32_t m = walkMask(b.type); m) {
                    d.walk[0] = float(b.tileX * 32);
                    d.walk[1] = float(b.tileY * 32);
                    d.walk[2] = float(m);
                    d.walk[3] = groundY + 1.25f;  // its floor (lifted 0.75 px) stays an ordinary part
                    walkers.push_back({b.tileX, b.tileY, m, draws_.size()});
                }
            draws_.push_back(d);
        };
        // Fog of war fades (render/fog_fade.hpp; not in the 2D machinery sheets: MapRenderer fades those tiles itself).
        const render::FogFade* fogFade = machineryOnly_ ? nullptr : render::currentFogFade();
        auto faded = [&](std::size_t from, float a) {
            if (a < 1.0f)
                for (std::size_t k = from; k < draws_.size(); ++k) draws_[k].alpha *= std::max(a, 0.001f);
        };
        for (std::size_t si = 0; si < w.sides().size(); ++si) {
            const auto& side = w.sides()[si];
            for (int bi = side.firstBuilding; bi >= 0; bi = side.nextObject(bi))
                if (!render::fogHidesBuilding(w, side.buildings[std::size_t(bi)])) {  // (never seen as it is)
                    const float a = fogFade ? fogFade->buildingAlpha(side.buildings[std::size_t(bi)]) : 1.0f;
                    if (a <= 0.0f) continue;
                    const std::size_t n = draws_.size();
                    addBuilding(si, side, bi, side.buildings[std::size_t(bi)]);
                    faded(n, a);
                }
        }
        if (const game::FogOfWar* fog = render::currentFog())  // remembered as last seen, gone out of sight
            for (const game::Building& g : fog->ghosts())
                if (g.side >= 0 && std::size_t(g.side) < w.sides().size() && g.index >= 0)
                    addBuilding(std::size_t(g.side), w.sides()[std::size_t(g.side)], g.index, g);
        if (fogFade)  // remembered ones seen gone: dissolving
            for (const auto& fb : fogFade->fadingBuildings())
                if (fb.alpha > 0.0f && fb.b.side >= 0 && std::size_t(fb.b.side) < w.sides().size() && fb.b.index >= 0) {
                    const std::size_t n = draws_.size();
                    addBuilding(std::size_t(fb.b.side), w.sides()[std::size_t(fb.b.side)], fb.b.index, fb.b);
                    faded(n, fb.alpha);
                }
    }
    // A ground unit on (or reaching 8 px into) a walkable cell of a building model gets that
    // building's stencil reference (1..255, given in the order met); the building draws its parts
    // over its walkable cells after the units, except where such a unit of its own is in front.
    int nextRef = 1;
    auto walkOn = [&](std::size_t unitDraw, float gx, float gy) {
        if (walkers.empty() || unitDraw >= draws_.size()) return;
        constexpr float r = 8;
        for (const float ox : {0.0f, -r, r})
            for (const float oy : {0.0f, -r, r}) {
                const int cx = int(std::floor((gx + ox) / 32)), cy = int(std::floor((gy + oy) / 32));
                for (const WalkBuilding& wb : walkers) {
                    const int dx = cx - wb.tileX, dy = cy - wb.tileY;
                    if (dx < 0 || dy < 0 || dx > 3 || dy > 3 || !(wb.mask & (1u << (dy * 4 + dx)))) continue;
                    Draw& bd = draws_[wb.draw];
                    if (bd.walkRef == 0) {
                        if (nextRef > 255) return;
                        bd.walkRef = nextRef++;
                    }
                    draws_[unitDraw].walkRef = bd.walkRef;
                    return;
                }
            }
    };
    // Retire stale slots in batches. Clearing the whole map at a population limit
    // would reset the facing and gait of every visible soldier in a large battle.
    ageFacings();
    if (!machineryOnly_) updateFlyers(f, w);  // carryall pose before cargo
    // One flyer (a world unit or a render-only ghost, FlyerGhosts): drawn faded by the shroud / the storm beyond the map.
    auto drawFlyer = [&](std::size_t si, const game::Side& side, const game::Unit& u) {
        const float gx = float(game::fixToPixel(u.posX)), gy = float(game::fixToPixel(u.posY));
        // Flyers over a shrouded cell (or outside the map: arriving carryalls / frigates) are not drawn -
        // the ground point under them decides, as in 2D and Renderer3D::addFlyers. (Without this, enemy
        // carryalls / ornithopters showed as dark silhouettes over the black shroud.)
        float hx = gx, hy = gy;  // (the Death Hand: where it is drawn, render/death_hand_flight.hpp)
        if (render::DeathHandLeg leg; missileLeg(*this, *f.terrain, w, u, leg)) {
            float dh = 0;
            render::deathHandPoint(leg, gx, gy, 0, hx, hy, dh);
        }
        // At the edge of the shroud a flyer fades in / out with the mask's darkness under its ground
        // point instead of popping on / off at the cell border (SoftShroud::flyerFade: gone where the
        // cell is shrouded, fully there once the ground under it is a third lit; its lamps fade
        // with it, Renderer3D::addLampFlares). Its colour: model_fs, Draw::air.
        // Beyond the map with the storm over the world there (storm-v5): the storm's density at its ground point
        // fades it (flyerFadeBeyond), over the terrain 3D shows there, instead of culling it at the edge.
        const bool beyondMap = f.stormBeyond && f.shroudField && !w.inBounds(int(std::floor(hx / 32)), int(std::floor(hy / 32)));
        // (smoke3: with the soft mask its own fade decides - it is 0 over every fully shrouded cell; the cell test flipped at
        // cell borders. Without a mask: the cell test.)
        const bool shrouded = beyondMap ? false : hidden(int(std::floor(hx / 32)), int(std::floor(hy / 32)));
        float fade = beyondMap                     ? f.shroudField->flyerFadeBeyond(hx, hy, f.mapW, f.mapH)
                     : f.shroudOn && f.shroudField ? f.shroudField->flyerFade(hx, hy)
                     : shrouded                    ? 0.0f
                                                   : 1.0f;
        // The shader paints a flyer with the mask where the view ray through it meets the ground (model_fs, light.w 2:
        // the ground it is seen against), not the one straight below it: a craft below the lit ground's edge as seen
        // from the camera was drawn solid black over the storm, with its shadow on the lit sand. Its fade takes the mask
        // there too, so craft and shadow are gone together wherever the craft is not seen.
        if (fade > 0.0f && f.shroudOn && f.shroudField && f.camera) {
            const float gh = f.terrain->height(hx, hy), wy = flyerGround(*f.terrain, u) + flyerAltitude(u);
            const float dy = f.eye.y - wy;
            if (dy > 1.0f && wy > gh) {
                const float k = (wy - gh) / dy;
                const float rx = hx + (hx - f.eye.x) * k, ry = hy + (hy - f.eye.z) * k;
                fade = std::min(fade, f.stormBeyond ? f.shroudField->flyerFadeBeyond(rx, ry, f.mapW, f.mapH) : f.shroudField->flyerFade(rx, ry));
            }
        }
        // A flyer's shadow shows only to the degree the craft itself is visible (owner 2026-11-27: the shadow of a craft
        // hidden in the storm / over the shroud lay on visible sand, and would give an enemy aircraft away). Gone or
        // mostly faded (fade < kShadowFade): neither craft nor shadow caster is drawn - ghosts and cargo included, all
        // of this flyer's draws go. Mostly there: the shadow stays at full strength from a full copy of each draw
        // (Draw::shadowOnly) while the body is still faded; the shadow map has no per-caster strength, so the
        // shadow comes in over the last part of the fade. (Beyond the map the fade is the storm's, draws below alpha 1
        // cast nothing: shadow and craft fade out together.)
        // (smoke3: a world flyer's fade eases over time - in ~0.35 s, out ~0.25 s - so it sinks into the storm / comes out of
        // it smoothly instead of popping as its ground point crosses cells; the shadow switches with hysteresis: on above
        // 0.75, off below 0.45, never on and off again while the craft hovers at the edge)
        bool shadowOn = fade >= 0.6f;
        const float rawFade = fade;
        const game::Unit* base = side.units.data();
        if (&u >= base && &u < base + side.units.size()) {
            const std::uint32_t key = std::uint32_t(si) << 16 | std::uint32_t(&u - base);
            FlyerFadeState& st = flyerFades_[key];
            const float now = float(f.time);
            const float dt = std::clamp(now - st.t, 0.0f, 0.25f);
            const bool fresh = st.t <= 0.0f || now - st.t > 1.0f || now < st.t;
            st.v = fresh ? fade : fade + (st.v - fade) * std::exp(-dt / (fade > st.v ? 0.35f : 0.25f));
            if (std::fabs(st.v - fade) < 0.004f) st.v = fade;
            st.t = now;
            fade = st.v;
            st.shadow = fresh ? fade >= 0.6f : st.shadow ? fade > 0.45f : fade >= 0.75f;
            shadowOn = st.shadow;
            // (D2K_FLYER_FADE_LOG=file, checks only: per frame and flyer the old rule's fade - the cell test -, the raw mask
            // fade, the eased fade and the shadow)
            static FILE* fl = [] {
                const char* e = std::getenv("D2K_FLYER_FADE_LOG");
                return e && *e ? std::fopen(e, "w") : nullptr;
            }();
            if (fl)
                std::fprintf(fl, "%.4f,%u,%d,%.4f,%.4f,%d\n", double(now), unsigned(key), shrouded ? 1 : 0, double(rawFade), double(fade),
                             st.shadow ? 1 : 0);
        }
        // Large maps: a flight's start / end fades in / out (render/flyer_fade.hpp, wall time); its shadow with it (on from
        // 0.6, the shadow map has no per-caster strength).
        if (const float lf = (f.flyerFade ? f.flyerFade->alpha(u.side, u.index) : 1.0f) *
                             (machineryOnly_ ? 1.0f : render::fogUnitAlpha(u));  // (and the fog of war's: render/fog_fade.hpp)
            lf < 1.0f) {
            fade *= lf;
            if (lf < 0.6f) shadowOn = false;
        }
        if (beyondMap && fade <= 0.0f) return;
        if (!beyondMap && fade <= 0.0f) return;  // (shrouded / dark: not drawn at all, so its shadow does not show it)
        flyerFade_ = fade > 0 ? fade : 1.0f;
        const std::size_t firstDraw = draws_.size();
        struct ShadowOnly {
            std::vector<Draw>& v;
            std::size_t n;
            float fade;
            bool on;
            ~ShadowOnly() {
                if (fade >= 1) return;
                const std::size_t end = v.size();
                if (!on) return;  // (the faded body casts nothing: its draws have alpha < 1)
                for (std::size_t k = n; k < end; ++k) {
                    if (v[k].ghost) continue;
                    Draw sd = v[k];
                    sd.alpha = std::min(1.0f, sd.alpha / fade);
                    sd.shadowOnly = true;
                    v.push_back(sd);
                }
            }
        } shadowOnly{draws_, firstDraw, beyondMap ? 1.0f : fade, shadowOn};
        const float h = flyerAltitude(u);
        addUnit(f, w, int(si), u, u.type, h, true);
        if (u.flags & 0x20000000) {
            const auto& dl = side.deliveries[std::size_t(u.lastMoved % 10)];
            const int cargo = dl.units[0];
            if (cargo < 0xfe) addUnit(f, w, int(si), u, cargo, h - 10.0f, true);
        }
        flyerFade_ = 1;
    };
    if (!serviceBays_.empty()) serviceTraffic(f);
    // Ground units, flyers (+ a delivery carryall's cargo) at their height (Renderer3D's rules).
    for (std::size_t si = 0; si < w.sides().size(); ++si) {
        const auto& side = w.sides()[si];
        for (int ui = side.firstUnit; ui >= 0; ui = side.nextObject(ui)) {
            const auto& u = side.units[std::size_t(ui)];
            if (!u.alive) continue;
            if (machineryOnly_ && ((u.flags & 0x1200140) || (fx_ && u.state == game::UnitState::Dead &&
                fx_->hulkOwns(u.side, u.index)))) continue;
            if (fx_ && u.state == game::UnitState::Dead && fx_->breakingUp(u)) continue;
            if (f.breaches && f.breaches->replaces(u, w.gameTicks())) continue;
            // Vehicle wrecks: a dying vehicle a hulk was made of gives the hulk its drawn pose (once); the hulk
            // is drawn in its place.
            if (wrecks_ && u.state == game::UnitState::Dead)
                if (Wrecks::Hulk* h = wrecks_->owner(int(si), ui)) {
                    if (!h->posed) poseWreck(f, w, *h, &u);
                    continue;
                }
            const float gx = float(game::fixToPixel(u.posX)), gy = float(game::fixToPixel(u.posY));
            if (!(u.flags & 0x200140)) {
                if (hidden(int(std::floor(gx / 32)), int(std::floor(gy / 32))) || render::fxHideUnits()) continue;
                const float fa = machineryOnly_ ? 1.0f : render::fogUnitAlpha(u);  // (fog of war: fading in)
                if (fa <= 0.0f) continue;
                const std::size_t n = draws_.size();
                addUnit(f, w, int(si), u, u.type, float(game::fixToPixel(u.posZ)), false);
                if (fa < 1.0f)
                    for (std::size_t k = n; k < draws_.size(); ++k) draws_[k].alpha *= fa;
                if (draws_.size() > n && !draws_[n].shadowOnly) walkOn(n, gx, gy);
            } else if ((u.flags & 0x140) && !(u.flags & 0x200000)) {
                drawFlyer(si, side, u);
            }
        }
    }
    if (!serviceBays_.empty()) finishServices(f);
    if (machineryOnly_) return;
    if (f.ghosts)
        for (const game::Unit& g : f.ghosts->units())
            if (g.side >= 0 && g.side < int(w.sides().size())) drawFlyer(std::size_t(g.side), w.sides()[std::size_t(g.side)], g);
    if (f.flyerFade)  // large maps: leaving flyers the simulation removed, flown on while they fade out
        for (const game::Unit& g : f.flyerFade->ghosts())
            if (g.side >= 0 && g.side < int(w.sides().size())) drawFlyer(std::size_t(g.side), w.sides()[std::size_t(g.side)], g);
    // Fog of war: units gone out of sight, frozen where last seen while they fade out (render/fog_fade.hpp; draw only).
    if (const render::FogFade* fogFade = render::currentFogFade(); fogFade && !render::fxHideUnits())
        for (const game::Unit& g : fogFade->ghosts()) {
            if (g.side < 0 || g.side >= int(w.sides().size())) continue;
            if (g.flags & 0x140) {
                drawFlyer(std::size_t(g.side), w.sides()[std::size_t(g.side)], g);
                continue;
            }
            const float a = fogFade->unitAlpha(g);
            const float gx = float(game::fixToPixel(g.posX)), gy = float(game::fixToPixel(g.posY));
            if (a <= 0.0f || hidden(int(std::floor(gx / 32)), int(std::floor(gy / 32)))) continue;
            const std::size_t n = draws_.size();
            addUnit(f, w, g.side, g, g.type, float(game::fixToPixel(g.posZ)), false);
            for (std::size_t k = n; k < draws_.size(); ++k) draws_[k].alpha *= a;
        }
    if (f.breaches && !render::fxHideUnits())
        for (const auto& a : f.breaches->active()) addSwallowed(f, a);
    if (wrecks_ && wrecks_->any()) addWrecks(f);
    if (fx_ && !fx_->detonations().empty()) addDevastators(f);
    if (hasCrateModel()) addCrates(f);
    addDecor(f);
}

// The swallowed model is no longer a unit. In particular, never ask the motion
// caches for its slot: by now a completely different unit may occupy it.
bool ModelRenderer::carriedHull(const Terrain& terrain, const sandworm::Strike& strike, CarriedHull& out,
                                std::vector<render::LampMount>* lamps) const {
    const auto& m = strike.meal;
    const auto& u = m.victim;
    const auto pose = sandworm::pose(strike, strike.age);
    if (!pose.caught || !hasUnitModel(u.type)) return false;
    const int mi = unitModelFor(u.type, u.side);
    if (mi < 0 || mi >= int(gpu_.size())) return false;
    const auto& model = models_[std::size_t(mi)];
    const auto& g = gpu_[std::size_t(mi)];
    const auto& tp = t_.bin.units[u.type];
    const auto p = unitPose(u, u.type, mi);
    const float x = u.posX / 65536.f, z = u.posY / 65536.f;
    const Vec3 origin{float(m.x), terrain.height(float(m.x), float(m.y)), float(m.y)};
    const Vec3 start{x + (p.framed ? p.shiftE : 0), terrain.height(x, z), z - (p.framed ? p.shiftN : 0)};
    const float scale = (tp.isInfantry ? infantryScale_ : 1) * (p.framed ? p.scale : 1);
    const float mid = std::clamp((g.top + g.bottom) * 0.5f * scale, 2.0f, 16.0f);
    const float yaw = p.framed ? radians(p.yaw) : facingAngle(u.facing);
    Vec3 from = start - origin;
    if (machineryOnly_) {
        // The 2D terrain has square cells. Undo the vertical compression
        // of a sheet before the lift, matching the driving tile's baseline.
        from.z = sheet_->groundZ(from.z + std::clamp(g.top * .30f, 2.8f, 5.f));
    }
    out.centre = origin + pose.carry(from, mid);
    out.body = pose.hull(out.centre, mid, yaw, scale, tp.isInfantry);
    out.ground = origin.y;
    out.crush = tp.isInfantry ? 0 : pose.crush;
    Mat4 part;
    if (g.turret.count > 0) {
        const auto& pv = model.turretPivot;
        const float rel = tp.barrelArt >= 0 ? facingAngle(u.facingTurret - u.facing) : 0;
        const float crush = out.crush;
        part = translate(pv[0] + crush * 5, pv[1] + crush * 14, pv[2] - crush * 3) *
               yawM(rel + crush * 1.5f) * rollM(crush * 2.25f) * translate(-pv[0], -pv[1], -pv[2]);
        out.turret = out.body * part;
    }
    if (lamps) {
        for (const auto& a : model.anchors) {
            if (!a.name.starts_with("fx_light")) continue;
            const auto local = a.onTurret ? part : Mat4{};
            const auto p = local * Vec4{a.pos[0], a.pos[1], a.pos[2], 1};
            const auto f = local * Vec4{0, 0, -1, 0};
            lamps->push_back({a.name, {p.x, p.z, p.y, a.size, f.x, f.z, f.y}});
        }
    }
    return true;
}

void ModelRenderer::addSwallowed(const ModelFrame& f, const sandworm::Strike& strike, Vec3* sheetCentre) {
    CarriedHull carried;
    if (!carriedHull(*f.terrain, strike, carried, nullptr)) return;
    const auto& u = strike.meal.victim;
    const int mi = unitModelFor(u.type, u.side);
    const auto& g = gpu_[std::size_t(mi)];
    const auto& tp = t_.bin.units[u.type];
    const auto p = unitPose(u, u.type, mi);
    const auto at = carried.centre;
    if (sheetCentre) {
        *sheetCentre = at;
    } else {
        float sx, sy;
        if (!f.camera->project(at, sx, sy) || sx < -400 - f.cullMarginX || sx > f.camera->viewW() + 400 + f.cullMarginX ||
            sy < -400 || sy > f.camera->viewH() + 400) return;
    }
    Draw d;
    d.model = mi;
    if ((u.flags & game::unit_flags::kCloaked) || u.stealthTimer != 0) d.alpha = 0.5f;
    if (p.anim >= 0 || p.bodyPose >= 0 || p.framed) poseUnit(d, mi, p, nullptr, {}, {});
    if (tp.isInfantry && d.palette >= 0) {
        const auto& rig = anim_[std::size_t(mi)].rig;
        if (rig) d.palette = rig->airborne(d.palette, paletteData_, strike.age);
    }
    const int house = render::sideColour(*f.world, u.side);
    const formats::Rgba c = colours_[std::size_t(std::clamp(house, 0, formats::kColourRows - 1))][8];
    d.house[0] = float(c & 255) / 255, d.house[1] = float((c >> 8) & 255) / 255, d.house[2] = float((c >> 16) & 255) / 255;
    const auto& model = models_[std::size_t(mi)];
    if (model.ps1) ps1Light(model, house, false, false, d.house, d.ps1Amb);
    const float crush = carried.crush;
    d.whole = true;
    d.bodyM = carried.body;
    d.turret = g.turret.count > 0;
    if (d.turret) d.turretM = carried.turret;
    d.wreck[0] = crush * 0.86f;
    d.wreck[1] = (1 - crush) * crush * 3.2f;
    d.plane[3] = carried.ground;
    d.shadowM = translate(at.x, carried.ground + 0.6f, at.z);
    draws_.push_back(d);
}

void ModelRenderer::setDecor(const render::decor::Layer* layer) {
    decor_ = layer;
    if (!layer || source_ == Source::Ps1) return;
    const std::size_t first = models_.size();
    std::vector<std::pair<std::string, std::string>> want;
    for (const auto& in : layer->instances()) {
        const std::string id = in.def().prop;
        if (decorModel_.count(id)) continue;
        decorModel_[id] = -2;  // (resolved below)
        std::error_code ec;
        if (const std::string f = fileFor("props", id); fs::exists(f, ec)) want.emplace_back(f, id);
    }
    readAhead(want);
    for (auto& [id, mi] : decorModel_)
        if (mi == -2) {
            mi = getModel("props", id);
            SDL_Log("Decoration props: %s %s", id.c_str(), mi >= 0 ? "model loaded" : "has no model");
        }
    pre_.clear();
    if (models_.size() > first) finishModels(first);
}

// Decoration props: our models where the original tiles paint a wreck / bones / a ruin (render/decor_props.hpp). On
// the ground at the footprint's centre, turned and scaled as the table says; drawn like the other models (lit,
// shadowed, shrouded: hidden while every cell under it is black shroud).
void ModelRenderer::addDecor(const ModelFrame& f) {
    if (!decor_ || decor_->empty() || !f.world || !f.terrain || !f.camera) return;
    const game::World& w = *f.world;
    const render::decor::TileFn tileAt = [&w](int x, int y) { return int(w.cell(x, y).tile & 0x0FFF); };
    for (const auto& in : decor_->instances()) {
        const auto it = decorModel_.find(in.def().prop);
        if (it == decorModel_.end() || it->second < 0 || std::size_t(it->second) >= gpu_.size()) continue;
        if (!decor_->standing(in, tileAt)) continue;
        const auto& m = in.def();
        if (f.shroudOn) {
            bool seen = false;
            for (int k = 0; k < m.w * m.h && !seen; ++k) {
                const int cx = in.x + k % m.w, cy = in.y + k / m.w;
                seen = (in.cells >> k & 1u) && w.inBounds(cx, cy) && (w.cell(cx, cy).shroud & 0xF) != 1;
            }
            if (!seen) continue;
        }
        const float x = in.centreX(), z = in.centreY();
        const float reach = 32.0f * float(std::max(m.w, m.h)) * in.scale() + 64.0f;
        float sx, sy;
        if (!f.camera->project(Vec3{x, 0, z}, sx, sy)) continue;
        if (sx < -reach - f.cullMarginX || sy < -reach || sx > f.camera->viewW() + reach + f.cullMarginX ||
            sy > f.camera->viewH() + reach)
            continue;
        const float gy = f.terrain->height(x, z);
        const float s = in.scale();
        Draw d;
        d.cullReach = reach;
        d.model = it->second;
        d.bodyM = translate(x, gy, z) * yawM(in.yawRad()) * scaleXYZ(s, s, s);
        d.turretM = d.bodyM;
        d.shadowM = translate(x, gy + 0.6f, z) * yawM(in.yawRad()) * scaleXYZ(s, s, s);
        d.plane[3] = gy;
        d.house[0] = 0.55f, d.house[1] = 0.52f, d.house[2] = 0.48f;  // (no house: a weathered neutral)
        d.dustBand = 0;
        chooseLevel(f, d, Vec3{x, gy, z}, objectKey(Kind::Prop, d.model, 0, in.y * 4096 + in.x));
        d.lod = false;
        draws_.push_back(d);
    }
}

void ModelRenderer::addCrates(const ModelFrame& f) {
    const game::World& w = *f.world;
    // The four crate art images' colours: teal, red, green, purple (the HOUSE parts: lid panel).
    static const float kTint[4][3] = {{0.20f, 0.66f, 0.70f}, {0.85f, 0.24f, 0.20f}, {0.50f, 0.68f, 0.26f}, {0.68f, 0.30f, 0.74f}};
    for (const auto& c : w.crates()) {
        if (!c.active || !crateHasModel(c.type, c.image) || !w.inBounds(c.x, c.y)) continue;
        if (f.shroudOn && (w.cell(c.x, c.y).shroud & 0xF) == 1) continue;
        const float x = float(c.x * 32 + 16), z = float(c.y * 32 + 16);
        float sx, sy;
        if (!f.camera->project(Vec3{x, 0, z}, sx, sy)) continue;
        const float margin = 200;
        if (sx < -margin - f.cullMarginX || sy < -margin || sx > f.camera->viewW() + margin + f.cullMarginX || sy > f.camera->viewH() + margin) continue;
        const float gy = f.terrain->height(x, z);
        const std::uint32_t h = std::uint32_t(c.x) * 73856093u ^ std::uint32_t(c.y) * 19349663u;
        const float yaw = (float(h % 1000) / 1000.0f - 0.5f) * 0.5f;  // +-14 degrees, the same every frame
        const float phase = float((h >> 10) % 628) / 100.0f;
        const float bob = 1.6f + 1.1f * std::sin(float(double(SDL_GetTicks()) * 0.001) * 2.2f + phase);  // px above the ground
        Draw d;
        d.cullReach = margin;
        d.model = crateModel_;
        d.bodyM = translate(x, gy + bob, z) * yawM(yaw);
        d.turretM = d.bodyM;
        d.shadowM = translate(x, gy + 0.6f, z) * yawM(yaw);
        d.plane[3] = gy;
        const float* t = kTint[std::clamp(int(c.image), 0, 3)];
        d.house[0] = t[0], d.house[1] = t[1], d.house[2] = t[2];
        d.dustBand = 0;
        d.lod = false;
        draws_.push_back(d);
    }
}

// Vehicle wrecks (render3d/wrecks.hpp): the pose of a hulk - the dying unit's as it was drawn (Smooth driving's /
// the Modern effects' eased facings, the hull's lean), or, for a unit that left the pool before it was seen, the
// simulation's facings on the ground where it died.
void ModelRenderer::poseWreck(const ModelFrame& f, const game::World& w, Wrecks::Hulk& h, const game::Unit* u) {
    h.posed = true;
    const int mi = unitModelFor(h.type, h.side);
    if (mi < 0 || mi >= int(models_.size()) || mi >= int(gpu_.size())) {
        h.life = 0;  // no model: no hulk (its sprite's death stays the effects')
        return;
    }
    const formats::Model3D& m = models_[std::size_t(mi)];
    Mat4 tilt;
    Vec3 at;
    // The turret's pose on the body (a crashing flyer's cargo keeps its turret on).
    float bodyF = float(h.facing), turretF = float(t_.bin.units[h.type].barrelArt >= 0 ? h.turretFacing : h.facing);
    if (u && u->type == h.type) drawnFacing(*u, h.type, bodyF, turretF);
    h.turretRel = translate(m.turretPivot[0], m.turretPivot[1], m.turretPivot[2]) * yawM(facingAngle(turretF - bodyF)) *
                  translate(-m.turretPivot[0], -m.turretPivot[1], -m.turretPivot[2]);
    if (h.crash) {
        // Aircraft crashes: the flyer (or the unit under a carryall) as it was drawn in the air - its place
        // (motion smoothing, the flight ground) and its pose (the wing beat stops where it was). A delivery's
        // cargo is no unit: it hangs where the simulation has its carrier.
        if (u && u->type == h.type && unitPlacement(*f.terrain, w, *u, h.type, float(game::fixToPixel(u->posZ) & 0xff), true, h.body, h.turretM, tilt, at)) {
            h.from = at;
            if (const UnitPose p = unitPose(*u, h.type, mi); p.anim >= 0 || p.bodyPose >= 0) {
                h.poseAnim = p.anim;
                h.poseTime = p.time;
                h.bodyPose = p.bodyPose;
            }
        } else {
            h.body = translate(h.from.x, h.from.y, h.from.z) * yawM(facingAngle(bodyF));
        }
        h.to.y = std::min(h.to.y, h.from.y);
    } else if (!u || !unitPlacement(*f.terrain, w, *u, h.type, 0, false, h.body, h.turretM, tilt, at)) {
        const float e = 8, gy = f.terrain->height(h.x, h.y);
        const Vec3 n = normalize(Vec3{f.terrain->height(h.x - e, h.y) - f.terrain->height(h.x + e, h.y), 2 * e,
                                      f.terrain->height(h.x, h.y - e) - f.terrain->height(h.x, h.y + e)});
        h.body = translate(h.x, gy, h.y) * tiltTo(n) * yawM(facingAngle(h.facing));
        const bool barrel = t_.bin.units[h.type].barrelArt >= 0;
        h.turretM = h.body * translate(m.turretPivot[0], m.turretPivot[1], m.turretPivot[2]) *
                    yawM(facingAngle((barrel ? h.turretFacing : h.facing) - h.facing)) *
                    translate(-m.turretPivot[0], -m.turretPivot[1], -m.turretPivot[2]);
    }
    const Vec4 pv = h.body * Vec4{m.turretPivot[0], m.turretPivot[1], m.turretPivot[2], 1.0f};
    h.pivot = Vec3{pv.x, pv.y, pv.z};
    h.pivotY = m.turretPivot[1];
    h.top = std::max(4.0f, gpu_[std::size_t(mi)].top);
    h.turret = !h.crash && gpu_[std::size_t(mi)].turret.count > 0;  // (a crash: no turret pop)
    const int house = render::sideColour(w, std::clamp(h.side, 0, int(w.sides().size()) - 1));
    const formats::Rgba c = colours_[std::size_t(std::clamp(house, 0, formats::kColourRows - 1))][8];
    h.house[0] = float(c & 0xFF) / 255.0f;
    h.house[1] = float((c >> 8) & 0xFF) / 255.0f;
    h.house[2] = float((c >> 16) & 0xFF) / 255.0f;
}

// Reuse the hulk material, embers, shadows and dissolve for each airborne piece.
// The world-space trajectory is shared with the smoke, ground contacts and Enhanced sprites.
void ModelRenderer::addDevastators(const ModelFrame& f) {
    namespace dv = render::devastator;
    for (const auto& b : fx_->detonations()) {
        const int mi = b.type >= 0 && b.type < int(unitModel_.size()) ? unitModel_[b.type] : -1;
        if (mi < 0 || mi >= int(gpu_.size())) continue;
        const auto& g = gpu_[mi];
        const auto c = colours_[std::clamp(b.colour, 0, formats::kColourRows - 1)][8];
        for (int i = 0; i < int(g.scrap.size()); ++i) {
            const auto& shape = g.scrap[i];
            const float fade = b.vanish[i];
            if (fade >= 1 || !shape.mesh.count) continue;
            const auto p = dv::pose(b, i, b.age);
            const auto& pivot = dv::kSections[i];
            const float gy = f.terrain->height(p.x, p.y);
            const float mid = (shape.high + shape.low) / 2;
            const float settle = render::fx::smooth01(0, 0.6f, b.age);
            const bool pinned = dv::attached(b, i);
            const float crush = pinned ? 0.67f : dv::launched(b, i) ?
                                0.32f + 0.37f * render::fx::hashf(b.seed, 103 + i) : 0.72f;
            const float scale = 1 - crush * settle;
            const float y = gy + p.z + (mid - (shape.low + (pinned ? 0.86f : 0.48f)) * settle) * scale;
            float sx, sy;
            if (!f.camera->project(Vec3{p.x, y, p.y}, sx, sy)) continue;
            const float margin = 360;
            if (sx < -margin - f.cullMarginX || sy < -margin ||
                sx > f.camera->viewW() + margin + f.cullMarginX || sy > f.camera->viewH() + margin) continue;
            Draw d;
            d.model = mi;
            d.parts = 1;
            d.piece = shape.mesh;
            d.cullReach = margin;
            const float pitch = 0.73f * std::sin(p.roll) + settle * (render::fx::hashf(b.seed, 124 + i) - 0.5f) * 0.48f;
            // The metal folds inward as it tears, revealing a different profile
            // on each piece. Ruined sections slump into the sand as they cool.
            Mat4 buckle = scaleY(scale);
            buckle.m[4] = settle * (render::fx::hashf(b.seed, 151 + i) - 0.5f) * 0.8f;
            buckle.m[8] = settle * (render::fx::hashf(b.seed, 115 + i) - 0.5f) * 0.67f;
            buckle.m[0] = 1 - settle * (0.18f + 0.34f * render::fx::hashf(b.seed, 94 + i));
            buckle.m[10] = 1 - settle * 0.2f;
            d.bodyM = translate(p.x, y - 2.8f * fade, p.y) * yawM(facingAngle(b.facing) + p.spin) *
                      pitchM(pitch) * rollM(p.roll) * buckle * translate(-pivot.x, -mid, -pivot.y);
            d.shadowM = translate(p.x, gy + 0.6f, p.y);
            d.plane[3] = gy;
            for (int channel = 0; channel < 3; ++channel) d.house[channel] = float((c >> (channel * 8)) & 255) / 255;
            d.wreck[0] = 0.12f + (0.42f + 0.27f * render::fx::hashf(b.seed, 135 + i)) *
                                        render::fx::smooth01(0.6f, 2.4f, b.age);
            d.wreck[1] = fade > 0 ? -fade : 0.81f * (1 - render::fx::smooth01(1, 7, b.age));
            if (fade > 0.35f) d.alpha = 0.999f;
            draws_.push_back(d);
        }
    }
}

void ModelRenderer::addWrecks(const ModelFrame& f) {
    const game::World& w = *f.world;
    for (Wrecks::Hulk& h : wrecks_->hulks()) {
        if (!h.used) continue;
        if (!h.posed) poseWreck(f, w, h, nullptr);  // (its unit is gone already)
        const int mi = unitModelFor(h.type, h.side);
        if (mi < 0 || mi >= int(gpu_.size()) || h.life <= 0) continue;
        if (f.shroudOn && w.inBounds(int(h.x) >> 5, int(h.y) >> 5) && (w.cell(int(h.x) >> 5, int(h.y) >> 5).shroud & 0xF) == 1) continue;
        const Wrecks::Pose p = Wrecks::pose(h);
        const Vec3 at = h.crash ? p.pos : Vec3{h.body.m[12], h.body.m[13], h.body.m[14]};
        float sx, sy;
        if (!f.camera->project(at, sx, sy)) continue;
        const float margin = 400;
        if (sx < -margin - f.cullMarginX || sy < -margin || sx > f.camera->viewW() + margin + f.cullMarginX || sy > f.camera->viewH() + margin) continue;
        const GpuModel& g = gpu_[std::size_t(mi)];
        if (h.crash) {
            // Aircraft crashes: falling out of control (spinning about the vertical, rolling / pitching about the
            // hull's middle), then lying askew on the ground where it came down. One draw: nothing comes off.
            if (p.dissolve >= 0.999f) continue;
            Draw d;
            d.whole = true;
            d.cullReach = margin;
            d.model = mi;
            d.turret = g.turret.count > 0;
            Mat4 rot = h.body;
            rot.m[12] = rot.m[13] = rot.m[14] = 0;
            Mat4 tilt;
            const float ground = f.terrain->height(at.x, at.z);
            if (!p.air) {
                const float e = 8;
                tilt = tiltTo(normalize(Vec3{f.terrain->height(at.x - e, at.z) - f.terrain->height(at.x + e, at.z), 2 * e,
                                             f.terrain->height(at.x, at.z - e) - f.terrain->height(at.x, at.z + e)}));
            }
            d.bodyM = translate(at.x, at.y + p.lift, at.z) * tilt * yawM(p.spin) * rot * translate(0, p.centre, 0) * rollM(p.roll) *
                      pitchM(p.pitch) * translate(0, -p.centre, 0);
            d.turretM = d.bodyM * h.turretRel;
            d.shadowM = translate(at.x, ground + 0.6f, at.z);
            d.plane[3] = ground;
            std::memcpy(d.house, h.house, sizeof d.house);
            d.wreck[0] = p.charK;
            d.wreck[1] = p.dissolve > 0 ? -p.dissolve : p.ember;
            if (h.poseAnim >= 0 || h.bodyPose >= 0) {
                d.palette = paletteFor(mi, h.poseAnim, h.poseTime);
                if (h.bodyPose >= 0 && std::size_t(h.bodyPose) < g.bodyPoses.size() && g.bodyPoses[std::size_t(h.bodyPose)].count)
                    d.bodyPose = h.bodyPose;
            }
            chooseLevel(f, d, at, 0);  // (whole: only the simplified version of older packs)
            if (p.dissolve > 0.35f) d.alpha = 0.999f;
            draws_.push_back(d);
            continue;
        }
        Draw d;
        d.cullReach = margin;
        d.model = mi;
        d.turret = g.turret.count > 0;
        d.parts = 1;
        d.bodyM = translate(0, p.lift, 0) * h.body * rollM(p.roll) * pitchM(p.pitch);
        d.turretM = d.bodyM;
        d.shadowM = translate(at.x, at.y + 0.6f, at.z);
        d.plane[3] = at.y;
        std::memcpy(d.house, h.house, sizeof d.house);
        d.wreck[0] = p.charK;
        d.wreck[1] = p.dissolve > 0 ? -p.dissolve : p.ember;
        chooseLevel(f, d, at, objectKey(Kind::Hulk, mi, h.side, int(h.x) * 4096 + (int(h.y) & 4095)));
        // (A hulk that is crumbling away casts no shadow any more: alpha just under 1 keeps it out of the casters
        // and of the opaque group; the shader discards what is gone.)
        if (p.dissolve > 0.35f) d.alpha = 0.999f;
        if (p.dissolve < 0.999f) draws_.push_back(d);
        if (!d.turret || p.turretDissolve >= 0.999f) continue;
        // The turret, blown off: about its pivot, tumbling.
        Draw t = d;
        t.parts = 2;
        t.alpha = p.turretDissolve > 0.35f ? 0.999f : 1.0f;
        t.wreck[1] = p.turretDissolve > 0 ? -p.turretDissolve : p.ember;
        const Vec3 pv = h.pivot;
        t.turretM = translate(pv.x + p.turretOff.x, pv.y + p.turretOff.y, pv.z + p.turretOff.z) *
                    axisAngleM(p.turretAxis, p.turretAngle) * yawM(p.turretSpin) * translate(-pv.x, -pv.y, -pv.z) * h.turretM;
        t.bodyM = t.turretM;  // (culling / sorting read the body matrix's place)
        draws_.push_back(t);
    }
}

bool ModelRenderer::shellOnly(const Draw& d) const {
    const GpuModel& g = gpu_[std::size_t(d.model)];
    return d.intact && (d.lod ? g.lodShellBody : g.shellBody).count > 0 && d.bodyPose < 0 && !abTest("whole");
}

// On the Enhanced sheets: whether the shader can do without `discard`. The chip then knows before shading which parts of the
// model lie behind others and skips them: with a detailed tank that is most of the work.
bool ModelRenderer::sheetSolid(const Draw& d) const {
    return sheet_ && gpu_[std::size_t(d.model)].uncut && d.alpha >= 1 && !d.ghost && !d.piece.count && d.build[1] == 0 && d.unfold[0] == 0 &&
           d.unfold[2] == 0 && d.wreck[0] == 0 && d.wreck[1] == 0 && d.walkRef == 0;
}

void ModelRenderer::sortDraws() {
    for (Draw& d : draws_) {
        if (d.alpha < 1) d.level = 0;  // (one sees through to the far side, which the simpler versions leave out)
        d.intact = meshShellPipe_ && !sheet_ && !d.whole && d.alpha >= 1 && !d.piece.count && d.parts == 3 && d.build[1] == 0 && d.unfold[0] == 0 &&
                   d.unfold[2] == 0 && d.wreck[0] == 0 && d.wreck[1] == 0;
        d.shell = shellOnly(d);
    }
    if (render::FrameProbe::get().on) {  // D2K_FRAME_LOG: how many objects are drawn as what (0 = the full model)
        static const char* const names[3][4] = {{"obj:scene0", "obj:scene1", "obj:scene2", "obj:scene3"},
                                                {"obj:shadow0", "obj:shadow1", "obj:shadow2", "obj:shadow3"},
                                                {"obj:depth0", "obj:depth1", "obj:depth2", "obj:depth3"}};
        std::uint64_t n[3][4] = {};
        for (const Draw& d : draws_)
            for (int k = 0; k < 3; ++k) ++n[k][std::clamp<int>(k == 0 ? d.level : k == 1 ? d.shadowLevel : d.depthLevel, 0, 3)];
        for (int k = 0; k < 3; ++k)
            for (int l = 0; l < 4; ++l) render::FrameProbe::get().add(names[k][l], n[k][l] * 1000000);
    }
    // (PBR as draw() picks it, without the shadow map, which is bound after prepare: a frame without one draws every
    // model through the plain pipelines, still grouped by model.)
    auto pbrMaps = [&](const Draw& d) {
        const GpuModel& g = gpu_[std::size_t(d.model)];
        return g.pbrTex && g.nrmTex && pbrPipe_ && pbrOpaquePipe_ && pbrShellPipe_;
    };
    std::stable_sort(draws_.begin(), draws_.end(), [&](const Draw& a, const Draw& b) {
        const int ga = drawGroup(a), gb = drawGroup(b);
        if (ga != gb) return ga < gb;
        if (ga != 0) return false;
        const bool pa = pbrMaps(a), pb = pbrMaps(b);
        if (pa != pb) return pa < pb;
        const bool ca = culled(a, a.level), cb = culled(b, b.level);
        if (ca != cb) return ca < cb;
        if (const bool sa = solid(a), sb = solid(b); sa != sb) return sa < sb;
        return a.model != b.model ? a.model < b.model : a.level < b.level;
    });
}

int ModelRenderer::draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) {
    {  // dynamic point lights (fragment uniform buffer 1 of model_fs)
        static PointLightsU none{};
        SDL_PushGPUFragmentUniformData(cmd, 1, f.lights ? f.lights : &none, sizeof(PointLightsU));
    }
    // (a pipeline that failed to create: nothing drawn - binding nullptr and drawing crashes SDL)
    if (draws_.empty() || pages_.empty() || pipelineFailed_ || !meshPipe_ || !shadowPipe_ || !projShadowPipe_ || !palette_) return 0;
    if (abTest("skip-scene")) return 0;
    GeometryCount geometry{"tri:scene", "vtx:scene"};
    int calls = 0;
    // Stereo (ModelFrame::viewCull): the frame's one list holds what either eye may see; this eye skips the draws whose
    // origin lies beyond its own view by more than the margin their collect cull used (the eyes differ horizontally only).
    viewSkip_.assign(draws_.size(), 0);
    if (f.viewCull && f.camera)
        for (std::size_t i = 0; i < draws_.size(); ++i) {
            const Draw& d = draws_[i];
            float sx = 0, sy = 0;
            if (f.camera->project(Vec3{d.bodyM.m[12], d.bodyM.m[13], d.bodyM.m[14]}, sx, sy))
                if (sx < -d.cullReach || sx > float(f.camera->viewW()) + d.cullReach) {
                    const auto& g = gpu_[std::size_t(d.model)];
                    viewSkip_[i] = !ModelBounds{g.radius, g.bottom, g.top}.intersects(f.viewProj * d.bodyM);
                }
        }
    auto skipped = [&](const Draw& d) { return viewSkip_[std::size_t(&d - draws_.data())] != 0; };
    ModelVU vu;
    std::memcpy(vu.viewProj, f.viewProj.m, sizeof vu.viewProj);
    ModelFU fu{};
    fu.sunDir[0] = f.sun.x;
    fu.sunDir[1] = f.sun.y;
    fu.sunDir[2] = f.sun.z;
    fu.light[0] = f.ambient;
    fu.light[1] = f.diffuse;
    fu.light[2] = 1.0f / (f.ambient + f.diffuse * f.sun.y);
    // The shader's shroud darkening samples f.shroud (alpha = darkness; a missing mask binds white_ = all dark). The
    // Enhanced sheets (sheet_: infantry / machinery atlases) have no mask: the 2D map draws its own shroud over them, so
    // only the CPU culling of f.shroudOn applies there (Enhanced vehicles were drawn black with the shroud on: owner
    // report 2026-12-18).
    const bool shroudShade = f.shroudOn && !sheet_;
    fu.light[3] = shroudShade ? 1.0f : 0.0f;  // (per draw below: 2 for flyers, Draw::air)
    fu.fogColor[0] = f.fogColor[0];
    fu.fogColor[1] = f.fogColor[1];
    fu.fogColor[2] = f.fogColor[2];
    fu.fogColor[3] = f.fogStart;
    fu.fog[0] = f.eye.x;
    fu.fog[1] = f.eye.y;
    fu.fog[2] = f.eye.z;
    fu.fog[3] = f.fogEnd;
    fu.map[0] = f.mapW;
    fu.map[1] = f.mapH;
    fu.map[2] = sheet_ ? 1.0f : 0.45f;  // the 2D composite sets the darkness
    std::memcpy(fu.lightVP, f.lightViewProj.m, sizeof fu.lightVP);
    std::memcpy(fu.shadow, f.shadow, sizeof fu.shadow);
    // With the sun shadow map the models cast real shadows (drawShadowDepth): no PS1 shadow
    // polygons / projected glTF shadows on top.
    const bool shadowMap = f.shadow[0] > 0.5f && f.shadowMap;
    // The page (vertex + index buffers) of the last bound model; bind() switches it when a model is in another.
    SDL_GPUBufferBinding vb{pages_.front().vb, 0}, ib{pages_.front().ib, 0};
    // Reimagined models with PBR maps go through model_pbr_fs (it needs the shadow map bound, which the 3D
    // renderer always does; without one they fall back to model_fs).
    auto pbr = [&](const GpuModel& g) {
        return g.pbrTex && g.nrmTex && f.shadowMap && pbrPipe_ && pbrOpaquePipe_ && (pbrShellPipe_ || sheet_);
    };
    auto clipTile = [&](const Draw& d, bool shadow) {
        const auto xy = sheet_->source(d.tile, shadow);
        const int size = sheet_->pitch * d.tileCells;
        const SDL_Rect clip{xy.x + 1, xy.y + 1, size - 2, size - 2};
        SDL_SetGPUScissor(pass, &clip);  // a clear texel between neighbours, also on unusual poses
    };
    const GpuModel* lastBoundModel = nullptr;
    int lastBoundLevel = 0;
    auto bind = [&](const GpuModel& g, int level = 0) {
        if (&g == lastBoundModel && level == lastBoundLevel) return;
        lastBoundModel = &g;
        lastBoundLevel = level;
        const GpuModel::Level* l = level ? &g.levels[std::size_t(level - 1)] : nullptr;
        if (level > g.firstSoldier && level <= g.firstSoldier + g.soldierLevels) l = nullptr;  // (the model's own textures)
        SDL_GPUTexture *tex = l ? l->tex : g.tex, *pbrTex = l ? l->pbrTex : g.pbrTex, *nrmTex = l ? l->nrmTex : g.nrmTex;
        if (g.vb && g.vb != vb.buffer) {
            vb.buffer = g.vb;
            ib.buffer = g.ib;
            SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        }
        // The screen-space ambient occlusion (render3d/ssao.*) in the slot after each shader's own textures
        // (model_fs 3, model_pbr_fs 5); a white stand-in, unread, without it.
        const SDL_GPUTextureSamplerBinding ao{f.ssao && f.ssaoSampler ? f.ssao : white_, f.ssao && f.ssaoSampler ? f.ssaoSampler : linear_};
        if (pbr(g)) {
            SDL_GPUTextureSamplerBinding sb[6] = {{tex ? tex : white_, g.point ? nearest_ : linear_},
                                                  {f.shroud ? f.shroud : white_, f.linearClamp ? f.linearClamp : linear_},
                                                  {f.shadowMap, f.shadowSampler},
                                                  {pbrTex ? pbrTex : white_, linear_},
                                                  {nrmTex ? nrmTex : white_, linear_},
                                                  ao};
            SDL_BindGPUFragmentSamplers(pass, 0, sb, 6);
        } else {
            SDL_GPUTextureSamplerBinding sb[4] = {{tex ? tex : white_, g.point ? nearest_ : linear_},
                                                  {f.shroud ? f.shroud : white_, f.linearClamp ? f.linearClamp : linear_},
                                                  {f.shadowMap, f.shadowSampler},
                                                  ao};
            SDL_BindGPUFragmentSamplers(pass, 0, sb, f.shadowMap ? 4 : 2);
        }
    };
    auto drawRange = [&](const Range& r, const Mat4& m, int palette, const float* unfold = nullptr, const float* drive = nullptr) {
        if (!r.count) return;
        std::memcpy(vu.model, m.m, sizeof vu.model);
        for (int k = 0; k < 3; ++k) vu.drive[k] = drive ? drive[k] : 0.0f;
        vu.skin[0] = float(palette);
        vu.skin[1] = unfold ? unfold[0] : 0.0f;  // drop-in unfold (model_vs)
        vu.skin[2] = unfold ? unfold[1] : 0.0f;
        vu.skin[3] = unfold ? unfold[2] : 0.0f;  // Assemble progress 1 + p (model_vs)
        SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
        SDL_DrawGPUIndexedPrimitives(pass, r.count, 1, r.first, 0, 0);
        ++calls;
        geometry.t += r.count / 3, geometry.v += r.verts;
    };
    // Vertex storage buffer 0 of every model vertex shader: the joint palette; fragment storage buffer 0 of
    // model_fs: the light grid (render3d/lights.hpp).
    auto bindPalette = [&] {
        SDL_BindGPUVertexStorageBuffers(pass, 0, &palette_, 1);
        bindLightGrid(pass, f.lightGrid, lightFallback_, dev_);
    };
    // Shadows first (darken the terrain, no depth write), then the meshes.
    SDL_BindGPUGraphicsPipeline(pass, shadowPipe_);
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    bindPalette();
    SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
    for (const Draw& d : draws_) {
        if (skipped(d)) continue;
        const GpuModel& g = gpu_[std::size_t(d.model)];
        if (!g.shadow.count || d.alpha < 1 || shadowMap) continue;
        bind(g);
        drawRange(g.shadow, d.shadowM, -1);
    }
    // glTF models: the body + turret flattened onto the ground plane along the sun.
    // An eye can see the shadow without seeing the body. The shared list
    // already covers both eyes, including their projected shadows.
    bool projBound = false;
    for (const Draw& d : draws_) {
        const GpuModel& g = gpu_[std::size_t(d.model)];
        if (!g.projectShadow || d.alpha < 1 || shadowMap) continue;
        if (!projBound) {
            SDL_BindGPUGraphicsPipeline(pass, projShadowPipe_);
            SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            bindPalette();
            SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
            projBound = true;
        }
        bind(g);
        ShadowVU su;
        std::memcpy(su.viewProj, f.viewProj.m, sizeof su.viewProj);
        su.sun[0] = f.sun.x;
        su.sun[1] = f.sun.y;
        su.sun[2] = f.sun.z;
        su.sun[3] = 0;
        if (sheet_) {
            clipTile(d, true);
            // The same posed joints project onto the right half of the sheet.
            // Ignore the 3D ground separation bias and centre the shadow on its tile.
            const float edge = sheet_->grid * sheet_->cellSpan;
            su.viewProj[5] = 0;
            su.viewProj[12] += 1 - sheet_->offsetX(d.tileCells) / edge;
            su.viewProj[13] += 2 * ((sheet_->pivot - .5f) / sheet_->grid + sheet_->offsetY(d.tileCells) / edge);
            su.sun[0] = -sheet_->castX;
            su.sun[1] = 1;
            su.sun[2] = -sheet_->groundZ(sheet_->castY);
        }
        std::memcpy(su.plane, d.plane, sizeof su.plane);
        auto one = [&](const Range& r, const Mat4& m, int palette, bool gear = false) {
            if (!r.count) return;
            for (int k = 0; k < 3; ++k) su.drive[k] = gear ? d.drive[k] : 0.0f;
            std::memcpy(su.model, m.m, sizeof su.model);
            su.skin[0] = float(palette);
            su.skin[1] = d.unfold[0];
            su.skin[2] = d.unfold[1];
            su.skin[3] = d.unfold[2];
            SDL_PushGPUVertexUniformData(cmd, 0, &su, sizeof su);
            SDL_DrawGPUIndexedPrimitives(pass, r.count, 1, r.first, 0, 0);
            ++calls;
        };
        const Mat4 sq = squashAbove(d.plane[3], d.buildK) * translate(0, d.riseSink, 0);  // (Rise: the part that stands)
        if (d.riseSink > 0) {  // Rise from rock: the flattened shadow fades in with the part out of the ground
            ModelFU fr = fu;
            fr.map[2] *= d.buildK * d.buildK;
            SDL_PushGPUFragmentUniformData(cmd, 0, &fr, sizeof fr);
        }
        // (Whole in 3D: the flat triangles of one shadow lie in one plane and fight for its depth, so leaving some out shows.)
        const int level = sheet_ ? d.shadowLevel : 0;
        if (d.parts & 1) one(castRange(g, bodyRange(g, d, false, level)), sq * d.bodyM, d.palette, true);
        if (d.turret && (d.parts & 2)) one(castRange(g, turretRange(g, d, false, level)), sq * d.turretM, -1);
        if (d.riseSink > 0) SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
    }
    SDL_BindGPUGraphicsPipeline(pass, meshPipe_);
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    bindPalette();
    const bool gradeOn = f.lights && f.lights->grade[0] > 0;  // docs/3d-mode.md "Realistic grade"
    auto drawMesh = [&](const Draw& d, float walkMode) {
        if (sheet_) clipTile(d, false);
        const GpuModel& g = gpu_[std::size_t(d.model)];
        fu.house[0] = d.house[0];
        fu.house[1] = d.house[1];
        fu.house[2] = d.house[2];
        if (gradeOn) {  // Realistic grade: the house colour stays an accent (the picture's grade takes a quarter away)
            const float hl = 0.299f * d.house[0] + 0.587f * d.house[1] + 0.114f * d.house[2];
            for (int k = 0; k < 3; ++k) fu.house[k] = std::clamp(hl + (d.house[k] - hl) * 1.35f, 0.0f, 1.0f);
        }
        fu.house[3] = d.flash;
        std::memcpy(fu.ps1amb, d.ps1Amb, sizeof fu.ps1amb);
        fu.sunDir[3] = d.alpha;
        fu.map[3] = d.emit;
        std::memcpy(fu.walk, d.walk, sizeof fu.walk);
        fu.walkMode[0] = walkMode;
        std::memcpy(fu.walkMode + 1, d.build, sizeof d.build);
        std::memcpy(fu.gplane, d.plane, sizeof fu.gplane);
        fu.light[3] = !shroudShade ? 0.0f : d.air ? 2.0f : 1.0f;
        fu.dust[0] = d.dustBand > 0 ? 1.0f / d.dustBand : 0.0f;
        fu.dust[1] = d.wreck[0] > 0 ? 0.25f : 1.0f;  // (a hulk: soot, hardly any sand yet)
        fu.dust[2] = d.wreck[0];  // vehicle wrecks: a hulk's char / embers (0, 0 = a live model)
        fu.dust[3] = d.wreck[1];
        bind(g, d.level);
        if (d.piece.count && d.build[2] < 0.f) {
            // Same mesh, camera and lighting. Store the depths below the
            // opening between the shaft bed and the lip, then restore the
            // regular depth projection for the part above it.
            if (auto below = factory::wellView(f.viewProj, f.eye.y, d.build[0])) {
                std::memcpy(vu.viewProj, below->m, sizeof vu.viewProj);
                SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
                drawRange(d.piece, d.bodyM, d.palette);
                std::memcpy(vu.viewProj, f.viewProj.m, sizeof vu.viewProj);
            }
            fu.walkMode[2] = -.01f;
            fu.walkMode[3] = 0;
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
        const bool houseOnTurret = g.houseOnTurret && d.turret, shell = d.shell && walkMode == 0;
        if (d.parts & 1) drawRange(bodyRange(g, d, shell, d.level), d.bodyM, d.palette, d.unfold, d.drive);
        if (d.ghost) return;  // (flyer motion's faint wing: the wing triangles only)
        if (!d.piece.count && (d.parts & (houseOnTurret ? 2 : 1)))
            drawRange(d.lod ? g.lodHouse : g.house, houseOnTurret ? d.turretM : d.bodyM, houseOnTurret ? -1 : d.palette, d.unfold,
                      houseOnTurret ? nullptr : d.drive);
        if (d.turret && (d.parts & 2)) drawRange(turretRange(g, d, shell, d.level), d.turretM, -1, d.unfold);
    };
    // Walkable cells (docs/3d-models.md "Walkable cells"; the original draws units over the building
    // sprite): a building with units on its walkable cells (walkRef > 0, walk[2] = its cell mask)
    // leaves out its parts above those cells here; every mesh writes its stencil reference (such
    // units: their building's, the rest 0), so the stencil ends up naming the front-most unit.
    // (Whole, not its visible sides: with those parts left out one looks into the building there.)
    bool walking = false;
    int ref = -1;
    auto stencilRef = [&](int r) {
        if (walkPipe_ && r != ref) SDL_SetGPUStencilReference(pass, Uint8(r));
        ref = r;
    };
    // Opaque first (without blending), then the blended ones: build-up holograms, translucent (stealth) last.
    // (draws_ is in group order, the opaque ones grouped by (PBR maps, model): sortDraws in prepare, once per frame.)
    if (meshOpaquePipe_) {
        SDL_BindGPUGraphicsPipeline(pass, meshOpaquePipe_);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        bindPalette();
    }
    // model_pbr_fs tuning: fragment uniform buffer 2 (only pushed when such a model is drawn).
    bool anyPbr = false, anyShell = false;
    for (const Draw& d : draws_) anyPbr |= pbr(gpu_[std::size_t(d.model)]), anyShell |= culled(d, d.level);
    if (anyPbr) SDL_PushGPUFragmentUniformData(cmd, 2, pbrK_, sizeof pbrK_);
    SDL_GPUGraphicsPipeline* bound = meshOpaquePipe_ ? meshOpaquePipe_ : nullptr;
    auto use = [&](SDL_GPUGraphicsPipeline* p) {
        if (!p || p == bound) return;
        SDL_BindGPUGraphicsPipeline(pass, p);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        bindPalette();
        bound = p;
        lastBoundModel = nullptr;
    };
    bool blendBound = !meshOpaquePipe_;
    // setSilhouettes: the own ground units (Draw::silhouette) wait until everything else is drawn (when the silhouette
    // pipeline exists), then their hidden parts are painted flat (silPipe_), then they are drawn as usual over that.
    const bool silPass = silPipe_ && std::any_of(draws_.begin(), draws_.end(), [](const Draw& d) { return d.silhouette; });
    auto meshes = [&](bool silhouettes) {
        for (const Draw& d : draws_) {
            if (skipped(d)) continue;
            if (d.shadowOnly) continue;
            if (silPass && d.silhouette != silhouettes) continue;
            const int group = drawGroup(d);
            if (group > 0 && !blendBound) {
                SDL_BindGPUGraphicsPipeline(pass, meshPipe_);
                SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
                SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                bindPalette();
                blendBound = true;
                bound = meshPipe_;
                lastBoundModel = nullptr;
            }
            const bool walkBuilding = d.walkRef > 0 && d.walk[2] > 0;
            if (anyPbr || anyShell || sheet_) {  // (Reimagined) switch between the plain and the PBR pipeline of the group
                // (A level has both sides of a flag or an awning as triangles of their own: without culling the wrong one shows.)
                const bool p = pbr(gpu_[std::size_t(d.model)]), shell = culled(d, d.level) && (d.level || !walkBuilding);
                SDL_GPUGraphicsPipeline* const solidPipe =
                    ((shell && !walkBuilding && solid(d)) || sheetSolid(d)) && !abTest("discard") ? (p ? pbrSolidPipe_ : meshSolidPipe_) : nullptr;
                use(group > 0 ? (p ? pbrPipe_ : meshPipe_) : solidPipe ? solidPipe : shell ? (p ? pbrShellPipe_ : meshShellPipe_) : (p ? pbrOpaquePipe_ : meshOpaquePipe_));
            }
            walking |= walkBuilding;
            stencilRef(d.walkRef > 0 && !walkBuilding ? d.walkRef : 0);
            drawMesh(d, walkBuilding ? 1.0f : 0.0f);
        }
    };
    meshes(false);
    if (silPass) {
        // The outline pass (silhouette_fs; owner 2026-12-18: a thin outline, not a flat shape): the model moved 12 px
        // towards the eye (a hull sunk a little into the relief or behind a low ledge: no rim there), house colour
        // brightened towards white so a dark colour still reads over a dark roof; outline ~1.5 px at 800 lines (grows
        // with the render height) 90 % opaque, a faint fill inside.
        const float outlinePx = std::clamp(1.5f * float(f.camera->viewH()) / 800.0f, 1.0f, 4.0f);
        SDL_BindGPUGraphicsPipeline(pass, silPipe_);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        bindPalette();
        lastBoundModel = nullptr;
        for (const Draw& d : draws_) {
            if (!d.silhouette || skipped(d) || d.shadowOnly) continue;
            const float px = d.bodyM.m[12], py = d.bodyM.m[13], pz = d.bodyM.m[14];
            const float ex = f.eye.x - px, ey = f.eye.y - py, ez = f.eye.z - pz, el = std::sqrt(ex * ex + ey * ey + ez * ez);
            const float k = el > 1e-3f ? 12.0f / el : 0.0f;
            const Mat4 lift = translate(ex * k, ey * k + 1.0f, ez * k);
            const GpuModel& g = gpu_[std::size_t(d.model)];
            ModelFU su = fu;
            for (int k = 0; k < 3; ++k) su.house[k] = 0.3f + 0.7f * d.house[k];
            su.house[3] = outlinePx;
            su.sunDir[3] = 0.12f;  // (front layers of body, turret and house parts overlap: ~15-20 % in all)
            su.map[3] = 0.9f;
            bind(g, d.level);
            SDL_PushGPUFragmentUniformData(cmd, 0, &su, sizeof su);
            if (d.parts & 1) drawRange(bodyRange(g, d, false, d.level), lift * d.bodyM, d.palette, d.unfold, d.drive);
            if (d.parts & 1) drawRange(d.lod ? g.lodHouse : g.house, lift * d.bodyM, d.palette, d.unfold, d.drive);
            if (d.turret && (d.parts & 2)) drawRange(turretRange(g, d, false, d.level), lift * d.turretM, -1, d.unfold);
        }
        // Back to the mesh pipelines for the units themselves (opaque first, as above; their groups are in order).
        SDL_GPUGraphicsPipeline* p = meshOpaquePipe_ ? meshOpaquePipe_ : meshPipe_;
        SDL_BindGPUGraphicsPipeline(pass, p);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        bindPalette();
        bound = p;
        lastBoundModel = nullptr;
        blendBound = !meshOpaquePipe_;
        meshes(true);
    }
    // Then those parts, depth-tested as usual, except over the pixels where one of the building's
    // own units is the front-most surface: the unit stays drawn over them, from any camera angle,
    // while the building's solid cells, other buildings and the terrain still hide it.
    static const bool walkDebug = std::getenv("D2K_WALK_DEBUG") != nullptr;  // leave the walkable parts out
    if (walking && walkPipe_ && !walkDebug) {
        SDL_BindGPUGraphicsPipeline(pass, walkPipe_);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        bindPalette();
        bound = walkPipe_;
        lastBoundModel = nullptr;
        for (const Draw& d : draws_) {
            if (skipped(d)) continue;
            if (d.walkRef <= 0 || d.walk[2] <= 0 || d.shadowOnly) continue;
            const bool p = pbr(gpu_[std::size_t(d.model)]) && pbrWalkPipe_;
            SDL_GPUGraphicsPipeline* const shellPipe = d.level ? (p ? pbrWalkShellPipe_ : walkShellPipe_) : nullptr;
            use(shellPipe ? shellPipe : p ? pbrWalkPipe_ : walkPipe_);
            stencilRef(d.walkRef);
            drawMesh(d, 2.0f);
        }
        stencilRef(0);
    }
    return calls;
}

// The meshes as casters of the sun shadow map (docs/3d-mode.md "Sun shadows"): depth only,
// opaque models only (stealthed ones cast nothing).
int ModelRenderer::drawShadowDepth(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) {
    if (draws_.empty() || pages_.empty() || !meshPipe_ || !dev_ || !palette_) return 0;
    if (abTest(f.depthBias ? "skip-shadow" : "skip-depth")) return 0;
    GeometryCount geometry{f.depthBias ? "tri:shadow" : "tri:depth", f.depthBias ? "vtx:shadow" : "vtx:depth"};
    if (!depthPipe_ || depthPipeFmt_ != f.shadowFormat) {
        for (SDL_GPUGraphicsPipeline** p : {&depthPipe_, &viewDepthPipe_, &depthShellPipe_, &viewDepthShellPipe_}) {
            if (*p) SDL_ReleaseGPUGraphicsPipeline(dev_, *p);
            *p = nullptr;
        }
        depthPipeFmt_ = f.shadowFormat;
        SDL_GPUShader* vs = createShader(dev_, ShaderId::ModelVs, 0, 1, 1);
        SDL_GPUShader* fs = createShader(dev_, ShaderId::DepthFs, 0, 0);
        if (vs && fs) {
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            const VertexLayout layout;
            pi.vertex_input_state = layout.state();
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.rasterizer_state.enable_depth_clip = gpuDepthClip();
            pi.rasterizer_state.enable_depth_bias = true;
            pi.rasterizer_state.depth_bias_constant_factor = 2.0f;
            pi.rasterizer_state.depth_bias_slope_factor = 2.5f;
            pi.depth_stencil_state.enable_depth_test = true;
            pi.depth_stencil_state.enable_depth_write = true;
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            pi.target_info.num_color_targets = 0;
            pi.target_info.depth_stencil_format = f.shadowFormat;
            pi.target_info.has_depth_stencil_target = true;
            depthPipe_ = createPipeline(dev_, pi, "models depthPipe");
            if (!depthPipe_) SDL_Log("3D models: shadow pipeline failed: %s", SDL_GetError());
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;  // (Draw::shell)
            depthShellPipe_ = createPipeline(dev_, pi, "models depthShellPipe");
            // The same without the bias, for a depth seen from the camera (ModelFrame::depthBias false).
            pi.rasterizer_state.enable_depth_bias = false;
            pi.rasterizer_state.depth_bias_constant_factor = 0;
            pi.rasterizer_state.depth_bias_slope_factor = 0;
            viewDepthShellPipe_ = createPipeline(dev_, pi, "models viewDepthShellPipe");
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            viewDepthPipe_ = createPipeline(dev_, pi, "models viewDepthPipe");
        }
        for (SDL_GPUShader* s2 : {vs, fs})
            if (s2) SDL_ReleaseGPUShader(dev_, s2);
    }
    SDL_GPUGraphicsPipeline* pipe = f.depthBias || !viewDepthPipe_ ? depthPipe_ : viewDepthPipe_;
    if (!pipe) return 0;
    SDL_GPUGraphicsPipeline* const shellPipe = pipe == viewDepthPipe_ ? viewDepthShellPipe_ : depthShellPipe_;
    SDL_GPUGraphicsPipeline* bound = nullptr;
    SDL_GPUBufferBinding vb{pages_.front().vb, 0}, ib{pages_.front().ib, 0};
    auto use = [&](SDL_GPUGraphicsPipeline* p) {
        if (p == bound) return;
        bound = p;
        SDL_BindGPUGraphicsPipeline(pass, p);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &palette_, 1);
    };
    use(pipe);
    auto usePage = [&](const GpuModel& g) {
        if (!g.vb || g.vb == vb.buffer) return;
        vb.buffer = g.vb;
        ib.buffer = g.ib;
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    };
    ModelVU vu;
    std::memcpy(vu.viewProj, f.lightViewProj.m, sizeof vu.viewProj);
    int calls = 0;
    auto drawRange = [&](const Range& r, const Mat4& m, int palette, const float* unfold = nullptr, const float* drive = nullptr) {
        if (!r.count) return;
        std::memcpy(vu.model, m.m, sizeof vu.model);
        for (int k = 0; k < 3; ++k) vu.drive[k] = drive ? drive[k] : 0.0f;
        vu.skin[0] = float(palette);
        vu.skin[1] = unfold ? unfold[0] : 0.0f;  // drop-in unfold (model_vs)
        vu.skin[2] = unfold ? unfold[1] : 0.0f;
        vu.skin[3] = unfold ? unfold[2] : 0.0f;  // Assemble progress 1 + p (model_vs)
        SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
        SDL_DrawGPUIndexedPrimitives(pass, r.count, 1, r.first, 0, 0);
        ++calls;
        geometry.t += r.count / 3, geometry.v += r.verts;
    };
    const bool cull = f.depthCull[0] <= f.depthCull[2];
    for (const Draw& d : draws_) {
        if (d.alpha < 1 || (d.shadowOnly && !f.depthBias)) continue;  // camera depth excludes shadow-only draws
        if (cull && (d.bodyM.m[12] < f.depthCull[0] || d.bodyM.m[12] > f.depthCull[2] || d.bodyM.m[14] < f.depthCull[1] ||
                     d.bodyM.m[14] > f.depthCull[3]))
            continue;
        const GpuModel& g = gpu_[std::size_t(d.model)];
        const int level = f.depthBias ? d.shadowLevel : d.depthLevel;
        use(culled(d, level) && shellPipe ? shellPipe : pipe);
        usePage(g);
        const Mat4 sq = squashAbove(d.plane[3], d.buildK) * translate(0, d.riseSink, 0), body = sq * d.bodyM, turret = sq * d.turretM;
        const bool houseOnTurret = g.houseOnTurret && d.turret;
        if (d.parts & 1) drawRange(bodyRange(g, d, d.shell, level), body, d.palette, d.unfold, d.drive);
        if (!d.piece.count && (d.parts & (houseOnTurret ? 2 : 1)))
            drawRange(d.lod ? g.lodHouse : g.house, houseOnTurret ? turret : body, houseOnTurret ? -1 : d.palette, d.unfold,
                      houseOnTurret ? nullptr : d.drive);
        if (d.turret && (d.parts & 2)) drawRange(turretRange(g, d, d.shell, level), turret, -1, d.unfold);
    }
    return calls;
}

}  // namespace d2k::render3d
