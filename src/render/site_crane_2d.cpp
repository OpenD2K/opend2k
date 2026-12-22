// Orthographic view of the same machinery as 3D. Runs with the
// Enhanced renderer alone, including software SDL without SDL_GPU.
#include "render/map_renderer.hpp"

#include "formats/model3d.hpp"
#include "render/site_crane.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace d2k::render {

void MapRenderer::drawSiteRig(const Camera& cam, float p, bool ground) {
    const auto& l = buildup_;
    const float x = .5f * (l.fx0 + l.fx1), y = .5f * (l.fy0 + l.fy1), k = cam.zoom;
    const float cx = x * k - std::round(cam.x * k), cy = y * k - std::round(cam.y * k);
    constexpr float up = site::kProjection;
    const float roof = std::clamp((y - l.top) / up, 12.f, 144.f);
    const float cut = l.top + (1 - site::panel(5.f / 12, l.reveal)) * l.panelHeight;
    const auto frame = site::spritePose({l.fx1 - l.fx0, l.fy1 - l.fy0, roof}, p, cut - y);
    static const auto kit = site::makeCrane();
    struct Face {
        float depth = 0;
        SDL_Vertex v[3]{};
    };
    static thread_local std::vector<Face> faces;
    faces.clear();
    for (int j = 0; j < frame.count; ++j) {
        const auto& a = frame.items[j];
        const bool floor = a.piece == site::Piece::Rail || a.piece == site::Piece::Sill ||
                           a.piece == site::Piece::Mat;
        if (ground != floor) continue;
        const auto& triangles = kit.bodyPoses[std::size_t(a.piece)].tris;
        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
            const auto& v = triangles[i];
            const float nx = v.nrm[0] / a.sx, ny = v.nrm[1] / a.sy, nz = v.nrm[2] / a.sz;
            if (ny + up * nz <= 0) continue;
            const float light = std::max(0.f, (-.5f * nx + .79f * ny + .34f * nz) / std::sqrt(nx*nx + ny*ny + nz*nz));
            const float q = v.lit > 0 ? .57f + light * .59f : 1.f;
            const auto col = [&](int b) {
                const float paint = float((l.house >> (b * 8)) & 255) / 255.f;
                return std::min(1.f, q * std::lerp(v.rgba[b], paint, v.house));
            };
            const SDL_FColor tint{col(0), col(1), col(2), fadeAlpha_};
            auto& face = faces.emplace_back();
            for (int n = 0; n < 3; ++n) {
                const float* t = triangles[i + n].pos;
                const float u = a.x + a.sx * t[0], h = a.y + a.sy * t[1], z = a.z + a.sz * t[2];
                face.v[n] = {{cx + u * k, cy + (z - h * up) * k}, tint, {0, 0}};
                // Stack the shallow floor plates by height. Sorting their
                // two long top triangles by centre Z cuts them diagonally.
                face.depth += ground ? h : h + up * z;
            }
        }
    }
    if (faces.empty()) return;
    std::sort(faces.begin(), faces.end(), [](const auto& a, const auto& b) { return a.depth < b.depth; });
    collapseV_.clear();
    collapseV_.reserve(3 * faces.size());
    for (const auto& face : faces) collapseV_.insert(collapseV_.end(), face.v, face.v + 3);
    SDL_BlendMode old = SDL_BLENDMODE_BLEND;
    SDL_GetRenderDrawBlendMode(r_, &old);
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, collapseV_.data(), int(collapseV_.size()), nullptr, 0);
    SDL_SetRenderDrawBlendMode(r_, old);
    collapseV_.clear();
}

}  // namespace d2k::render
