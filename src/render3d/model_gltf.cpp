#define CGLTF_IMPLEMENTATION
#include "render3d/model_gltf.hpp"

#include "render3d/model_anim.hpp"
#include "render3d/model_levels.hpp"

#include <SDL3/SDL.h>
#include <cgltf.h>

#include "../../third_party/stb/stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace d2k::render3d {

namespace {

constexpr float kTile = 32.0f;

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// glTF colours (baseColorFactor, COLOR_0) are linear; the renderer works in display (sRGB) values
// like the sprites and tiles.
float linearToSrgb(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f;
}

bool isUnderTurret(const cgltf_node* n) {
    for (; n; n = n->parent)
        if (n->name && iequals(n->name, "turret")) return true;
    return false;
}

// The embedded (or data-URI-free buffer view) PNG of a texture -> RGBA8.
bool decodePng(const cgltf_image* img, int& w, int& h, std::vector<std::uint32_t>& px) {
    if (!img || !img->buffer_view || !img->buffer_view->buffer || !img->buffer_view->buffer->data) return false;
    if (img->mime_type && std::strcmp(img->mime_type, "image/png") != 0) return false;
    const auto* bytes = static_cast<const std::uint8_t*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
    SDL_IOStream* io = SDL_IOFromConstMem(bytes, img->buffer_view->size);
    if (!io) return false;
    SDL_Surface* s = SDL_LoadPNG_IO(io, true);
    if (!s) return false;
    SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ABGR8888);  // bytes R, G, B, A
    SDL_DestroySurface(s);
    if (!c) return false;
    w = c->w;
    h = c->h;
    px.resize(std::size_t(c->w) * std::size_t(c->h));
    for (int y = 0; y < c->h; ++y)
        std::memcpy(&px[std::size_t(y) * std::size_t(c->w)], static_cast<const std::uint8_t*>(c->pixels) + y * c->pitch,
                    std::size_t(c->w) * 4);
    SDL_DestroySurface(c);
    return true;
}

bool decodeImage(const cgltf_image* img, formats::Model3D& m) { return decodePng(img, m.texW, m.texH, m.texture); }

// glTF emissive (emissiveTexture x emissiveFactor x KHR_materials_emissive_strength) of the textured
// material, folded into the base colour texture's alpha (docs/3d-models.md "Emission"): opaque texels
// keep alpha >= 128, an emissive one gets 255 - 127 x its emission (the brightest channel, capped at 1);
// model_fs decodes it when the draw's emission strength (FU map.w) is above 0. Cut-out texels (alpha
// < 128) are left alone. Returns whether any texel glows.
bool foldEmission(const cgltf_material& mat, formats::Model3D& m) {
    if (m.texture.empty() || !mat.emissive_texture.texture) return false;
    float k = std::max({mat.emissive_factor[0], mat.emissive_factor[1], mat.emissive_factor[2]});
    if (mat.has_emissive_strength) k *= mat.emissive_strength.emissive_strength;
    if (k <= 0.0f) return false;
    int ew = 0, eh = 0;
    std::vector<std::uint32_t> e;
    if (!decodePng(mat.emissive_texture.texture->image, ew, eh, e) || ew <= 0 || eh <= 0) return false;
    bool any = false;
    for (int y = 0; y < m.texH; ++y) {
        const int ey = std::min(eh - 1, int((std::int64_t(y) * eh) / m.texH));
        for (int x = 0; x < m.texW; ++x) {
            std::uint32_t& c = m.texture[std::size_t(y) * std::size_t(m.texW) + std::size_t(x)];
            const std::uint32_t a = c >> 24;
            if (a < 128) continue;
            const int ex = std::min(ew - 1, int((std::int64_t(x) * ew) / m.texW));
            const std::uint32_t q = e[std::size_t(ey) * std::size_t(ew) + std::size_t(ex)];
            const float v = std::min(1.0f, float(std::max({q & 0xFF, (q >> 8) & 0xFF, (q >> 16) & 0xFF})) / 255.0f * k);
            const std::uint32_t na = 255u - std::uint32_t(std::lround(v * 127.0f));
            if (na < 255u) any = true;
            c = (c & 0x00FFFFFFu) | (std::min(a, na) << 24);
        }
    }
    return any;
}

// The Reimagined models' PBR maps (docs/3d-models.md "Reimagined models"): only for a textured material
// with a normalTexture (no other pack has one, so they load exactly as before). Model3D::pbrTexture =
// R occlusion (from the metallicRoughness image when the occlusionTexture is that same image, else 1),
// G roughness x roughnessFactor, B metallic x metallicFactor, A the house-colour mask (that image's
// alpha: our convention, unused by glTF); normalTexture as stored.
void loadPbrMaps(const cgltf_material& mat, formats::Model3D& m) {
    if (!mat.normal_texture.texture || !mat.has_pbr_metallic_roughness) return;
    if (!decodePng(mat.normal_texture.texture->image, m.nrmW, m.nrmH, m.normalTexture) || m.nrmW <= 0) {
        m.normalTexture.clear();
        return;
    }
    const auto& pbr = mat.pbr_metallic_roughness;
    const float rf = std::clamp(pbr.roughness_factor, 0.0f, 1.0f), mf = std::clamp(pbr.metallic_factor, 0.0f, 1.0f);
    const cgltf_image* mrImg = pbr.metallic_roughness_texture.texture ? pbr.metallic_roughness_texture.texture->image : nullptr;
    const bool ao = mrImg && mat.occlusion_texture.texture && mat.occlusion_texture.texture->image == mrImg;
    if (mrImg && decodePng(mrImg, m.pbrW, m.pbrH, m.pbrTexture) && m.pbrW > 0) {
        for (std::uint32_t& p : m.pbrTexture) {
            const std::uint32_t r = ao ? (p & 0xFF) : 255u;
            const std::uint32_t g = std::uint32_t(std::lround(float((p >> 8) & 0xFF) * rf));
            const std::uint32_t b = std::uint32_t(std::lround(float((p >> 16) & 0xFF) * mf));
            p = r | (g << 8) | (b << 16) | (p & 0xFF000000u);
        }
        return;
    }
    m.pbrW = m.pbrH = 1;  // no map: the factors, full occlusion, no house mask
    m.pbrTexture.assign(1, 255u | (std::uint32_t(std::lround(rf * 255)) << 8) | (std::uint32_t(std::lround(mf * 255)) << 16));
}

// A node's local TRS (glTF defaults; a matrix is decomposed, no shear assumed).
void nodeTrs(const cgltf_node& n, float t[3], float r[4], float sc[3]) {
    t[0] = t[1] = t[2] = 0;
    r[0] = r[1] = r[2] = 0;
    r[3] = 1;
    sc[0] = sc[1] = sc[2] = 1;
    if (n.has_matrix) {
        mat4ToTrs(n.matrix, t, r, sc);
        return;
    }
    if (n.has_translation) std::memcpy(t, n.translation, 3 * sizeof(float));
    if (n.has_rotation) std::memcpy(r, n.rotation, 4 * sizeof(float));
    if (n.has_scale) std::memcpy(sc, n.scale, 3 * sizeof(float));
}

// Up to 4 (joint, weight) pairs -> bytes; weights normalised to sum 255 (the heaviest absorbs the
// rounding). Joints beyond 255 cannot be stored: the vertex stays rigid (all weights 0).
void packWeights(const unsigned j[4], const float w[4], formats::MeshVertex& v) {
    float sum = 0;
    for (int k = 0; k < 4; ++k) sum += std::max(0.0f, w[k]);
    std::memset(v.joint, 0, sizeof v.joint);
    std::memset(v.weight, 0, sizeof v.weight);
    if (sum <= 1e-8f) return;
    int total = 0, heavy = 0;
    for (int k = 0; k < 4; ++k) {
        if (j[k] > 255) {
            std::memset(v.weight, 0, sizeof v.weight);
            return;
        }
        v.joint[k] = std::uint8_t(j[k]);
        const int q = int(std::lround(std::max(0.0f, w[k]) / sum * 255.0f));
        v.weight[k] = std::uint8_t(std::clamp(q, 0, 255));
        total += v.weight[k];
        if (v.weight[k] > v.weight[heavy]) heavy = k;
    }
    v.weight[heavy] = std::uint8_t(std::clamp(int(v.weight[heavy]) + 255 - total, 0, 255));
}

void readFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
}

// Minimal JSON walking on cgltf's jsmn tokens (frame maps, pose specs).
struct Json {
    std::string text;
    std::vector<jsmntok_t> tok;
    bool parse(const std::string& path) {
        readFile(path, text);
        if (text.empty()) return false;
        jsmn_parser p;
        jsmn_init(&p);
        const int n = jsmn_parse(&p, text.data(), text.size(), nullptr, 0);
        if (n <= 0) return false;
        tok.resize(std::size_t(n));
        jsmn_init(&p);
        return jsmn_parse(&p, text.data(), text.size(), tok.data(), tok.size()) == n;
    }
    // Index of the token after the subtree at i.
    int skip(int i) const {
        int end = i + 1;
        for (int k = 0; k < tok[std::size_t(i)].size; ++k) end = skip(end);
        return end;
    }
    std::string str(int i) const {
        const auto& t = tok[std::size_t(i)];
        return text.substr(std::size_t(t.start), std::size_t(t.end - t.start));
    }
    float num(int i) const { return std::strtof(str(i).c_str(), nullptr); }
    bool is(int i, const char* s) const { return tok[std::size_t(i)].type == JSMN_STRING && str(i) == s; }
    // The value token of key `k` in the object at i, -1 none.
    int get(int obj, const char* k) const {
        if (obj < 0 || tok[std::size_t(obj)].type != JSMN_OBJECT) return -1;
        int c = obj + 1;
        for (int m = 0; m < tok[std::size_t(obj)].size; ++m) {
            if (is(c, k)) return c + 1;
            c = skip(c + 1);
        }
        return -1;
    }
};

// The files of tools/models beside KEY.glb (KEY.sides, KEY.lods) name the geometry they were made for: a model that was
// replaced without them would get holes or somebody else's surface, so then they do not count.
struct Geometry {
    std::uint64_t hash = 0xcbf29ce484222325ull;  // FNV-1a over 32-bit words: every primitive's positions, then its indices
    std::size_t triangles = 0;
    std::vector<std::pair<const cgltf_primitive*, std::size_t>> first;  // each primitive's first triangle

    explicit Geometry(const cgltf_data& data) {
        auto mix = [&](const std::vector<std::uint32_t>& words) {
            for (const std::uint32_t w : words) hash = (hash ^ w) * 0x100000001b3ull;
        };
        std::vector<std::uint32_t> words;
        for (cgltf_size m = 0; m < data.meshes_count; ++m)
            for (cgltf_size p = 0; p < data.meshes[m].primitives_count; ++p) {
                const cgltf_primitive& prim = data.meshes[m].primitives[p];
                const cgltf_accessor* pos = nullptr;
                for (cgltf_size a = 0; a < prim.attributes_count; ++a)
                    if (prim.attributes[a].type == cgltf_attribute_type_position) pos = prim.attributes[a].data;
                if (prim.type != cgltf_primitive_type_triangles || !pos) continue;
                first.emplace_back(&prim, triangles);
                triangles += (prim.indices ? prim.indices->count : pos->count) / 3;
                std::vector<float> xyz(pos->count * 3);
                cgltf_accessor_unpack_floats(pos, xyz.data(), xyz.size());
                words.resize(xyz.size());
                std::memcpy(words.data(), xyz.data(), xyz.size() * sizeof(float));
                mix(words);
                if (!prim.indices) continue;
                words.resize(prim.indices->count);
                cgltf_accessor_unpack_indices(prim.indices, words.data(), sizeof(std::uint32_t), words.size());
                mix(words);
            }
    }
};

// Reads KEY<ext>; empty = there is none, or it is not for this model.
std::string readBeside(const std::string& model, const char* ext, const char* magic, const cgltf_data& data, std::optional<Geometry>& geo) {
    std::string bytes;
    if (!model.ends_with(".glb")) return bytes;
    readFile(model.substr(0, model.size() - 4) + ext, bytes);
    if (bytes.empty()) return bytes;
    if (!geo) geo.emplace(data);
    std::uint64_t made = 0;
    if (bytes.size() >= 56) std::memcpy(&made, &bytes[16], 8);  // (then 32 bytes for the tool alone)
    if (bytes.compare(0, 8, magic) == 0 && made == geo->hash) return bytes;
    SDL_Log("3D models: the %s file of %s is not for this model: not used", ext, model.c_str());
    return {};
}

// KEY.sides (tools/models/visible_sides.py, docs/3d-models.md "Visible sides"): "D2KSIDE1", u32 triangles, u32 0, u64 geometry, 32
// bytes, then which sides of each triangle can ever be seen: a byte per triangle of every primitive in the file's order.
struct SidesFile {
    std::string bytes;
    std::vector<std::pair<const cgltf_primitive*, std::size_t>> at;  // each primitive's first byte

    SidesFile(const std::string& model, const cgltf_data& data, std::optional<Geometry>& geo) {
        bytes = readBeside(model, ".sides", "D2KSIDE1", data, geo);
        std::uint32_t count = 0;
        if (bytes.size() >= 56) std::memcpy(&count, &bytes[8], 4);
        if (bytes.empty() || count != geo->triangles || bytes.size() != 56 + geo->triangles) return;
        for (const auto& [prim, first] : geo->first) at.emplace_back(prim, 56 + first);
    }
    const char* of(const cgltf_primitive& prim) const {
        for (const auto& [q, first] : at)
            if (q == &prim) return &bytes[first];
        return nullptr;
    }
};

// A JPEG of a .lods file -> RGBA8 (R in the lowest byte).
struct Sheet {
    int w = 0, h = 0;
    std::vector<std::uint32_t> px;
    bool decode(const char* data, std::size_t size) {
        int n = 0;
        stbi_uc* p = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(data), int(size), &w, &h, &n, 4);
        if (!p) return false;
        px.resize(std::size_t(w) * std::size_t(h));
        std::memcpy(px.data(), p, px.size() * 4);
        stbi_image_free(p);
        return true;
    }
    std::uint32_t at(int x, int y, int ofW, int ofH) const {  // of a picture that may be larger
        return px[std::size_t(y * h / ofH) * std::size_t(w) + std::size_t(x * w / ofW)];
    }
};

// KEY.lods (tools/models/model_levels.py, docs/3d-models.md "Levels of detail"). Corner::from is still the number of a vertex of
// the file here (node after node, primitive after primitive). false = damaged: none of it counts.
bool readLevels(const std::string& bytes, const TexCaps& caps, std::vector<formats::Model3D::Level>& out) {
    std::size_t at = 56;
    const auto take = [&](std::size_t n) -> const char* {
        if (n > bytes.size() - at) return nullptr;
        const char* p = &bytes[at];
        at += n;
        return p;
    };
    const auto align = [&] { at = std::min(bytes.size(), (at + 3) / 4 * 4); };
    std::uint32_t count = 0;
    std::memcpy(&count, &bytes[8], 4);
    if (count > 16) return false;
    for (std::uint32_t l = 0; l < count; ++l) {
        struct Head {
            float size;
            std::uint32_t corners, body, turret;
            std::uint16_t w, h;
            std::uint32_t pictures;
        } head;
        struct Corner {
            std::uint32_t from;
            std::int8_t nrm[3];
            std::uint8_t plain, a[4], house, metal, zero[2];
        };
        static_assert(sizeof(Head) == 24 && sizeof(Corner) == 16);
        const char* p = take(sizeof head);
        if (!p) return false;
        std::memcpy(&head, p, sizeof head);
        if (!(head.size > 0) || head.corners > (1u << 24) || head.body > (1u << 24) || head.turret > (1u << 24) || !head.w || !head.h || head.pictures > 8)
            return false;
        formats::Model3D::Level& level = out.emplace_back();
        level.size = head.size;
        if (!(p = take(std::size_t(head.corners) * sizeof(Corner)))) return false;
        level.corners.resize(head.corners);
        for (std::uint32_t c = 0; c < head.corners; ++c) {
            Corner q;
            std::memcpy(&q, p + c * sizeof q, sizeof q);
            auto& to = level.corners[c];
            to.from = q.from;
            for (int k = 0; k < 3; ++k) to.nrm[k] = float(q.nrm[k]) / 127.0f;
            to.textured = !q.plain;
            if (q.plain) {
                for (int k = 0; k < 3; ++k) to.rgb[k] = float(q.a[k]) / 255.0f;
                to.gloss = std::clamp(1.0f - float(q.a[3]) / 255.0f, 0.02f, 1.0f);
                to.metal = float(q.metal) / 255.0f;
            } else {
                std::uint16_t uv[2];
                std::memcpy(uv, q.a, 4);
                for (int k = 0; k < 2; ++k) to.uv[k] = float(uv[k]) / 65535.0f;
                to.gloss = -1;  // (the full corner's own: models without maps)
            }
            to.house = float(q.house) / 255.0f;
        }
        const std::size_t wide = head.corners > 65535 ? 4 : 2, indices = (std::size_t(head.body) + head.turret) * 3;
        if (!(p = take(indices * wide))) return false;
        align();
        for (std::size_t i = 0; i < indices; ++i) {
            std::uint32_t v = 0;
            std::memcpy(&v, p + i * wide, wide);
            if (v >= head.corners) return false;
            (i < std::size_t(head.body) * 3 ? level.body : level.turret).push_back(v);
        }
        Sheet colour, lamps, orm, house, relief;
        for (std::uint32_t k = 0; k < head.pictures; ++k) {
            std::uint32_t kind = 0, size = 0;
            if (!(p = take(8))) return false;
            std::memcpy(&kind, p, 4), std::memcpy(&size, p + 4, 4);
            if (!(p = take(size))) return false;
            align();
            Sheet* to = kind == 0 ? &colour : kind == 1 ? &lamps : kind == 2 ? &orm : kind == 3 ? &house : kind == 4 ? &relief : nullptr;
            if (to && (!to->decode(p, size) || to->w > head.w * (kind == 4 ? 2 : 1) || to->h > head.h)) return false;
        }
        if (!relief.px.empty()) {
            // Its two directions lie side by side (JPEG keeps grey far better than colour). What is as small as JPEG's own noise
            // goes: on a flat mirror it would show.
            const int w = relief.w / 2;
            if (!w) return false;
            std::vector<std::uint32_t> px(std::size_t(w) * std::size_t(relief.h));
            for (int y = 0; y < relief.h; ++y)
                for (int x = 0; x < w; ++x) {
                    const std::uint32_t* const row = &relief.px[std::size_t(y) * std::size_t(relief.w)];
                    const float a = float(row[x] & 0xFF) - 127.5f, b = float(row[x + w] & 0xFF) - 127.5f;
                    float t = std::clamp((std::hypot(a, b) - 2.0f) / 3.0f, 0.0f, 1.0f);
                    t *= t * (3 - 2 * t);
                    const auto byte = [&](float v) { return std::uint32_t(std::lround(v * t + 127.5f)); };
                    px[std::size_t(y) * std::size_t(w) + std::size_t(x)] = byte(a) | byte(b) << 8 | 0xFF800000u;
                }
            relief.px = std::move(px), relief.w = w;
        }
        if (colour.w != head.w || colour.h != head.h) return false;
        if (!lamps.px.empty() && (lamps.w != colour.w || lamps.h != colour.h)) return false;
        for (std::size_t i = 0; i < lamps.px.size(); ++i)  // (as foldEmission)
            colour.px[i] = (colour.px[i] & 0x00FFFFFFu) | ((255u - (lamps.px[i] & 0xFF) * 127u / 255u) << 24);
        level.colorTex = prepareTexture(colour.px, colour.w, colour.h, TexKind::Color, 0, caps);
        if (orm.px.empty() || relief.px.empty()) continue;
        const Sheet& large = house.px.empty() ? orm : house;  // (occlusion, roughness and metal are half as fine as the paint)
        std::vector<std::uint32_t> data(large.px.size());
        for (int y = 0; y < large.h; ++y)
            for (int x = 0; x < large.w; ++x)
                data[std::size_t(y) * std::size_t(large.w) + std::size_t(x)] =
                    (orm.at(x, y, large.w, large.h) & 0x00FFFFFFu) | (house.px.empty() ? 0u : (house.px[std::size_t(y) * std::size_t(large.w) + std::size_t(x)] & 0xFF) << 24);
        level.pbrTex = prepareTexture(data, large.w, large.h, TexKind::Data, 0, caps);
        level.nrmTex = prepareTexture(relief.px, relief.w, relief.h, TexKind::Normal, 0, caps);
    }
    return true;
}

}  // namespace

bool loadGltfModel(const std::string& path, const GltfAdjust& adj, formats::Model3D& out, std::string& err) {
    out = formats::Model3D{};
    cgltf_options opt{};
#if defined(__ANDROID__)
    // Use SDL for both the model file and any external buffers so APK assets can be read.
    opt.file.read = [](const cgltf_memory_options*, const cgltf_file_options*, const char* filename,
                       cgltf_size* size, void** dest) {
        size_t len = 0;
        void* bytes = SDL_LoadFile(filename, &len);
        if (!bytes) return cgltf_result_file_not_found;
        if (*size > len) {
            SDL_free(bytes);
            return cgltf_result_io_error;
        }
        *size = len;
        *dest = bytes;
        return cgltf_result_success;
    };
    opt.file.release = [](const cgltf_memory_options*, const cgltf_file_options*, void* data) { SDL_free(data); };
#endif
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opt, path.c_str(), &data) != cgltf_result_success) {
        err = "cannot parse " + path;
        return false;
    }
    if (cgltf_load_buffers(&opt, data, path.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        err = "cannot load the buffers of " + path;
        return false;
    }
    // Art packs may come from anywhere: accessor / buffer ranges, index bounds, attribute counts and node cycles are
    // checked once here, before anything below reads them.
    if (cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        err = "invalid glTF data in " + path;
        return false;
    }
    const cgltf_material* texMat = nullptr;
    for (cgltf_size i = 0; i < data->materials_count && !texMat && !adj.geometryOnly; ++i) {
        const auto& pbr = data->materials[i].pbr_metallic_roughness;
        if (data->materials[i].has_pbr_metallic_roughness && pbr.base_color_texture.texture &&
            decodeImage(pbr.base_color_texture.texture->image, out))
            texMat = &data->materials[i];
    }
    if (texMat) out.emissiveInAlpha = foldEmission(*texMat, out);
    if (texMat) loadPbrMaps(*texMat, out);
    std::optional<Geometry> geometry;
    const SidesFile sides(path, *data, geometry);
    // The levels: read first, their corners found while the full model's are made (firstVertex: the numbers of a primitive's).
    std::vector<std::uint32_t> cornerOf;
    std::size_t firstVertex = 0;
    if (adj.levels)
        if (const std::string lods = readBeside(path, ".lods", "D2KLODS1", *data, geometry); !lods.empty() && !readLevels(lods, adj.texCaps, out.levels)) {
            SDL_Log("3D models: the .lods file of %s is damaged: not used", path.c_str());
            out.levels.clear();
        }
    // While the simpler versions are drawn the model's own textures wait half as sharp (ModelRenderer::sharpen).
    TexCaps caps = adj.texCaps;
    if (!out.levels.empty() && caps.detail < kNearFull * out.levels[0].size) caps.detail *= 0.5f;
    const float yaw = adj.yawDeg * 3.14159265f / 180.0f, cy = std::cos(yaw), sy = std::sin(yaw);
    auto place = [&](const float p[3], float o[3], bool dir) {
        const float x = p[0] * adj.scale, z = p[2] * adj.scale;
        o[0] = (x * cy - z * sy) * (dir ? 1 : kTile);
        o[2] = (x * sy + z * cy) * (dir ? 1 : kTile);
        o[1] = dir ? p[1] : (p[1] * adj.scale + adj.y) * kTile;
    };
    // Anchor points: nodes named fx_* (any case), then the models.ini entries (same name replaces).
    auto addAnchor = [&](const std::string& name, const float p[3], float size, bool onTurret, const float* world = nullptr,
                         int node = -1) {
        formats::Model3D::AnchorPoint a;
        a.name = name;
        place(p, a.pos, false);
        a.size = size;
        a.onTurret = onTurret;
        a.node = node;
        if (world) {  // the node's local +Y (its world matrix's second column), turned as the model (yaw; unit)
            const float d[3] = {world[4], world[5], world[6]};
            const float x = d[0] * cy - d[2] * sy, z = d[0] * sy + d[2] * cy;
            const float len = std::sqrt(x * x + d[1] * d[1] + z * z);
            if (len > 1e-6f) a.dir[0] = x / len, a.dir[1] = d[1] / len, a.dir[2] = z / len;
        }
        for (auto& o : out.anchors)
            if (o.name == name) {
                o = a;
                return;
            }
        out.anchors.push_back(a);
    };
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (!node->name || std::strlen(node->name) < 3 || !iequals(std::string_view(node->name, 3), "fx_")) continue;
        float world[16];
        cgltf_node_transform_world(node, world);
        const float p[3] = {world[12], world[13], world[14]};
        const float size = std::sqrt(world[0] * world[0] + world[1] * world[1] + world[2] * world[2]);
        std::string name(node->name);
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        addAnchor(name, p, size > 1e-4f ? size : 1.0f, isUnderTurret(node), world, int(ni));
    }
    // Gem glints (docs/3d-mode.md "Building life": the eye twinkle): every node named eye* also gives an anchor
    // fx_glint_<name> at its origin (the gem's centre), beside any fx_glint* nodes of the file.
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (!node->name || std::strlen(node->name) < 3 || !iequals(std::string_view(node->name, 3), "eye")) continue;
        float world[16];
        cgltf_node_transform_world(node, world);
        const float p[3] = {world[12], world[13], world[14]};
        std::string name = std::string("fx_glint_") + node->name;
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        addAnchor(name, p, 1.0f, isUnderTurret(node), world, int(ni));
    }
    // Horn lamps (docs/3d-mode.md "Building life"): every node named horn_light* gives an anchor fx_hornglow_<name> at
    // its origin (the lamp), where its glow swells now and then.
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (!node->name || std::strlen(node->name) < 10 || !iequals(std::string_view(node->name, 10), "horn_light")) continue;
        float world[16];
        cgltf_node_transform_world(node, world);
        const float p[3] = {world[12], world[13], world[14]};
        std::string name = std::string("fx_hornglow_") + node->name;
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        addAnchor(name, p, 1.0f, isUnderTurret(node), world, int(ni));
    }
    for (const auto& a : adj.anchors) addAnchor(a.name, a.pos, a.size, a.onTurret);
    std::sort(out.anchors.begin(), out.anchors.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    // Skeleton (docs/3d-models.md "Animation"): every node (palette index = node index), the
    // place matrix (glTF tiles -> model px, as `place` above), the animations.
    auto& sk = out.skeleton;
    const bool rig = data->nodes_count > 0 && data->nodes_count <= 255;
    if (rig) {
        sk.nodes.resize(data->nodes_count);
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
            const cgltf_node& n = data->nodes[ni];
            auto& o = sk.nodes[ni];
            o.parent = n.parent ? int(n.parent - data->nodes) : -1;
            if (n.name) o.name = n.name;
            nodeTrs(n, o.t, o.r, o.s);
        }
        const float sc = adj.scale * kTile;
        float* m = sk.place;
        std::fill(m, m + 16, 0.0f);
        m[0] = cy * sc, m[2] = sy * sc;  // x' = (x cy - z sy) s, z' = (x sy + z cy) s
        m[8] = -sy * sc, m[10] = cy * sc;
        m[5] = sc;
        m[13] = adj.y * kTile;
        m[15] = 1;
        for (cgltf_size ai = 0; ai < data->animations_count; ++ai) {
            const cgltf_animation& a = data->animations[ai];
            formats::Model3D::Skeleton::Animation an;
            an.name = a.name ? a.name : ("anim" + std::to_string(ai));
            for (cgltf_size ci = 0; ci < a.channels_count; ++ci) {
                const cgltf_animation_channel& c = a.channels[ci];
                if (!c.target_node || !c.sampler || !c.sampler->input || !c.sampler->output) continue;
                formats::Model3D::Skeleton::Channel ch;
                ch.node = int(c.target_node - data->nodes);
                if (c.target_path == cgltf_animation_path_type_translation) ch.path = 0;
                else if (c.target_path == cgltf_animation_path_type_rotation) ch.path = 1;
                else if (c.target_path == cgltf_animation_path_type_scale) ch.path = 2;
                else continue;  // morph weights: not supported
                ch.step = c.sampler->interpolation == cgltf_interpolation_type_step;
                const bool cubic = c.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
                const int nc = ch.path == 1 ? 4 : 3;
                const cgltf_size keys = c.sampler->input->count;
                ch.times.resize(keys);
                ch.values.resize(keys * std::size_t(nc));
                for (cgltf_size k = 0; k < keys; ++k) {
                    cgltf_accessor_read_float(c.sampler->input, k, &ch.times[k], 1);
                    // cubic spline: (in-tangent, value, out-tangent) per key; the values only (linear)
                    cgltf_accessor_read_float(c.sampler->output, cubic ? k * 3 + 1 : k, &ch.values[k * std::size_t(nc)],
                                              cgltf_size(nc));
                }
                if (keys) an.duration = std::max(an.duration, ch.times.back());
                an.channels.push_back(std::move(ch));
            }
            sk.animations.push_back(std::move(an));
        }
    }
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (!node->mesh) continue;
        float world[16], normalM[16];
        cgltf_node_transform_world(node, world);
        std::memcpy(normalM, world, sizeof world);  // uniform scales only: the upper 3x3 is fine
        // Skinned (glTF: the mesh node's own transform is ignored): per joint, its rest world
        // matrix x inverse bind matrix; the vertices are stored in that bind pose.
        const cgltf_skin* skin = rig ? node->skin : nullptr;
        std::vector<float> jointBind;  // 16 per skin joint
        if (skin) {
            jointBind.resize(skin->joints_count * 16);
            for (cgltf_size j = 0; j < skin->joints_count; ++j) {
                float jw[16], ibm[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                cgltf_node_transform_world(skin->joints[j], jw);
                if (skin->inverse_bind_matrices && j < skin->inverse_bind_matrices->count) cgltf_accessor_read_float(skin->inverse_bind_matrices, j, ibm, 16);
                mat4Mul(jw, ibm, &jointBind[j * 16]);
            }
            sk.skinned = true;
            // The palette (render3d/model_anim.cpp) assumes the file's rest pose is the bind pose:
            // then every joint's rest world x inverse bind matrix is the same (the mesh's bind matrix).
            float worst = 0;
            for (cgltf_size j = 1; j < skin->joints_count; ++j)
                for (int e = 0; e < 16; ++e) worst = std::max(worst, std::abs(jointBind[j * 16 + unsigned(e)] - jointBind[unsigned(e)]));
            if (worst > 1e-3f)
                SDL_Log("3D models: %s: skin rest pose differs from its bind pose (%.4f); poses may be off", path.c_str(),
                        double(worst));
        }
        const bool turret = isUnderTurret(node);
        formats::MeshPart& part = turret ? out.turret : out.body;
        if (turret && node->name && iequals(node->name, "turret")) {
            const float p[3] = {world[12], world[13], world[14]};
            place(p, out.turretPivot, false);
        }
        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node->mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv = nullptr, *col = nullptr, *house = nullptr,
                                 *joints = nullptr, *weights = nullptr;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_joints && at.index == 0) joints = at.data;
                else if (at.type == cgltf_attribute_type_weights && at.index == 0) weights = at.data;
                else if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0) col = at.data;
                else if (at.name && iequals(at.name, "_HOUSE")) house = at.data;
            }
            if (!pos) continue;
            float factor[4] = {1, 1, 1, 1};
            const bool textured = (prim.material == texMat && texMat && uv) || (adj.geometryOnly && uv && prim.material &&
                                     prim.material->pbr_metallic_roughness.base_color_texture.texture);
            float gloss = 0.02f, metal = 0, matHouse = 0, lit = 1;
            if (const cgltf_material* m = prim.material) {
                if (m->has_pbr_metallic_roughness) {
                    std::memcpy(factor, m->pbr_metallic_roughness.base_color_factor, sizeof factor);
                    // > 0 also selects the glTF lighting in model_fs (fill light)
                    gloss = std::clamp(1.0f - m->pbr_metallic_roughness.roughness_factor, 0.02f, 1.0f);
                    metal = std::clamp(m->pbr_metallic_roughness.metallic_factor, 0.0f, 1.0f);
                }
                // A material named HOUSE* is house-coloured (tools/models convention).
                if (m->name && std::string_view(m->name).substr(0, 5) == "HOUSE") matHouse = 1;
                // Emissive: drawn unshaded in the base colour. Real light sources (a material named
                // GLOW / LIGHT / LAMP / FLASH, any case, e.g. "fx_lamp") keep glowing at night (lit 0);
                // other emissive parts (flat-shaded skin, cloth on the infantry) follow the time of
                // day's light (lit 0.35: model_fs tints them like the billboards).
                if (std::max({m->emissive_factor[0], m->emissive_factor[1], m->emissive_factor[2]}) > 0.05f) {
                    std::string n = m->name ? m->name : "";
                    for (char& ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                    const bool glows = n.find("GLOW") != std::string::npos || n.find("LIGHT") != std::string::npos ||
                                       n.find("LAMP") != std::string::npos || n.find("FLASH") != std::string::npos;
                    lit = glows ? 0.0f : 0.35f;
                }
            }
            const cgltf_size n = prim.indices ? prim.indices->count : pos->count;
            const std::size_t first = part.tris.size();
            if (!out.levels.empty()) cornerOf.resize(firstVertex + pos->count, ~0u);
            for (cgltf_size k = 0; k < n; ++k) {
                const cgltf_size vi = prim.indices ? cgltf_accessor_read_index(prim.indices, k) : k;
                if (vi >= pos->count) continue;  // (cgltf_validate refuses these; never read past the vertices)
                formats::MeshVertex v;
                float p[3] = {}, w[3];
                cgltf_accessor_read_float(pos, vi, p, 3);
                const float* xf = world;  // this vertex's rest transform
                float skinM[16];
                if (skin && joints && weights) {
                    unsigned jj[4] = {};
                    float ww[4] = {};
                    cgltf_accessor_read_uint(joints, vi, jj, 4);
                    cgltf_accessor_read_float(weights, vi, ww, 4);
                    std::fill(skinM, skinM + 16, 0.0f);
                    unsigned node4[4] = {};
                    for (int k = 0; k < 4; ++k) {
                        if (jj[k] >= skin->joints_count) ww[k] = 0;
                        if (ww[k] <= 0) continue;
                        for (int e = 0; e < 16; ++e) skinM[e] += ww[k] * jointBind[jj[k] * 16 + unsigned(e)];
                        node4[k] = unsigned(skin->joints[jj[k]] - data->nodes);
                    }
                    const float wsum = ww[0] + ww[1] + ww[2] + ww[3];
                    if (wsum > 1e-6f) {
                        for (float& e : skinM) e /= wsum;
                        xf = skinM;
                        packWeights(node4, ww, v);
                    }
                } else if (rig) {
                    const unsigned self[4] = {unsigned(ni), 0, 0, 0};
                    const float one[4] = {1, 0, 0, 0};
                    packWeights(self, one, v);
                }
                for (int r = 0; r < 3; ++r) w[r] = xf[r] * p[0] + xf[4 + r] * p[1] + xf[8 + r] * p[2] + xf[12 + r];
                place(w, v.pos, false);
                if (nrm) {
                    float q[3] = {}, d[3];
                    cgltf_accessor_read_float(nrm, vi, q, 3);
                    const float* nm = xf == world ? normalM : xf;
                    for (int r = 0; r < 3; ++r) d[r] = nm[r] * q[0] + nm[4 + r] * q[1] + nm[8 + r] * q[2];
                    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                    if (l > 1e-8f)
                        for (float& c : d) c /= l;
                    place(d, v.nrm, true);
                }
                if (uv) cgltf_accessor_read_float(uv, vi, v.uv, 2);
                float c[4] = {1, 1, 1, 1};
                if (col && cgltf_num_components(col->type) <= 4) cgltf_accessor_read_float(col, vi, c, 4);
                for (int r = 0; r < 3; ++r) v.rgba[r] = linearToSrgb(c[r] * factor[r]);
                v.rgba[3] = c[3] * factor[3];
                v.house = matHouse;
                if (house) cgltf_accessor_read_float(house, vi, &v.house, 1);
                v.gloss = gloss;
                v.metal = metal;
                v.lit = lit;
                v.textured = textured ? 1.0f : 0.0f;
                if (!cornerOf.empty()) cornerOf[firstVertex + vi] = std::uint32_t(part.tris.size()) | (turret ? formats::Model3D::Level::kTurret : 0u);
                part.tris.push_back(v);
            }
            firstVertex += pos->count;
            if (const char* marks = sides.of(prim))
                for (std::size_t t = 0; t < n / 3; ++t) part.sides.push_back(std::uint8_t(marks[t] & 3));
            if (!nrm)  // flat normals
                for (std::size_t t = first; t + 2 < part.tris.size(); t += 3) {
                    float* a = part.tris[t].pos;
                    float* b = part.tris[t + 1].pos;
                    float* c = part.tris[t + 2].pos;
                    const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
                    float nn[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                    const float l = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                    if (l > 1e-8f)
                        for (float& x : nn) x /= l;
                    for (int j = 0; j < 3; ++j) std::memcpy(part.tris[t + std::size_t(j)].nrm, nn, sizeof nn);
                }
        }
    }
    cgltf_free(data);
    if (out.empty()) {
        err = "no triangles in " + path;
        return false;
    }
    const auto findCorners = [&] {
        for (auto& level : out.levels)
            for (auto& c : level.corners) {
                if (c.from >= cornerOf.size() || cornerOf[c.from] == ~0u) return false;  // (not a corner of any triangle)
                c.from = cornerOf[c.from];
                const float n[3] = {c.nrm[0], c.nrm[1], c.nrm[2]};
                place(n, c.nrm, true);
            }
        return true;
    };
    if (!findCorners()) {
        SDL_Log("3D models: the .lods file of %s is damaged: not used", path.c_str());
        out.levels.clear();
    }
    out.anchor = formats::Model3D::Anchor::Centre;
    if (adj.prepareTextures && !out.texture.empty() && out.texW > 0 && out.texH > 0) {
        // The base colour map's average texels per world px over the textured triangles (which levels the
        // closest zoom can reach).
        double worldArea = 0, uvArea = 0;
        for (const formats::MeshPart* part : {&out.body, &out.turret, &out.house})
            for (std::size_t t = 0; t + 2 < part->tris.size(); t += 3) {
                const formats::MeshVertex &a = part->tris[t], &b = part->tris[t + 1], &c = part->tris[t + 2];
                if (a.textured < 0.5f) continue;
                const double e1[3] = {b.pos[0] - a.pos[0], b.pos[1] - a.pos[1], b.pos[2] - a.pos[2]};
                const double e2[3] = {c.pos[0] - a.pos[0], c.pos[1] - a.pos[1], c.pos[2] - a.pos[2]};
                const double cx = e1[1] * e2[2] - e1[2] * e2[1], cy = e1[2] * e2[0] - e1[0] * e2[2], cz = e1[0] * e2[1] - e1[1] * e2[0];
                worldArea += 0.5 * std::sqrt(cx * cx + cy * cy + cz * cz);
                uvArea += 0.5 * std::abs(double(b.uv[0] - a.uv[0]) * double(c.uv[1] - a.uv[1]) -
                                         double(b.uv[1] - a.uv[1]) * double(c.uv[0] - a.uv[0]));
            }
        const float density = worldArea > 1e-6 && uvArea > 1e-9 ? float(std::sqrt(uvArea * out.texW * out.texH / worldArea)) : 0.0f;
        out.colorTex = render3d::prepareTexture(out.texture, out.texW, out.texH, TexKind::Color, density, caps);
        std::vector<std::uint32_t>().swap(out.texture);
        if (!out.pbrTexture.empty() && !out.normalTexture.empty()) {
            out.pbr = true;
            const float k = out.texW > 0 ? density / float(out.texW) : 0.0f;
            out.pbrTex = render3d::prepareTexture(out.pbrTexture, out.pbrW, out.pbrH, TexKind::Data, k * float(out.pbrW), caps);
            out.nrmTex = render3d::prepareTexture(out.normalTexture, out.nrmW, out.nrmH, TexKind::Normal, k * float(out.nrmW), caps);
            std::vector<std::uint32_t>().swap(out.pbrTexture);
            std::vector<std::uint32_t>().swap(out.normalTexture);
        }
    }
    return true;
}

bool loadGltfNodeNames(const std::string& path, std::vector<std::string>& names) {
    names.clear();
    cgltf_options opt{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opt, path.c_str(), &data) != cgltf_result_success) return false;
    for (cgltf_size i = 0; i < data->nodes_count; ++i) names.emplace_back(data->nodes[i].name ? data->nodes[i].name : "");
    cgltf_free(data);
    return true;
}

bool loadGltfNodeTrs(const std::string& path, const std::vector<std::string>& names, std::vector<float>& trs,
                     std::string& err) {
    trs.clear();
    cgltf_options opt{};
    cgltf_data* data = nullptr;
    // Node transforms are in the JSON: no buffers needed.
    if (cgltf_parse_file(&opt, path.c_str(), &data) != cgltf_result_success) {
        err = "cannot parse " + path;
        return false;
    }
    bool same = data->nodes_count == names.size();
    for (cgltf_size i = 0; same && i < data->nodes_count; ++i)
        same = names[i] == (data->nodes[i].name ? data->nodes[i].name : "");
    if (!same) {
        cgltf_free(data);
        err = path + ": its nodes differ from the model's";
        return false;
    }
    trs.resize(data->nodes_count * 10);
    for (cgltf_size i = 0; i < data->nodes_count; ++i) nodeTrs(data->nodes[i], &trs[i * 10], &trs[i * 10 + 3], &trs[i * 10 + 7]);
    cgltf_free(data);
    return true;
}

bool loadFrameMap(const std::string& path, FrameMap& out, std::string& err) {
    out = FrameMap{};
    Json j;
    if (!j.parse(path) || j.tok.empty() || j.tok[0].type != JSMN_OBJECT) {
        err = "cannot read " + path;
        return false;
    }
    if (const int d = j.get(0, "dirs"); d >= 0) out.dirs = std::max(1, int(j.num(d)));
    if (const int a = j.get(0, "anchor_px"); a >= 0 && j.tok[std::size_t(a)].type == JSMN_ARRAY &&
        j.tok[std::size_t(a)].size == 2) {
        out.anchorX = j.num(a + 1);
        out.anchorY = j.num(a + 2);
    }
    const int fr = j.get(0, "frames");
    if (fr < 0 || j.tok[std::size_t(fr)].type != JSMN_OBJECT) {
        err = path + ": no \"frames\"";
        return false;
    }
    int c = fr + 1;
    for (int m = 0; m < j.tok[std::size_t(fr)].size; ++m) {
        const int key = std::atoi(j.str(c).c_str());
        const int v = c + 1;
        c = j.skip(v);
        if (key < 0 || key > 4096 || j.tok[std::size_t(v)].type != JSMN_OBJECT) continue;
        FrameMapEntry e;
        if (const int a = j.get(v, "anim"); a >= 0) e.anim = j.str(a);
        if (const int f = j.get(v, "frame"); f >= 0) e.frame = j.num(f);
        if (const int y = j.get(v, "yaw"); y >= 0) e.yaw = j.num(y);
        if (const int sc = j.get(v, "scale"); sc >= 0) e.scale = j.num(sc);
        if (const int al = j.get(v, "alpha"); al >= 0) e.alpha = j.num(al);
        if (const int sh = j.get(v, "shift"); sh >= 0 && j.tok[std::size_t(sh)].type == JSMN_ARRAY && j.tok[std::size_t(sh)].size >= 2) {
            e.shiftE = j.num(sh + 1);
            e.shiftN = j.num(sh + 2);
        }
        if (e.anim.empty()) continue;
        if (out.frames.size() <= std::size_t(key)) out.frames.resize(std::size_t(key) + 1);
        out.frames[std::size_t(key)] = std::move(e);
    }
    return !out.frames.empty();
}

bool loadPoseSpec(const std::string& path, const std::string& key, std::vector<int>& animFrames, std::vector<int>& levels,
                  std::vector<int>& rows) {
    Json j;
    if (!j.parse(path) || j.tok.empty() || j.tok[0].type != JSMN_OBJECT) return false;
    if (const int k = j.get(0, "key"); k >= 0 && j.str(k) != key) return false;
    auto ints = [&](const char* name, std::vector<int>& v) {
        v.clear();
        const int a = j.get(0, name);
        if (a < 0 || j.tok[std::size_t(a)].type != JSMN_ARRAY) return;
        for (int m = 0; m < j.tok[std::size_t(a)].size; ++m) v.push_back(int(j.num(a + 1 + m)));
    };
    ints("anim_frames", animFrames);
    ints("levels", levels);
    ints("rows", rows);
    return true;
}

}  // namespace d2k::render3d
