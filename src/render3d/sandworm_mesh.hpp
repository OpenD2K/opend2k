#pragma once
// The continuous hide, lip and throat, built in world space for the lit animal pass.
// The ring profile doubles back inside the head. All of it casts a real shadow.
#include "render3d/sandworm.hpp"

namespace d2k::render3d::sandworm {

constexpr int kSkin = 512;
std::vector<std::uint8_t> makeHide();  // one tiling, opaque RGBA8 albedo multiplier

struct Vertex {
    Vec3 p, n, rgb;
    float u = 0, v = 0, gloss = 0.1f;
    bool textured = false;
};

struct Mesh {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;

    void clear() { v.clear(); idx.clear(); }
    void breach(const Pose& pose, Vec3 root, int level);  // 0 = near, 1 = as it mostly is, 2 = from far away
    void rupture(const Strike& strike, float age, Vec3 root);
    void wreckage(const Strike& strike, float age, Vec3 root, Vec3 paint, bool infantry);
};

}  // namespace d2k::render3d::sandworm
