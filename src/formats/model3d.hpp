#pragma once
// A small, renderer-neutral 3D model: what the 3D mode's model renderer (render3d/models.*) draws
// in place of a unit / building billboard. Filled by the PS1 disc loader (formats/ps1_models.*)
// or the glTF art-pack loader (render3d/model_gltf.*). docs/3d-models.md.
//
// Units: world pixels (one map tile = 32), axes as the 3D mode's world: +x east, +y up, +z south.
// Unit models: origin = the unit's position on the ground; front towards -z (north) = facing 0.
// Building models: see Anchor.

#include "render3d/model_texture.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace d2k::formats {

struct MeshVertex {
    float pos[3] = {};
    float nrm[3] = {0, 1, 0};
    float uv[2] = {};
    float rgba[4] = {1, 1, 1, 1};
    // House colour: 0 none, 0..1 = tint the texel's luminance with the house colour by this much
    // (art-pack masks), 2 = solid house colour (the PS1 house markers).
    float house = 0;
    float lit = 1;       // 1 = shade with the normal; 0 = the colour is pre-lit (PS1 buildings)
    float textured = 1;  // 0 = vertex colour only (untextured polygons)
    float oneSided = 0;  // 1 = drawn only from its front (counter-clockwise) side (PS1 back curtains)
    // Sun highlight (glTF material: gloss = 1 - roughness, metal = metallic); 0 = matte (PS1).
    float gloss = 0, metal = 0;
    // Skinning (glTF skins and animated / posed nodes, docs/3d-models.md "Animation"): up to four
    // palette entries (= Model3D::skeleton node indices) and their weights (0..255, summing to 255).
    // All weights 0 = rigid (not affected by a pose): PS1 models, static glTF models.
    std::uint8_t joint[4] = {};
    std::uint8_t weight[4] = {};
};

struct MeshPart {
    std::vector<MeshVertex> tris;  // triangle list
    // Positions only (x, y, z per corner), once the full vertices are on the GPU (slim()): what picking,
    // roofs and decks read afterwards (render3d/models.cpp; docs/memory.md).
    std::vector<float> slimPos;
    // Per triangle, if the pack says so (docs/3d-models.md "Visible sides"): 1 = its front can be seen, 2 = its back.
    std::vector<std::uint8_t> sides;
    bool empty() const { return tris.empty() && slimPos.empty(); }
    std::size_t corners() const { return tris.empty() ? slimPos.size() / 3 : tris.size(); }
    const float* pos(std::size_t i) const { return tris.empty() ? &slimPos[i * 3] : tris[i].pos; }
    // Keep only the positions (drops the 80-byte vertices).
    void slim() {
        if (tris.empty()) return;
        std::vector<float> p(tris.size() * 3);
        for (std::size_t i = 0; i < tris.size(); ++i) std::copy(tris[i].pos, tris[i].pos + 3, &p[i * 3]);
        slimPos.swap(p);
        std::vector<MeshVertex>().swap(tris);
        std::vector<std::uint8_t>().swap(sides);
    }
    void release() {
        std::vector<MeshVertex>().swap(tris);
        std::vector<float>().swap(slimPos);
        std::vector<std::uint8_t>().swap(sides);
    }
};

struct Model3D {
    enum class Anchor : std::uint8_t {
        Centre,           // units; buildings: the centre of the footprint (occupied cells), on the ground
        ArtTopLeft,       // buildings: the top-left corner of the template's art box (tileX, tileY)
        ArtBottomLeft,    // buildings: the bottom-left corner of the art box (tileX, tileY + art rows); z <= 0
    };
    std::string name;
    Anchor anchor = Anchor::Centre;
    // One RGBA8 texture (R in the lowest byte); empty = untextured (vertex colours only).
    int texW = 0, texH = 0;
    std::vector<std::uint32_t> texture;
    bool pointSample = false;  // nearest-neighbour texels (the PS1 look)
    // The texture's alpha also carries glTF emission (render3d/model_gltf.cpp foldEmission): opaque
    // texels 128..255, 255 - 127 x emission; drawn glowing by model_fs (docs/3d-models.md "Emission").
    bool emissiveInAlpha = false;
    // PBR maps of the Reimagined models (docs/3d-models.md "Reimagined models"; glTF normalTexture present):
    // pbrTexture = R occlusion, G roughness, B metallic, A house-colour mask (RGBA8, R lowest byte);
    // normalTexture = tangent-space normals (glTF convention: green = towards decreasing glTF v, as Blender
    // bakes them); model_pbr_fs builds the tangent frame from screen derivatives. Both empty = model_fs.
    int pbrW = 0, pbrH = 0, nrmW = 0, nrmH = 0;
    std::vector<std::uint32_t> pbrTexture, normalTexture;
    // GPU-ready versions (glTF packs, render3d/model_texture.hpp: mip chains, block-compressed where the
    // device can sample it; docs/memory.md): when set, the raw vectors above are empty. The renderer
    // frees them once they are on the GPU.
    render3d::PreparedTexture colorTex, pbrTex, nrmTex;
    bool pbr = false;  // has PBR maps (stays set after the textures were freed)
    bool hasPbrMaps() const { return pbr || (!pbrTexture.empty() && !normalTexture.empty()); }
    MeshPart body;             // fixed to the object, turned by its facing
    MeshPart turret;           // turned by the turret facing about turretPivot (empty = none)
    MeshPart shadow;           // flat polygons at ground level, drawn as a darkening of the ground
    MeshPart house;            // house-colour marker polygons (also turned with the body)
    float turretPivot[3] = {};
    bool houseOnTurret = false;  // the house marker turns with the turret (PS1 combat tank)
    // PS1 disc models (re/notes/ps1-house-colour.md): the model is lit as DUNE.EXE lights it - the owner's house
    // colour is the GTE ambient (back colour), per colour index - and its six marker blocks' own colours (index
    // 0..6 -> marker block min(index, 5); the drawn colour of each block, 0..1). ps1 = false for glTF models.
    bool ps1 = false;
    float ps1Marker[6][3] = {};
    // Named anchor points (docs/3d-models.md "Anchors": glTF nodes / models.ini entries named
    // fx_*, e.g. fx_flue_0 = a chimney top, fx_muzzle_0 = a barrel tip), in model space like the
    // vertices; onTurret = turns with the turret part (about turretPivot). size = the node's scale.
    struct AnchorPoint {
        std::string name;
        float pos[3] = {};
        float size = 1;
        bool onTurret = false;
        // A node's own axis (glTF nodes only; 0 = not known, models.ini entries): the node's local +Y through
        // its world transform, in model space (unit) - the direction an effect leaves along (fx_snort, fx_roar,
        // fx_beam: docs/3d-mode.md "Building life"). node = its glTF node (= skeleton index), -1 none.
        float dir[3] = {};
        int node = -1;
    };
    std::vector<AnchorPoint> anchors;  // sorted by name
    // Animation (glTF; docs/3d-models.md "Animation"): the node hierarchy with its rest transforms,
    // the glTF animations over it, and `place` = glTF space (tiles, the glb's axes) -> model space
    // (px, after models.ini scale / yaw / y and the footprint fit). The body / house vertices carry
    // joint indices into `nodes` and are stored in the rest (bind) pose; a pose's palette entry of
    // node n is place * world_n(pose) * inverse(place * world_n(rest)) (render3d/model_anim.*).
    struct Skeleton {
        struct Node {
            int parent = -1;
            std::string name;  // the glTF node's name (wheel_* / sprocket_* / idler_* spin with Smooth driving)
            float t[3] = {}, r[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};  // rest TRS (glTF: rotation x y z w)
        };
        struct Channel {
            int node = -1;
            std::uint8_t path = 0;  // 0 translation, 1 rotation, 2 scale
            bool step = false;      // STEP interpolation (else LINEAR)
            std::vector<float> times, values;  // values: 3 or 4 floats per key
        };
        struct Animation {
            std::string name;
            float duration = 0;  // s
            std::vector<Channel> channels;
        };
        std::vector<Node> nodes;
        std::vector<Animation> animations;
        float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // column-major
        bool skinned = false;  // has skinned vertices (else only rigid node parts)
        bool empty() const { return nodes.empty(); }
        int find(const std::string& animName) const {
            for (std::size_t i = 0; i < animations.size(); ++i)
                if (animations[i].name == animName) return int(i);
            return -1;
        }
    };
    Skeleton skeleton;
    // Body geometry per pose (pose variants whose meshes differ, e.g. the harvester's unload poses
    // variants/HARVESTER_unloadNN.glb): bodyPoses[k] replaces `body` in pose k (empty = none).
    std::vector<MeshPart> bodyPoses;
    // Simpler versions for smaller sizes on the screen (KEY.lods beside KEY.glb, tools/models/model_levels.py; docs/3d-models.md
    // "Levels of detail"), the finest first. A corner is a corner of the full model - its place, joints and running gear - with a
    // surface of its own.
    struct Level {
        struct Corner {
            std::uint32_t from = 0;  // an index into body.tris, or with kTurret into turret.tris
            float nrm[3] = {0, 1, 0};
            float uv[2] = {};        // on the level's own sheet (textured)
            float rgb[3] = {1, 1, 1};
            float house = 0, gloss = 0, metal = 0;
            bool textured = true;
        };
        static constexpr std::uint32_t kTurret = 0x80000000u;
        float size = 0;  // up to so many real pixels per world pixel
        std::vector<Corner> corners;
        std::vector<std::uint32_t> body, turret;  // triangles (indices into corners), seen from the front only
        render3d::PreparedTexture colorTex, pbrTex, nrmTex;
    };
    std::vector<Level> levels;
    std::vector<std::vector<Level>> poseLevels;  // the same for bodyPoses (from: their corners)
    // The simplified version of packs without .lods files (Reimagined pack: KEY_lod1.glb next to KEY.glb, same nodes, UVs and
    // textures), drawn when the object is small on screen. Empty = none.
    MeshPart lodBody, lodTurret, lodHouse;
    bool empty() const { return body.empty() && turret.empty(); }
};

}  // namespace d2k::formats
