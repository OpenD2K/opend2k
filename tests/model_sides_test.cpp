// The files beside a model: which sides can be seen (KEY.sides, tools/models/visible_sides.py; docs/3d-models.md "Visible sides") and
// its levels of detail (KEY.lods, tools/models/model_levels.py; "Levels of detail"), as the loader reads them, what is drawn of them and
// which level is chosen. Standalone: writes its own small files.
#include "render3d/model_gltf.hpp"
#include "render3d/model_levels.hpp"
#include "render3d/visible_sides.hpp"

#include <SDL3/SDL_stdinc.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using namespace d2k;
static int errors = 0;
#define CHECK(q)                                                                                                                   \
    do {                                                                                                                           \
        if (!(q)) {                                                                                                                \
            std::fprintf(stderr, "model_sides:%d: %s\n", __LINE__, #q);                                                            \
            ++errors;                                                                                                              \
        }                                                                                                                          \
    } while (false)

// One mesh of two primitives over the same nine positions: three triangles without indices, two with. x: the first position.
static std::string glb(float x = 0) {
    std::string bin;
    for (int k = 0; k < 9; ++k) {
        const float p[3] = {k ? float(k % 3) : x, float(k / 3), float(k % 2)};
        bin.append(reinterpret_cast<const char*>(p), sizeof p);
    }
    for (const std::uint16_t i : {8, 1, 2, 3, 4, 5}) bin.append(reinterpret_cast<const char*>(&i), 2);
    std::string json = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"main\"}],"
                       "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}},{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
                       "\"buffers\":[{\"byteLength\":120}],"
                       "\"bufferViews\":[{\"buffer\":0,\"byteLength\":108},{\"buffer\":0,\"byteOffset\":108,\"byteLength\":12}],"
                       "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":9,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[2,2,1]},"
                       "{\"bufferView\":1,\"componentType\":5123,\"count\":6,\"type\":\"SCALAR\"}]}";
    json.resize((json.size() + 3) / 4 * 4, ' ');
    std::string out = "glTF";
    auto u32 = [&](std::uint32_t v) { out.append(reinterpret_cast<const char*>(&v), 4); };
    u32(2), u32(std::uint32_t(12 + 8 + json.size() + 8 + bin.size()));
    u32(std::uint32_t(json.size())), out += "JSON" + json;
    u32(std::uint32_t(bin.size())), out += std::string("BIN\0", 4) + bin;
    return out;
}

// What the tool wrote for glb() (its hash of the geometry; the 32 bytes after it are the tool's own business).
static std::string sidesFile(const std::string& marks) {
    std::string out = "D2KSIDE1";
    const std::uint32_t head[2] = {std::uint32_t(marks.size()), 0};
    const std::uint64_t geometry = 0xd2121adaaeaf172eull;
    out.append(reinterpret_cast<const char*>(head), 8).append(reinterpret_cast<const char*>(&geometry), 8);
    return out + std::string(32, 'x') + marks;
}

// An 8 x 8 grey JPEG (200 of 255).
static std::string grey() {
    static const char hex[] =
        "ffd8ffdb004300100b0c0e0c0a100e0d0e1211101318281a181616183123251d283a333d3c3933383740485c4e404457453738506d51575f62676867"
        "3e4d71797064785c656763ffc0000b080008000801011100ffc40014000100000000000000000000000000000006ffc4001410010000000000000000"
        "0000000000000000ffda0008010100003f0048ffd9";
    std::string out;
    for (const char* p = hex; *p; p += 2) out += char(std::stoi(std::string(p, 2), nullptr, 16));
    return out;
}

// One level of glb(): a triangle over its corners 8, 1 and 2, the last one without texture. pictures: kinds (0 = colour, 1 = lamps, 2 = orm, 4 = relief).
static std::string lodsFile(const std::vector<std::uint32_t>& pictures = {0}, std::uint32_t from = 8, std::uint16_t index = 2, std::uint32_t wide = 8) {
    std::string out = "D2KLODS1";
    auto put = [&](const auto& v) { out.append(reinterpret_cast<const char*>(&v), sizeof v); };
    put(std::uint32_t(1)), put(std::uint32_t(0)), put(std::uint64_t(0xd2121adaaeaf172eull));
    out += std::string(32, 'x');
    put(1.5f), put(std::uint32_t(3)), put(std::uint32_t(1)), put(std::uint32_t(0)), put(std::uint16_t(wide)), put(std::uint16_t(8)), put(std::uint32_t(pictures.size()));
    const std::uint32_t corner[3] = {from, 1, 2};
    for (int k = 0; k < 3; ++k) {
        const std::uint8_t rest[8] = {0, 127, 0, std::uint8_t(k == 2)};
        put(corner[k]), out.append(reinterpret_cast<const char*>(rest), 4);
        const std::uint8_t a[8] = {255, 255, 0, 128, 51, 102, 0, 0};  // uv, or r g b roughness; house, metal
        out.append(reinterpret_cast<const char*>(a), 8);
    }
    put(std::uint16_t(0)), put(std::uint16_t(1)), put(index), put(std::uint16_t(0));
    for (const std::uint32_t kind : pictures) {
        std::string jpg = grey();
        put(kind), put(std::uint32_t(jpg.size()));
        jpg.resize((jpg.size() + 3) / 4 * 4);
        out += jpg;
    }
    return out;
}

static std::vector<formats::Model3D::Level> levels(const std::string& model, const std::string& lods) {
    const auto stem = std::filesystem::temp_directory_path() / ("d2k_lods_" + std::to_string(SDL_rand_bits()));
    const std::string path = stem.string() + ".glb", beside = stem.string() + ".lods";
    std::ofstream(path, std::ios::binary) << model;
    if (!lods.empty()) std::ofstream(beside, std::ios::binary) << lods;
    formats::Model3D m;
    std::string err;
    CHECK(render3d::loadGltfModel(path, {}, m, err));
    CHECK(m.body.tris.size() == 15);  // (the model itself is there whatever the file is)
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(beside, ec);
    return m.levels;
}

static void testLevels() {
    CHECK(levels(glb(), "").empty());
    const auto l = levels(glb(), lodsFile());
    CHECK(l.size() == 1);
    if (l.size() == 1) {
        CHECK(l[0].size == 1.5f && l[0].corners.size() == 3 && l[0].turret.empty());
        CHECK((l[0].body == std::vector<std::uint32_t>{0, 1, 2}));
        // (vertices are numbered primitive after primitive: these are the first one's, whose corners come without indices)
        CHECK(l[0].corners[0].from == 8 && l[0].corners[1].from == 1 && l[0].corners[2].from == 2);
        CHECK(l[0].corners[0].textured && !l[0].corners[2].textured && l[0].corners[0].nrm[1] == 1.0f);
        CHECK(l[0].corners[0].uv[0] == 1.0f);
        CHECK(l[0].corners[2].rgb[0] == 1.0f && l[0].corners[2].rgb[2] == 0.0f && l[0].corners[2].house == 0.2f && l[0].corners[2].metal == 0.4f);
        CHECK(l[0].colorTex.w == 8 && l[0].colorTex.h == 8 && l[0].pbrTex.empty());
        CHECK(!l[0].colorTex.data.empty() && std::abs(int(l[0].colorTex.data[0]) - 200) < 4 && l[0].colorTex.data[3] == 255);
    }
    const auto maps = levels(glb(), lodsFile({0, 1, 2, 4}));
    CHECK(maps.size() == 1 && !maps[0].pbrTex.empty() && !maps[0].nrmTex.empty());
    CHECK(maps.size() == 1 && maps[0].nrmTex.w == 4 && maps[0].nrmTex.h == 8);  // (the relief's two directions side by side)
    CHECK(maps.size() == 1 && maps[0].colorTex.data[3] == 255 - 200 * 127 / 255);  // (lamps: in the colour's alpha)
    // Damaged or for another model: none of it, never a crash.
    const std::string good = lodsFile();
    CHECK(levels(glb(0.5f), good).empty());
    CHECK(levels(glb(), lodsFile({0}, 9)).empty());         // a corner the model does not have
    CHECK(levels(glb(), lodsFile({0}, 8, 3)).empty());      // a corner the level does not have
    CHECK(levels(glb(), lodsFile({0}, 8, 2, 16)).empty());  // the sheet has another size
    CHECK(levels(glb(), lodsFile({2})).empty());            // no colour
    for (std::size_t n = 1; n < good.size(); n += 7) CHECK(levels(glb(), good.substr(0, n)).empty());

    // The choice: finest level first, sizes in real pixels per world pixel.
    const float sizes[3] = {3.2f, 1.6f, 0.8f};
    const auto size = [&](int k) { return sizes[k]; };
    using render3d::pickLevel;
    CHECK(pickLevel(3, size, 6.0f) == 0 && pickLevel(3, size, 3.2f) == 1 && pickLevel(3, size, 1.7f) == 1 && pickLevel(3, size, 1.0f) == 2);
    CHECK(pickLevel(3, size, 0.2f) == 3 && pickLevel(0, size, 0.2f) == 0);
    // It holds on to what it drew close to a limit, on both sides of it, and goes straight to a far one.
    CHECK(pickLevel(3, size, 3.3f, 1) == 1 && pickLevel(3, size, 3.1f, 0) == 0 && pickLevel(3, size, 3.5f, 1) == 0 && pickLevel(3, size, 2.9f, 0) == 1);
    CHECK(pickLevel(3, size, 0.3f, 0) == 3 && pickLevel(3, size, 9.0f, 3) == 0 && pickLevel(1, size, 1.0f, 3) == 1);
    int last = -1, changes = 0;
    for (int k = 0; k < 4000; ++k) {  // a slow zoom out that trembles by 4 %: every level comes once
        const float px = 6.0f * std::pow(0.999f, float(k)) * (1.0f + 0.04f * std::sin(float(k) * 1.7f));
        const int now = pickLevel(3, size, px, last);
        CHECK(last < 0 || now == last || now == last + 1);
        changes += last >= 0 && now != last;
        last = now;
    }
    CHECK(changes == 3 && last == 3);

    render3d::LevelView view;
    CHECK(view.of(2.0f) == 2.0f);
    view.pixels = 0.5f, view.detail = 0.7f, view.closest = 12.0f;
    CHECK(view.of(4.0f) == 4.0f * 0.5f * 0.7f);
    CHECK(pickLevel(3, size, view.of(12.0f)) == 0 && pickLevel(3, size, view.of(9.5f)) == 0);  // the closest zoom: full whatever the resolution
    render3d::LevelMemory memory;
    CHECK(memory.pick(7, render3d::LevelMemory::Picture, 3, size, 3.1f) == 1);
    CHECK(memory.pick(7, render3d::LevelMemory::Picture, 3, size, 3.3f) == 1 && memory.pick(8, render3d::LevelMemory::Picture, 3, size, 3.3f) == 0);
    CHECK(memory.pick(7, render3d::LevelMemory::Shadow, 3, size, 1.0f) == 2 && memory.pick(7, render3d::LevelMemory::Picture, 3, size, 3.3f) == 1);
    for (int k = 0; k < 200; ++k) memory.nextFrame();
    CHECK(memory.size() == 0);  // (gone from the picture: forgotten)
}

static formats::MeshPart load(const std::string& model, const std::string& sides) {
    const auto stem = std::filesystem::temp_directory_path() / ("d2k_sides_" + std::to_string(SDL_rand_bits()));
    const std::string path = stem.string() + ".glb", beside = stem.string() + ".sides";
    std::ofstream(path, std::ios::binary) << model;
    if (!sides.empty()) std::ofstream(beside, std::ios::binary) << sides;
    formats::Model3D m;
    std::string err;
    CHECK(render3d::loadGltfModel(path, {}, m, err));
    CHECK(m.body.tris.size() == 15);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(beside, ec);
    return m.body;
}

int main() {
    using Sides = std::vector<std::uint8_t>;
    const std::string marks("\x01\x02\x00\x07\x01", 5);  // (bits above the two are none of ours)
    const std::string good = sidesFile(marks);
    CHECK(load(glb(), "").sides.empty());  // an older pack: nothing known, drawn whole
    CHECK((load(glb(), good).sides == Sides{1, 2, 0, 3, 1}));
    CHECK(load(glb(0.5f), good).sides.empty());  // another version of the model
    CHECK(load(glb(), sidesFile(marks + marks)).sides.empty());
    CHECK(load(glb(), good + "x").sides.empty());
    CHECK(load(glb(), good.substr(0, good.size() - 1)).sides.empty());
    CHECK(load(glb(), good.substr(0, 10)).sides.empty());
    CHECK(load(glb(), "x" + good.substr(1)).sides.empty());

    formats::MeshPart slim = load(glb(), good);
    slim.slim();
    CHECK(slim.sides.empty() && slim.corners() == 15);

    std::vector<std::pair<std::size_t, bool>> drawn;
    render3d::visibleCorners({1, 2, 0, 3}, [&](std::size_t corner, bool back) { drawn.emplace_back(corner, back); });
    CHECK((drawn == std::vector<std::pair<std::size_t, bool>>{
                        {0, false}, {1, false}, {2, false}, {3, true}, {5, true}, {4, true}, {9, false}, {10, false}, {11, false}, {9, true}, {11, true}, {10, true}}));
    testLevels();
    std::printf(errors ? "model_sides_test: %d errors\n" : "model_sides_test: ok\n", errors);
    return errors != 0;
}
